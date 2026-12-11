package su_net

import (
	"github.com/gorilla/websocket"
	"sync/atomic"
	"testing"
	"time"
)

// 模拟拨号成功但尚未登记时 Close 已经返回；晚到的连接必须被主动关闭。
func TestClientsRejectLateDial(t *testing.T) {
	tc := &TcpClient{done: make(chan struct{})}
	if err := tc.Close(); err != nil {
		t.Fatal(err)
	}
	lateTCP := newTcpConn(nil)
	if tc.addConn(lateTCP) || tc.ConnCount() != 0 || atomic.LoadInt32(&lateTCP.closed) != 1 {
		t.Fatal("关闭后仍接收 TCP 连接")
	}
	wc := &WSClient{done: make(chan struct{})}
	if err := wc.Close(); err != nil {
		t.Fatal(err)
	}
	lateWS := newWSConn(nil)
	if wc.addConn(lateWS) || wc.ConnCount() != 0 || atomic.LoadInt32(&lateWS.closed) != 1 {
		t.Fatal("关闭后仍接收 WS 连接")
	}
}

// 已 Accept 或 Upgrade 的连接也不能绕过关闭状态，重新加入服务端。
func TestServersRejectLateRegistration(t *testing.T) {
	ts, err := CreateTcpServer("127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	if err := ts.Close(); err != nil {
		t.Fatal(err)
	}
	if ts.registerConn("late", newTcpConn(nil)) {
		t.Fatal("TCP 登记成功")
	}
	ws, err := CreateWSServer("127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	if err := ws.Close(); err != nil {
		t.Fatal(err)
	}
	if ws.registerConn(1, newWSConn(nil)) {
		t.Fatal("WS 登记成功")
	}
}

// 一个正常的业务包也必须遵守外层消息上限；超限由 WebSocket 层拒绝。
func TestWebSocketMessageLimit(t *testing.T) {
	cfg := DefaultWSNetConfig()
	cfg.MaxMessageSize = int64(HeadLength)
	ws, err := CreateWSServerWithConfig("127.0.0.1:0", cfg)
	if err != nil {
		t.Fatal(err)
	}
	defer ws.Close()
	c, _, err := websocket.DefaultDialer.Dial(normalizeWSURL(ws.Addr), nil)
	if err != nil {
		t.Fatal(err)
	}
	defer c.Close()
	frame, err := Encode(&DataProtocol{Head: Header{PackId: 42}, Data: []byte("x")})
	if err != nil {
		t.Fatal(err)
	}
	if err = c.WriteMessage(websocket.BinaryMessage, frame); err != nil {
		t.Fatal(err)
	}
	_ = c.SetReadDeadline(time.Now().Add(2 * time.Second))
	_, _, err = c.ReadMessage()
	if !websocket.IsCloseError(err, websocket.CloseMessageTooBig) {
		t.Fatalf("应由 WS 消息上限拒绝，得到 %v", err)
	}
}
