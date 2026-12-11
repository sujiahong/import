package rpc

import (
	"context"
	"encoding/json"
	"errors"
	"net"
	"testing"
	"time"
)

// 默认超时属于一次调用，不属于整条连接。空闲超过默认超时后仍能收发。
func TestIdleThenRequest(t *testing.T) {
	a, b := net.Pipe()
	defer b.Close()
	c := newRPCClientConn(a, 50*time.Millisecond)
	defer c.Close()
	time.Sleep(80 * time.Millisecond)
	go func() {
		var req Request
		if json.NewDecoder(b).Decode(&req) == nil {
			_ = json.NewEncoder(b).Encode(Response{ID: req.ID, Result: json.RawMessage("7")})
		}
	}()
	var got int
	if err := c.Call(context.Background(), "sum", Args{}, &got); err != nil || got != 7 {
		t.Fatalf("空闲后调用: %d, %v", got, err)
	}
}

// 多个请求已被对端读取但还没有回复，断开后所有调用都应立即收到错误。
func TestDisconnectWakesAllCalls(t *testing.T) {
	a, b := net.Pipe()
	c := newRPCClientConn(a, 0)
	defer c.Close()
	defer b.Close()
	done := make(chan error, 3)
	for i := 0; i < 3; i++ {
		go func() { done <- c.Call(context.Background(), "wait", Args{}, nil) }()
	}
	decoder := json.NewDecoder(b)
	for i := 0; i < 3; i++ {
		var req Request
		if err := decoder.Decode(&req); err != nil {
			t.Fatal(err)
		}
	}
	b.Close()
	for i := 0; i < 3; i++ {
		select {
		case err := <-done:
			if err == nil {
				t.Fatal("断开未报错")
			}
		case <-time.After(time.Second):
			t.Fatal("请求未被唤醒")
		}
	}
}

// 对端不读导致写入阻塞时，调用自身的超时也必须生效。
func TestWriteHonorsRequestTimeout(t *testing.T) {
	a, b := net.Pipe()
	defer b.Close()
	c := newRPCClientConn(a, 0)
	defer c.Close()
	ctx, cancel := context.WithTimeout(context.Background(), 20*time.Millisecond)
	defer cancel()
	if err := c.Call(ctx, "wait", Args{}, nil); !errors.Is(err, context.DeadlineExceeded) {
		t.Fatalf("写超时: %v", err)
	}
}
