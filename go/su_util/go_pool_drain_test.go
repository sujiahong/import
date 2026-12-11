package su_util

import (
	"sync"
	"sync/atomic"
	"testing"
	"time"
)

// 队列已满时停止接单：阻塞投递者必须醒来，而已经入队的任务仍须执行。
func TestStopAcceptingUnblocksBeforeDrain(t *testing.T) {
	gp := NewGoPool(1, 1)
	started, release := make(chan struct{}), make(chan struct{})
	gp.SendTask(0, func() { close(started); <-release })
	<-started
	var ran atomic.Bool
	gp.SendTask(0, func() { ran.Store(true) })
	sent := make(chan bool, 1)
	go func() { sent <- gp.SendTask(0, func() {}) }()
	gp.StopAccepting()
	select {
	case ok := <-sent:
		if ok {
			t.Fatal("停止后仍接单")
		}
	case <-time.After(time.Second):
		t.Fatal("投递者没有醒来")
	}
	close(release)
	if !gp.StopAndDrain(time.Second) || !ran.Load() {
		t.Fatal("已接收的任务没有排空")
	}
}

// 让两种投递方式与排空竞争，对比成功返回的数量和真正执行的数量。
func TestAcceptedCountMatchesDrain(t *testing.T) {
	for round := 0; round < 25; round++ {
		gp := NewGoPool(2, 8)
		var accepted, ran atomic.Int32
		var senders sync.WaitGroup
		start := make(chan struct{})
		first := make(chan struct{})
		var once sync.Once
		for i := 0; i < 8; i++ {
			senders.Add(1)
			go func(i int) {
				defer senders.Done()
				<-start
				for j := 0; j < 64; j++ {
					submit := gp.SendTask
					if i%2 == 1 {
						submit = gp.TrySendTask
					}
					if submit(uint64(i), func() { ran.Add(1) }) {
						accepted.Add(1)
						once.Do(func() { close(first) })
					}
				}
			}(i)
		}
		close(start)
		<-first
		if !gp.StopAndDrain(time.Second) {
			t.Fatal("排空超时")
		}
		senders.Wait()
		if accepted.Load() != ran.Load() {
			t.Fatalf("接收 %d，执行 %d", accepted.Load(), ran.Load())
		}
	}
}
