package health

import (
	"context"
	"errors"
	"net"
	"net/http"
	"strconv"
	"sync"
	"time"
)

var ErrHealthCheckFailed = errors.New("health check failed")

type CheckResult struct {
	InstanceID string
	Healthy    bool
	Latency    time.Duration
	Error      error
	CheckTime  time.Time
}

type HealthChecker interface {
	Check(ctx context.Context, instanceID, addr string, port int) *CheckResult
	Start(ctx context.Context) error
	Stop() error
}

type TCPHealthChecker struct {
	timeout time.Duration
}

func NewTCPHealthChecker(timeout time.Duration) *TCPHealthChecker {
	return &TCPHealthChecker{
		timeout: timeout,
	}
}

func (c *TCPHealthChecker) Start(ctx context.Context) error {
	return nil
}

func (c *TCPHealthChecker) Stop() error {
	return nil
}

func (c *TCPHealthChecker) Check(ctx context.Context, instanceID, addr string, port int) *CheckResult {
	start := time.Now()

	address := net.JoinHostPort(addr, strconv.Itoa(port))
	conn, err := (&net.Dialer{Timeout: c.timeout}).DialContext(ctx, "tcp", address)

	result := &CheckResult{
		InstanceID: instanceID,
		CheckTime:  time.Now(),
	}

	if err != nil {
		result.Healthy = false
		result.Error = err
		result.Latency = time.Since(start)
		return result
	}
	defer conn.Close()

	result.Healthy = true
	result.Latency = time.Since(start)
	return result
}

type HTTPHealthChecker struct {
	timeout   time.Duration
	checkPath string
}

func NewHTTPHealthChecker(timeout time.Duration, checkPath string) *HTTPHealthChecker {
	return &HTTPHealthChecker{
		timeout:   timeout,
		checkPath: checkPath,
	}
}

func (c *HTTPHealthChecker) Start(ctx context.Context) error {
	return nil
}

func (c *HTTPHealthChecker) Stop() error {
	return nil
}

func (c *HTTPHealthChecker) Check(ctx context.Context, instanceID, addr string, port int) *CheckResult {
	start := time.Now()

	result := &CheckResult{
		InstanceID: instanceID,
		CheckTime:  time.Now(),
	}

	url := "http://" + net.JoinHostPort(addr, strconv.Itoa(port)) + c.checkPath

	req, err := http.NewRequestWithContext(ctx, "GET", url, nil)
	if err != nil {
		result.Healthy = false
		result.Error = err
		result.Latency = time.Since(start)
		return result
	}

	client := &http.Client{Timeout: c.timeout}
	resp, err := client.Do(req)
	if err != nil {
		result.Healthy = false
		result.Error = err
		result.Latency = time.Since(start)
		return result
	}
	defer resp.Body.Close()

	result.Healthy = resp.StatusCode >= 200 && resp.StatusCode < 300
	result.Latency = time.Since(start)
	return result
}

type HealthCheckManager struct {
	checker     HealthChecker
	instances   map[string]*HealthStatus
	mu          sync.RWMutex
	checkPeriod time.Duration
	ctx         context.Context    // 检查循环和过期清理循环共用的生命周期。
	cancel      context.CancelFunc // 通知两个循环以及执行中的健康检查退出。
	wg          sync.WaitGroup
	lifecycle   sync.Mutex // 串行启动和停止，防止等待期间又新增后台协程。
	stopped     bool       // Stop 后不允许重新启动。
}

type HealthStatus struct {
	InstanceID  string
	Address     string
	Port        int
	Healthy     bool
	LastCheck   time.Time
	Latency     time.Duration
	Consecutive int
}

func NewHealthCheckManager(checker HealthChecker, period time.Duration) *HealthCheckManager {
	return &HealthCheckManager{
		checker:     checker,
		instances:   make(map[string]*HealthStatus),
		checkPeriod: period,
	}
}

func (m *HealthCheckManager) AddInstance(instanceID, addr string, port int) {
	m.mu.Lock()
	defer m.mu.Unlock()

	m.instances[instanceID] = &HealthStatus{
		InstanceID: instanceID,
		Address:    addr,
		Port:       port,
		Healthy:    true,
	}
}

func (m *HealthCheckManager) RemoveInstance(instanceID string) {
	m.mu.Lock()
	defer m.mu.Unlock()

	delete(m.instances, instanceID)
}

func (m *HealthCheckManager) GetHealth(instanceID string) (bool, time.Time, time.Duration) {
	m.mu.RLock()
	defer m.mu.RUnlock()

	if status, ok := m.instances[instanceID]; ok {
		return status.Healthy, status.LastCheck, status.Latency
	}
	return false, time.Time{}, 0
}

// GetAllHealth 返回状态副本，避免调用方读取时后台正在修改同一对象。
func (m *HealthCheckManager) GetAllHealth() map[string]*HealthStatus {
	m.mu.RLock()
	defer m.mu.RUnlock()

	result := make(map[string]*HealthStatus)
	for k, v := range m.instances {
		snapshot := *v
		result[k] = &snapshot
	}
	return result
}

// Start 让检查和清理共享一个上下文：调用方取消或 Stop 都会停止两者。
func (m *HealthCheckManager) Start(ctx context.Context) error {
	m.lifecycle.Lock()
	defer m.lifecycle.Unlock()
	if m.stopped || m.cancel != nil {
		return errors.New("health manager already started or stopped")
	}
	if m.checkPeriod <= 0 {
		return errors.New("check period must be positive")
	}
	m.ctx, m.cancel = context.WithCancel(ctx)
	m.wg.Add(1)
	go m.checkLoop()

	m.wg.Add(1)
	go m.cleanLoop()

	return nil
}

// Stop 取消后台检查并等它们返回；未启动或重复关闭也安全。
func (m *HealthCheckManager) Stop() {
	m.lifecycle.Lock()
	m.stopped = true
	if m.cancel != nil {
		m.cancel()
	}
	m.lifecycle.Unlock()
	m.wg.Wait()
}

// checkLoop 启动时检查一次，之后按周期检查，收到停止信号后退出。
func (m *HealthCheckManager) checkLoop() {
	defer m.wg.Done()

	ticker := time.NewTicker(m.checkPeriod)
	defer ticker.Stop()

	m.checkAll()

	for {
		select {
		case <-m.ctx.Done():
			return
		case <-ticker.C:
			m.checkAll()
		}
	}
}

// cleanLoop 定期标记过期实例，使用和检查循环相同的停止信号。
func (m *HealthCheckManager) cleanLoop() {
	defer m.wg.Done()

	ticker := time.NewTicker(time.Minute)
	defer ticker.Stop()

	for {
		select {
		case <-m.ctx.Done():
			return
		case <-ticker.C:
			m.cleanStaleEntries()
		}
	}
}

func (m *HealthCheckManager) checkAll() {
	m.mu.RLock()
	instances := make([]string, 0, len(m.instances))
	for id := range m.instances {
		instances = append(instances, id)
	}
	m.mu.RUnlock()

	var wg sync.WaitGroup
	for _, id := range instances {
		wg.Add(1)
		go func(id string) {
			defer wg.Done()
			select {
			case <-m.ctx.Done():
				return
			default:
			}

			m.mu.RLock()
			status := m.instances[id]
			m.mu.RUnlock()

			if status != nil {
				result := m.checker.Check(m.ctx, id, status.Address, status.Port)
				m.updateStatus(result)
			}
		}(id)
	}
	wg.Wait()
}

func (m *HealthCheckManager) updateStatus(result *CheckResult) {
	m.mu.Lock()
	defer m.mu.Unlock()

	status, ok := m.instances[result.InstanceID]
	if !ok {
		return
	}

	status.LastCheck = result.CheckTime
	status.Latency = result.Latency

	if result.Healthy {
		status.Consecutive = 0
		status.Healthy = true
	} else {
		status.Consecutive++
		if status.Consecutive >= 3 {
			status.Healthy = false
		}
	}
}

func (m *HealthCheckManager) cleanStaleEntries() {
	m.mu.Lock()
	defer m.mu.Unlock()

	cutoff := time.Now().Add(-5 * time.Minute)
	for _, status := range m.instances {
		if status.LastCheck.Before(cutoff) {
			status.Healthy = false
		}
	}
}
