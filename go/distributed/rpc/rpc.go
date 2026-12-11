package rpc

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"strconv"
	"sync"
	"sync/atomic"
	"time"
)

type Request struct {
	ID      string          `json:"id"`
	Method  string          `json:"method"`
	Params  json.RawMessage `json:"params"`
	Timeout time.Duration   `json:"timeout"`
}

type Response struct {
	ID     string          `json:"id"`
	Result json.RawMessage `json:"result,omitempty"`
	Error  string          `json:"error,omitempty"`
}

type Codec interface {
	Encode(v interface{}) ([]byte, error)
	Decode(data []byte, v interface{}) error
}

type JSONCodec struct{}

func (c *JSONCodec) Encode(v interface{}) ([]byte, error) {
	return json.Marshal(v)
}

func (c *JSONCodec) Decode(data []byte, v interface{}) error {
	return json.Unmarshal(data, v)
}

type Client interface {
	Call(ctx context.Context, method string, args, reply interface{}) error
	Close() error
}

type Server interface {
	Register(name string, handler interface{})
	Start(addr string) error
	Stop() error
}

type HandlerFunc func(ctx context.Context, args interface{}) (interface{}, error)

type RPCServer struct {
	addr     string
	listener net.Listener
	codec    Codec
	conns    map[net.Conn]struct{} // 记录活连接，Stop 可以打断阻塞的读取和响应写入。
	handlers map[string]HandlerFunc
	mu       sync.RWMutex
	ctx      context.Context
	cancel   context.CancelFunc
	wg       sync.WaitGroup
}

type Args struct {
	A int `json:"a"`
	B int `json:"b"`
}

func NewRPCServer(addr string) *RPCServer {
	ctx, cancel := context.WithCancel(context.Background())
	return &RPCServer{
		addr:     addr,
		codec:    &JSONCodec{},
		handlers: make(map[string]HandlerFunc),
		conns:    make(map[net.Conn]struct{}),
		ctx:      ctx,
		cancel:   cancel,
	}
}

func (s *RPCServer) Register(name string, handler interface{}) {
	s.mu.Lock()
	defer s.mu.Unlock()

	switch h := handler.(type) {
	case HandlerFunc:
		s.handlers[name] = h
	case func(ctx context.Context, args interface{}) (interface{}, error):
		s.handlers[name] = h
	default:
		panic("invalid handler type")
	}
}

// handleConnection 读取一条连接上的请求；解码失败即结束，不重复读取已失效的数据流。
func (s *RPCServer) handleConnection(conn net.Conn) {
	defer s.wg.Done()
	defer func() { conn.Close(); s.mu.Lock(); delete(s.conns, conn); s.mu.Unlock() }()
	decoder := json.NewDecoder(conn)
	encoder := json.NewEncoder(conn)
	var writeMu sync.Mutex // 同一连接的请求可并发处理，但响应必须逐个编码写入。
	respond := func(resp Response) {
		writeMu.Lock()
		defer writeMu.Unlock()
		if err := encoder.Encode(resp); err != nil {
			_ = conn.Close()
		}
	}

	for {
		select {
		case <-s.ctx.Done():
			return
		default:
		}

		var req Request
		if err := decoder.Decode(&req); err != nil {
			return
		}

		s.wg.Add(1)
		go func() {
			defer s.wg.Done()
			s.handleRequest(req, respond)
		}()
	}
}

// handleRequest 执行业务回调，respond 负责把同一连接的响应逐个写回。
func (s *RPCServer) handleRequest(req Request, respond func(Response)) {
	defer func() {
		if r := recover(); r != nil {
			resp := Response{
				ID:    req.ID,
				Error: fmt.Sprintf("internal server error: %v", r),
			}
			respond(resp)
		}
	}()

	s.mu.RLock()
	handler, ok := s.handlers[req.Method]
	s.mu.RUnlock()

	resp := Response{ID: req.ID}

	if !ok {
		resp.Error = "method not found"
		respond(resp)
		return
	}

	ctx := s.ctx
	if req.Timeout > 0 {
		var cancel context.CancelFunc
		ctx, cancel = context.WithTimeout(ctx, req.Timeout)
		defer cancel()
	}

	var args Args
	if err := json.Unmarshal(req.Params, &args); err != nil {
		resp.Error = err.Error()
		respond(resp)
		return
	}

	result, err := handler(ctx, args)
	if err != nil {
		resp.Error = err.Error()
	} else if result != nil {
		resp.Result, _ = json.Marshal(result)
	}

	respond(resp)
}

// Start 启动监听，只有成功登记的连接才能启动读协程。
func (s *RPCServer) Start(addr string) error {
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.ctx.Err() != nil || s.listener != nil {
		return errors.New("rpc server already started or stopped")
	}
	if addr != "" {
		s.addr = addr
	}

	ln, err := net.Listen("tcp", s.addr)
	if err != nil {
		return err
	}
	s.listener = ln

	go func() {
		for {
			conn, err := ln.Accept()
			if err != nil {
				select {
				case <-s.ctx.Done():
					return
				default:
				}
				continue
			}
			s.mu.Lock()
			if s.ctx.Err() != nil {
				s.mu.Unlock()
				conn.Close()
				return
			}
			s.conns[conn] = struct{}{}
			s.wg.Add(1)
			s.mu.Unlock()
			go s.handleConnection(conn)
		}
	}()

	return nil
}

// Stop 停止接收请求，关闭活连接以打断读写，最后等待处理中的请求退出。
func (s *RPCServer) Stop() error {
	s.mu.Lock()
	s.cancel()
	if s.listener != nil {
		s.listener.Close()
	}
	for c := range s.conns {
		_ = c.Close()
	}
	s.mu.Unlock()
	s.wg.Wait()
	return nil
}

// Addr 返回实际监听地址；启动前返回配置地址。
func (s *RPCServer) Addr() string {
	s.mu.RLock()
	defer s.mu.RUnlock()
	if s.listener != nil {
		return s.listener.Addr().String()
	}
	return s.addr
}

type RPCClient struct {
	conn        net.Conn
	codec       Codec
	mu          sync.Mutex
	pending     map[string]chan *Response // 请求编号对应的响应通道。
	writeSlot   chan struct{}             // 同一时间只有一个请求可以写连接、调整写超时。
	stopOnce    sync.Once                 // 读失败和主动关闭共用一个停止流程。
	terminalErr error                     // ctx 取消前记录的连接错误，所有等待者都能读到。
	seq         uint64                    // 连接内递增的唯一请求编号。
	timeout     time.Duration
	ctx         context.Context
	cancel      context.CancelFunc
	wg          sync.WaitGroup
}

// NewRPCClient 建立连接；timeout 限制拨号和单次调用，不限制连接可以空闲多久。
func NewRPCClient(addr string, timeout time.Duration) (*RPCClient, error) {
	conn, err := net.DialTimeout("tcp", addr, timeout)
	if err != nil {
		return nil, err
	}

	return newRPCClientConn(conn, timeout), nil
}

// newRPCClientConn 接管已连接的 socket，只启动一个接收协程。
func newRPCClientConn(conn net.Conn, timeout time.Duration) *RPCClient {
	ctx, cancel := context.WithCancel(context.Background())
	client := &RPCClient{
		conn:      conn,
		codec:     &JSONCodec{},
		pending:   make(map[string]chan *Response),
		writeSlot: make(chan struct{}, 1),
		timeout:   timeout,
		ctx:       ctx,
		cancel:    cancel,
	}

	client.wg.Add(1)
	go client.receiver()

	return client
}

// receiver 空闲连接不设读超时；连接失效时唤醒正在等待的所有请求。
func (c *RPCClient) receiver() {
	defer c.wg.Done()
	decoder := json.NewDecoder(c.conn)

	for {
		select {
		case <-c.ctx.Done():
			return
		default:
		}

		var resp Response
		if err := decoder.Decode(&resp); err != nil {
			c.shutdown(err)
			return
		}

		c.mu.Lock()
		if ch, ok := c.pending[resp.ID]; ok {
			select {
			case ch <- &resp:
			default:
			}
			delete(c.pending, resp.ID)
		}
		c.mu.Unlock()
	}
}

// Call 单独计算本次调用的超时，包括等待写入和等待响应。
func (c *RPCClient) Call(ctx context.Context, method string, args, reply interface{}) error {
	if c.timeout > 0 {
		var cancel context.CancelFunc
		ctx, cancel = context.WithTimeout(ctx, c.timeout)
		defer cancel()
	}
	id := strconv.FormatUint(atomic.AddUint64(&c.seq, 1), 10)

	params, err := c.codec.Encode(args)
	if err != nil {
		return err
	}

	req := Request{
		ID:      id,
		Method:  method,
		Params:  params,
		Timeout: c.timeout,
	}

	if deadline, ok := ctx.Deadline(); ok {
		req.Timeout = time.Until(deadline)
		if req.Timeout <= 0 {
			return context.DeadlineExceeded
		}
	}
	respCh := make(chan *Response, 1)
	c.mu.Lock()
	c.pending[id] = respCh
	c.mu.Unlock()

	defer func() {
		c.mu.Lock()
		delete(c.pending, id)
		c.mu.Unlock()
	}()

	data, err := c.codec.Encode(req)
	if err != nil {
		return err
	}

	if err := c.writeRequest(ctx, data); err != nil {
		return err
	}
	var resp *Response
	select {
	case <-ctx.Done():
		return ctx.Err()
	case resp = <-respCh:
	case <-c.ctx.Done():
		// 收到完整响应后对端可能马上断开，优先把已收到的响应交给调用方。
		select {
		case resp = <-respCh:
		default:
			return c.terminalErr
		}
	}
	if resp.Error != "" {
		return errors.New(resp.Error)
	}
	if reply != nil && len(resp.Result) > 0 {
		return c.codec.Decode(resp.Result, reply)
	}
	return nil
}

// writeRequest 只中断当前写入，不让一个超时请求的 deadline 影响下一次调用。
func (c *RPCClient) writeRequest(ctx context.Context, data []byte) error {
	select {
	case c.writeSlot <- struct{}{}:
	case <-ctx.Done():
		return ctx.Err()
	case <-c.ctx.Done():
		return c.terminalErr
	}
	defer func() { <-c.writeSlot }()
	if err := ctx.Err(); err != nil {
		return err
	}
	select {
	case <-c.ctx.Done():
		return c.terminalErr
	default:
	}
	finished := make(chan struct{})    // 写完后结束监听，重置 deadline 前等待监听者退出。
	watcherDone := make(chan struct{}) // 确认超时监听协程退出后才能交出写权限。
	go func() {
		defer close(watcherDone)
		select {
		case <-ctx.Done():
			_ = c.conn.SetWriteDeadline(time.Now())
		case <-finished:
		}
	}()
	n, err := c.conn.Write(data)
	close(finished)
	<-watcherDone
	_ = c.conn.SetWriteDeadline(time.Time{})
	if err != nil {
		// 半条 JSON 留在连接中时不能继续发送，否则下一条请求也会损坏。
		if n != 0 || ctx.Err() == nil {
			c.shutdown(err)
		}
		if ctx.Err() != nil {
			return ctx.Err()
		}
	}
	return err
}

// shutdown 保存首次连接错误，通知所有请求，并打断可能阻塞的读写。
func (c *RPCClient) shutdown(err error) {
	c.stopOnce.Do(func() { c.terminalErr = err; c.cancel(); _ = c.conn.Close() })
}

// Close 先关连接再等读取退出；多次调用不会重复关闭。
func (c *RPCClient) Close() error {
	c.shutdown(net.ErrClosed)
	c.wg.Wait()
	return nil
}

type Pool struct {
	clients map[string]*RPCClient
	mu      sync.RWMutex
}

func NewPool() *Pool {
	return &Pool{
		clients: make(map[string]*RPCClient),
	}
}

func (p *Pool) GetClient(addr string) (*RPCClient, error) {
	p.mu.RLock()
	if client, ok := p.clients[addr]; ok {
		p.mu.RUnlock()
		return client, nil
	}
	p.mu.RUnlock()

	client, err := NewRPCClient(addr, 10*time.Second)
	if err != nil {
		return nil, err
	}

	p.mu.Lock()
	p.clients[addr] = client
	p.mu.Unlock()

	return client, nil
}

func (p *Pool) Close() {
	p.mu.Lock()
	defer p.mu.Unlock()

	for _, client := range p.clients {
		client.Close()
	}
}
