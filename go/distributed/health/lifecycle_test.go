package health

import (
	"context"
	"testing"
	"time"
)

// blockingCheck 模拟正在执行的检查；只有收到取消信号才会返回。
type blockingCheck struct {
	HealthChecker
	entered chan struct{}
}

func (c *blockingCheck) Check(ctx context.Context, id, addr string, port int) *CheckResult {
	close(c.entered)
	<-ctx.Done()
	return &CheckResult{InstanceID: id}
}

// Stop 和外部 context 取消都应停止检查和清理两个循环。
func TestBothLoopsStop(t *testing.T) {
	for _, parentStops := range []bool{false, true} {
		ctx, cancel := context.WithCancel(context.Background())
		ck := &blockingCheck{entered: make(chan struct{})}
		m := NewHealthCheckManager(ck, time.Hour)
		m.AddInstance("one", "", 0)
		if err := m.Start(ctx); err != nil {
			t.Fatal(err)
		}
		<-ck.entered
		done := make(chan struct{})
		if parentStops {
			cancel()
			go func() { m.wg.Wait(); close(done) }()
		} else {
			go func() { m.Stop(); close(done) }()
		}
		select {
		case <-done:
		case <-time.After(time.Second):
			t.Fatal("后台检查没有停止")
		}
		cancel()
		m.Stop()
	}
}
