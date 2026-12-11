package main

import (
	"context"
	"encoding/json"
	"fmt"
	"hash/fnv"
	"io"
	"net"
	"os"
	"sync"
	"time"

	su_redis "go.local/su_da/redis"
	slog "go.local/su_log"
	"go.uber.org/zap"
)

// modelRedis 是模型存储需要的 Redis 命令接口，单测可替换为内存实现。
type modelRedis interface {
	Do(string, ...interface{}) (interface{}, error)
}

// MCP 服务器结构
type MCPServer struct {
	addr         string
	listener     net.Listener
	redisClient  modelRedis
	modelLocks   [64]sync.Mutex // 按上下文 ID 分配锁，避免同一模型的两次修改相互覆盖。
	handlers     map[string]HandlerFunc
	modelContext map[string][]byte // 缓存已持久化的 JSON 字节；发布后只读，不共享可变 map。
	mu           sync.RWMutex
	ctx          context.Context
	cancel       context.CancelFunc
	wg           sync.WaitGroup
}

// MCP 请求结构
type MCPRequest struct {
	ID      string          `json:"id"`
	Method  string          `json:"method"`
	Params  json.RawMessage `json:"params"`
	Timeout time.Duration   `json:"timeout"`
}

// MCP 响应结构
type MCPResponse struct {
	ID     string          `json:"id"`
	Result json.RawMessage `json:"result,omitempty"`
	Error  string          `json:"error,omitempty"`
}

// 处理器函数类型
type HandlerFunc func(ctx context.Context, args json.RawMessage) (interface{}, error)

// 模型上下文结构
type ModelContext struct {
	ID           string                 `json:"id"`
	ModelName    string                 `json:"model_name"`
	Parameters   map[string]interface{} `json:"parameters"`
	ContextData  map[string]interface{} `json:"context_data"`
	CreatedAt    time.Time              `json:"created_at"`
	LastAccessed time.Time              `json:"last_accessed"`
}

// 初始化 MCP 服务器
func NewMCPServer(addr string, redisAddr string, redisConnNum int) (*MCPServer, error) {
	host, _, err := net.SplitHostPort(addr)
	if err != nil || !net.ParseIP(host).IsLoopback() && host != "localhost" {
		return nil, fmt.Errorf("unauthenticated MCP server requires a loopback address")
	}
	ctx, cancel := context.WithCancel(context.Background())

	// 初始化 Redis 客户端
	redisClient := su_redis.NewRedisClient(redisAddr, redisConnNum)
	if err := redisClient.Connect(); err != nil {
		cancel()
		return nil, fmt.Errorf("connect redis failed: %w", err)
	}

	return &MCPServer{
		addr:         addr,
		redisClient:  redisClient,
		handlers:     make(map[string]HandlerFunc),
		modelContext: make(map[string][]byte),
		ctx:          ctx,
		cancel:       cancel,
	}, nil
}

// 注册处理器
func (s *MCPServer) Register(name string, handler HandlerFunc) {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.handlers[name] = handler
}

// 处理连接
func (s *MCPServer) handleConnection(conn net.Conn) {
	defer conn.Close()
	defer s.wg.Done()

	decoder := json.NewDecoder(conn)
	encoder := json.NewEncoder(conn)
	var writeMu sync.Mutex // 同一连接上的多个响应不可同时写入编码器。

	for {
		select {
		case <-s.ctx.Done():
			return
		default:
		}

		var req MCPRequest
		if err := decoder.Decode(&req); err != nil {
			if err == io.EOF {
				return
			}
			slog.Error("Failed to decode request", zap.Error(err))
			return
		}

		// 处理请求
		go func() {
			resp := s.handleRequest(req)
			writeMu.Lock()
			defer writeMu.Unlock()
			if err := encoder.Encode(resp); err != nil {
				slog.Error("Failed to encode response", zap.Error(err))
			}
		}()
	}
}

// 处理请求
func (s *MCPServer) handleRequest(req MCPRequest) MCPResponse {
	// 查找处理器
	s.mu.RLock()
	handler, ok := s.handlers[req.Method]
	s.mu.RUnlock()

	if !ok {
		return MCPResponse{
			ID:    req.ID,
			Error: fmt.Sprintf("Method not found: %s", req.Method),
		}
	}

	// 执行处理器
	result, err := handler(s.ctx, req.Params)
	if err != nil {
		return MCPResponse{
			ID:    req.ID,
			Error: err.Error(),
		}
	}

	// 序列化结果
	resultJSON, err := json.Marshal(result)
	if err != nil {
		return MCPResponse{
			ID:    req.ID,
			Error: fmt.Sprintf("Failed to marshal result: %v", err),
		}
	}

	return MCPResponse{
		ID:     req.ID,
		Result: resultJSON,
	}
}

// 启动服务器
func (s *MCPServer) Start() error {
	ln, err := net.Listen("tcp", s.addr)
	if err != nil {
		return err
	}
	s.listener = ln

	slog.Info("MCP Redis Server started", zap.String("addr", s.addr))

	go func() {
		for {
			conn, err := ln.Accept()
			if err != nil {
				select {
				case <-s.ctx.Done():
					return
				default:
				}
				slog.Error("Failed to accept connection", zap.Error(err))
				continue
			}

			s.wg.Add(1)
			go s.handleConnection(conn)
		}
	}()

	return nil
}

// 停止服务器
func (s *MCPServer) Stop() error {
	s.cancel()
	if s.listener != nil {
		s.listener.Close()
	}
	s.wg.Wait()
	slog.Info("MCP Redis Server stopped")
	return nil
}

// 主函数
func main() {
	// 初始化服务器
	server, err := NewMCPServer("127.0.0.1:8080", "localhost:6379", 10)
	if err != nil {
		slog.Error("Failed to create server", zap.Error(err))
		os.Exit(1)
	}

	server.registerHandlers()
	// 启动服务器
	if err := server.Start(); err != nil {
		slog.Error("Failed to start server", zap.Error(err))
		os.Exit(1)
	}

	// 等待中断信号
	select {
	case <-server.ctx.Done():
	}

	// 停止服务器
	if err := server.Stop(); err != nil {
		slog.Error("Failed to stop server", zap.Error(err))
	}
}

// lockModel 给当前 ID 加锁，返回解锁函数。锁覆盖读取、修改和写回 Redis 的全过程。
func (server *MCPServer) lockModel(id string) func() {
	h := fnv.New32a()
	_, _ = h.Write([]byte(id))
	mu := &server.modelLocks[h.Sum32()%uint32(len(server.modelLocks))]
	mu.Lock()
	return mu.Unlock
}

// loadModel 先查内存，未命中则查 Redis。解码出的 map 只属于本次请求，可安全修改。
func (server *MCPServer) loadModel(id string) (ModelContext, error) {
	var model ModelContext
	server.mu.RLock()
	data, ok := server.modelContext[id]
	server.mu.RUnlock()
	if !ok {
		value, err := server.redisClient.Do("GET", "model_ctx:"+id)
		if err != nil {
			return model, err
		}
		data, ok = value.([]byte)
		if !ok {
			return model, fmt.Errorf("model context not found: %s", id)
		}
	}
	if err := json.Unmarshal(data, &model); err != nil {
		return model, err
	}
	if model.ContextData == nil {
		model.ContextData = make(map[string]interface{})
	}
	return model, nil
}

// saveModel 先保存到 Redis，成功后再替换内存快照，避免持久化失败却能读到新值。
func (server *MCPServer) saveModel(id string, model ModelContext) error {
	data, err := json.Marshal(model)
	if err != nil {
		return err
	}
	if _, err = server.redisClient.Do("SET", "model_ctx:"+id, data); err != nil {
		return err
	}
	server.mu.Lock()
	server.modelContext[id] = data
	server.mu.Unlock()
	return nil
}

// registerHandlers 只注册明确支持的方法，不接受调用方传入任意 Redis 命令名。
func (server *MCPServer) registerHandlers() {
	// 注册模型创建处理器
	server.Register("model.create", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			ModelName  string                 `json:"model_name"`
			Parameters map[string]interface{} `json:"parameters,omitempty"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		// 生成上下文 ID
		ctxID := fmt.Sprintf("model_%d", time.Now().UnixNano())

		// 创建模型上下文
		modelCtx := ModelContext{
			ID:           ctxID,
			ModelName:    params.ModelName,
			Parameters:   params.Parameters,
			ContextData:  make(map[string]interface{}),
			CreatedAt:    time.Now(),
			LastAccessed: time.Now(),
		}

		unlock := server.lockModel(ctxID)
		defer unlock()
		if err := server.saveModel(ctxID, modelCtx); err != nil {
			return nil, err
		}

		return map[string]string{"context_id": ctxID}, nil
	})

	// 注册模型推理处理器
	server.Register("model.infer", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			ContextID string      `json:"context_id"`
			Input     interface{} `json:"input"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		unlock := server.lockModel(params.ContextID)
		defer unlock()
		modelCtx, err := server.loadModel(params.ContextID)
		if err != nil {
			return nil, err
		}
		// 模拟模型推理
		// 实际应用中，这里应该调用真实的模型进行推理
		result := map[string]interface{}{
			"output": fmt.Sprintf("Inference result for model %s with input %v", modelCtx.ModelName, params.Input),
			"model":  modelCtx.ModelName,
			"params": modelCtx.Parameters,
		}

		modelCtx.ContextData["last_input"] = params.Input
		modelCtx.ContextData["last_output"] = result
		modelCtx.LastAccessed = time.Now()
		if err := server.saveModel(params.ContextID, modelCtx); err != nil {
			return nil, err
		}
		return result, nil
	})

	// 注册模型更新处理器
	server.Register("model.update", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			ContextID  string                 `json:"context_id"`
			Parameters map[string]interface{} `json:"parameters"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		unlock := server.lockModel(params.ContextID)
		defer unlock()
		modelCtx, err := server.loadModel(params.ContextID)
		if err != nil {
			return nil, err
		}
		modelCtx.Parameters = params.Parameters
		modelCtx.LastAccessed = time.Now()
		if err := server.saveModel(params.ContextID, modelCtx); err != nil {
			return nil, err
		}
		return map[string]string{"status": "success"}, nil
	})

	// 注册模型删除处理器
	server.Register("model.delete", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			ContextID string `json:"context_id"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		unlock := server.lockModel(params.ContextID)
		defer unlock()
		if _, err := server.redisClient.Do("DEL", "model_ctx:"+params.ContextID); err != nil {
			return nil, err
		}
		server.mu.Lock()
		delete(server.modelContext, params.ContextID)
		server.mu.Unlock()
		return map[string]string{"status": "success"}, nil
	})

	// 注册上下文获取处理器
	server.Register("context.get", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			ContextID string `json:"context_id"`
			Key       string `json:"key"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		unlock := server.lockModel(params.ContextID)
		defer unlock()
		modelCtx, err := server.loadModel(params.ContextID)
		if err != nil {
			return nil, err
		}
		// 获取上下文数据
		value, ok := modelCtx.ContextData[params.Key]
		if !ok {
			return nil, fmt.Errorf("key not found in context: %s", params.Key)
		}

		return map[string]interface{}{"value": value}, nil
	})

	// 注册上下文设置处理器
	server.Register("context.set", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			ContextID string      `json:"context_id"`
			Key       string      `json:"key"`
			Value     interface{} `json:"value"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		unlock := server.lockModel(params.ContextID)
		defer unlock()
		modelCtx, err := server.loadModel(params.ContextID)
		if err != nil {
			return nil, err
		}
		modelCtx.ContextData[params.Key] = params.Value
		modelCtx.LastAccessed = time.Now()
		if err := server.saveModel(params.ContextID, modelCtx); err != nil {
			return nil, err
		}
		return map[string]string{"status": "success"}, nil
	})

	// 注册 Redis GET 命令处理器（保持向后兼容）
	server.Register("redis.get", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			Key string `json:"key"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		result, err := server.redisClient.Do("GET", params.Key)
		if err != nil {
			return nil, fmt.Errorf("redis GET failed: %v", err)
		}

		return result, nil
	})

	// 注册 Redis SET 命令处理器（保持向后兼容）
	server.Register("redis.set", func(ctx context.Context, args json.RawMessage) (interface{}, error) {
		var params struct {
			Key    string      `json:"key"`
			Value  interface{} `json:"value"`
			Expire *int        `json:"expire,omitempty"`
		}
		if err := json.Unmarshal(args, &params); err != nil {
			return nil, fmt.Errorf("invalid params format: %v", err)
		}

		if params.Expire != nil {
			result, err := server.redisClient.Do("SET", params.Key, params.Value, "EX", *params.Expire)
			if err != nil {
				return nil, fmt.Errorf("redis SET with expire failed: %v", err)
			}
			return result, nil
		} else {
			result, err := server.redisClient.Do("SET", params.Key, params.Value)
			if err != nil {
				return nil, fmt.Errorf("redis SET failed: %v", err)
			}
			return result, nil
		}
	})
}
