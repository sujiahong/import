package su_mq

import (
	"context"
	"errors"
	"sync"
	"sync/atomic"
	"testing"
	"time"
)

type pausedPop struct{ entered, reply chan struct{} }

func (p *pausedPop) Do(string, ...interface{}) (interface{}, error) {
	close(p.entered)
	<-p.reply
	return []interface{}{[]byte("jobs"), []byte("paid")}, nil
}
func (*pausedPop) Close() error { return nil }

func TestShutdownDeliversInFlightPop(t *testing.T) {
	pop := &pausedPop{make(chan struct{}), make(chan struct{})}
	var calls atomic.Int32
	rc, err := NewRedisListConsumerWithClient(RedisListConsumerConfig{ListKey: "jobs", WorkerNum: 1}, pop, func(ctx context.Context, msg RedisListMessage) error {
		if ctx.Err() != nil || string(msg.Value) != "paid" {
			t.Errorf("invalid drained message: %s, %v", msg.Value, ctx.Err())
		}
		calls.Add(1)
		return nil
	})
	if err != nil {
		t.Fatal(err)
	}
	if err = rc.Start(); err != nil {
		t.Fatal(err)
	}
	<-pop.entered
	done := make(chan error, 1)
	go func() { done <- rc.Close() }()
	<-rc.stopReading
	close(pop.reply)
	if err := <-done; err != nil || calls.Load() != 1 {
		t.Fatalf("close=%v handled=%d", err, calls.Load())
	}
}

// 业务处理一直未结束时，Close 必须报告超时，并通知 handler 退出。
func TestRedisDrainTimeoutCancelsHandler(t *testing.T) {
	entered, exited := make(chan struct{}), make(chan struct{})
	client := newFakeRedisClient()
	rc, err := NewRedisListConsumerWithClient(RedisListConsumerConfig{ListKey: "jobs", WorkerNum: 1, CloseTimeout: 20 * time.Millisecond}, client, func(ctx context.Context, _ RedisListMessage) error {
		close(entered)
		<-ctx.Done()
		close(exited)
		return ctx.Err()
	})
	if err != nil {
		t.Fatal(err)
	}
	if err := rc.Start(); err != nil {
		t.Fatal(err)
	}
	client.push([]interface{}{[]byte("jobs"), []byte("paid")})
	<-entered
	if err := rc.Close(); !errors.Is(err, context.DeadlineExceeded) {
		t.Fatalf("Close = %v, want timeout", err)
	}
	select {
	case <-exited:
	case <-time.After(time.Second):
		t.Fatal("handler did not receive cancellation")
	}
}

func TestRedisDedupRequiresBusinessID(t *testing.T) {
	for _, hasID := range []bool{true, false} {
		var calls atomic.Int32
		cfg := RedisListConsumerConfig{ListKey: "jobs", WorkerNum: 2, Idempotency: NewMemoryIdempotency()}
		if hasID {
			cfg.MessageID = func(RedisListMessage) string { return "order:1" }
		}
		rc, err := NewRedisListConsumerWithClient(cfg, newFakeRedisClient(), func(context.Context, RedisListMessage) error { calls.Add(1); return nil })
		if err != nil {
			t.Fatal(err)
		}
		if err := rc.Start(); err != nil {
			t.Fatal(err)
		}
		msg := RedisListMessage{ListKey: "jobs", Value: []byte("paid")}
		rc.dispatch(msg)
		rc.dispatch(msg)
		if err := rc.Close(); err != nil {
			t.Fatal(err)
		}
		want := int32(2)
		if hasID {
			want = 1
		}
		if calls.Load() != want {
			t.Fatalf("hasID=%v calls=%d want=%d", hasID, calls.Load(), want)
		}
	}
}

func TestConcurrentIdempotencyReleasesOnFailure(t *testing.T) {
	idem := NewMemoryIdempotency()
	p := NewProcessor(ProcessorOptions{Idempotency: idem})
	var calls atomic.Int32
	var wg sync.WaitGroup
	first, release := make(chan struct{}), make(chan struct{})
	handler := func(context.Context, Message) error {
		if calls.Add(1) == 1 {
			close(first)
			<-release
			return errors.New("temporary")
		}
		return nil
	}
	msg := Message{ID: "order:1"}
	wg.Add(1)
	go func() {
		defer wg.Done()
		if err := p.Process(context.Background(), msg, handler); err == nil {
			t.Error("expected first failure")
		}
	}()
	<-first
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Millisecond)
	defer cancel()
	if err := p.Process(ctx, msg, handler); !errors.Is(err, context.DeadlineExceeded) {
		t.Errorf("waiting duplicate: %v", err)
	}
	for i := 0; i < 16; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			if err := p.Process(context.Background(), msg, handler); err != nil {
				t.Error(err)
			}
		}()
	}
	close(release)
	wg.Wait()
	if calls.Load() != 2 {
		t.Fatalf("handler calls %d, want one failure and one success", calls.Load())
	}
}
