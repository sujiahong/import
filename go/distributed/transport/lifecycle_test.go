package transport

import (
	"context"
	"encoding/binary"
	"errors"
	"net"
	"sync"
	"testing"
	"time"
)

// observedConn 在进入底层 Write 时发信号，确保测试关闭的是正在阻塞的连接。
type observedConn struct {
	net.Conn
	entered chan struct{}
}

func (c *observedConn) Write(p []byte) (int, error) { close(c.entered); return c.Conn.Write(p) }

// Close 不必等对端读取；同时关闭两次也不能卡住或重复关闭通道。
func TestCloseInterruptsWrite(t *testing.T) {
	a, b := net.Pipe()
	defer b.Close()
	conn := &observedConn{a, make(chan struct{})}
	codec := &LengthPrefixEncoder{}
	tr := NewTransport(conn, codec, codec)
	tr.Start()
	if err := tr.Send(context.Background(), &Message{}); err != nil {
		t.Fatal(err)
	}
	<-conn.entered
	var wg sync.WaitGroup
	wg.Add(2)
	for i := 0; i < 2; i++ {
		go func() {
			defer wg.Done()
			if err := tr.Close(); err != nil {
				t.Error(err)
			}
		}()
	}
	done := make(chan struct{})
	go func() { wg.Wait(); close(done) }()
	select {
	case <-done:
	case <-time.After(time.Second):
		t.Fatal("阻塞写未被打断")
	}
}

// 超出协议上限时，只读长度字段就应关闭，不能再等待包体。
func TestFrameLimitBeforeReadingBody(t *testing.T) {
	a, b := net.Pipe()
	defer b.Close()
	codec := &LengthPrefixEncoder{}
	tr := NewTransport(a, codec, codec)
	tr.Start()
	defer tr.Close()
	var header [4]byte
	binary.BigEndian.PutUint32(header[:], MaxFrameSize+1)
	if _, err := b.Write(header[:]); err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithTimeout(context.Background(), time.Second)
	defer cancel()
	if _, err := tr.Recv(ctx); !errors.Is(err, net.ErrClosed) {
		t.Fatalf("recv: %v", err)
	}
	if err := tr.Send(ctx, &Message{}); !errors.Is(err, net.ErrClosed) {
		t.Fatalf("send: %v", err)
	}
}
