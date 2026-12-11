package su_util

import (
	"sync"
	"time"
)

// GoPool 按分片编号分配任务，同一分片的任务由一个 worker 顺序执行。
type GoPool struct {
	queues                             []chan func()  // 每个 worker 独占一条任务队列。
	submitMu                           sync.RWMutex   // 投递期间持读锁；关闭队列前用写锁等所有投递结束。
	stopSend                           chan struct{}  // 关闭后拒绝新任务，并唤醒队列已满时阻塞的投递者。
	abort                              chan struct{}  // 仅立即停止时关闭，通知 worker 不必排空。
	finished                           chan struct{}  // 所有 worker 退出后关闭。
	startOnce, admissionOnce, stopOnce sync.Once      // 启动、停止接单、停止 worker 各执行一次。
	wg                                 sync.WaitGroup // 统计仍在运行的 worker。
}

// NewGoPool 创建并启动任务池，queueSize 是每个 worker 的队列容量。
func NewGoPool(workers, queueSize uint32) *GoPool {
	if workers == 0 {
		workers = 1
	}
	gp := &GoPool{queues: make([]chan func(), workers), stopSend: make(chan struct{}), abort: make(chan struct{}), finished: make(chan struct{})}
	for i := range gp.queues {
		gp.queues[i] = make(chan func(), queueSize)
	}
	gp.Start()
	return gp
}

// Start 启动 worker；构造时已调用，重复调用不会增加 worker。
func (gp *GoPool) Start() {
	gp.startOnce.Do(func() {
		gp.wg.Add(len(gp.queues))
		for _, q := range gp.queues {
			go gp.run(q)
		}
	})
}

// run 从自己的队列依次取任务；队列关闭后会自然读完缓冲区。
func (gp *GoPool) run(q <-chan func()) {
	defer gp.wg.Done()
	for {
		select {
		case <-gp.abort:
			return
		case task, ok := <-q:
			if !ok {
				return
			}
			if task != nil {
				task()
			}
		}
	}
}

// StopAccepting 只停止接单，已接下的任务仍可执行。服务端可随后等待读协程退出。
func (gp *GoPool) StopAccepting() { gp.admissionOnce.Do(func() { close(gp.stopSend) }) }

// stop 先让所有投递结束，再关队列，避免返回投递成功后已经没有 worker。
func (gp *GoPool) stop(drain bool) {
	gp.stopOnce.Do(func() {
		gp.StopAccepting()
		gp.submitMu.Lock()
		if !drain {
			close(gp.abort)
		}
		for _, q := range gp.queues {
			close(q)
		}
		gp.submitMu.Unlock()
		go func() { gp.wg.Wait(); close(gp.finished) }()
	})
}

// Stop 立即停止，不保证执行队列中尚未开始的任务。
func (gp *GoPool) Stop() { gp.stop(false) }

// StopAndDrain 排空已接收的任务；超时或之前已调用立即停止时返回 false。
func (gp *GoPool) StopAndDrain(timeout time.Duration) bool {
	if gp == nil {
		return true
	}
	gp.stop(true)
	select {
	case <-gp.abort:
		return false
	default:
	}
	if timeout <= 0 {
		<-gp.finished
		return true
	}
	timer := time.NewTimer(timeout)
	defer timer.Stop()
	select {
	case <-gp.finished:
		return true
	case <-timer.C:
		return false
	}
}

// SendTask 等到分片有空位再投递；关闭期间被唤醒的调用可返回 false。
func (gp *GoPool) SendTask(id uint64, task func()) bool { return gp.submit(id, task, true) }

// TrySendTask 不等待空位，队列满或已停止接单都返回 false。
func (gp *GoPool) TrySendTask(id uint64, task func()) bool { return gp.submit(id, task, false) }

// submit 用同一把锁保护“检查是否接单”和“写队列”，与关闭队列互斥。
func (gp *GoPool) submit(id uint64, task func(), wait bool) bool {
	if gp == nil {
		return false
	}
	gp.submitMu.RLock()
	defer gp.submitMu.RUnlock()
	select {
	case <-gp.stopSend:
		return false
	default:
	}
	q := gp.queues[id%uint64(len(gp.queues))]
	if !wait {
		select {
		case q <- task:
			return true
		default:
			return false
		}
	}
	select {
	case q <- task:
		return true
	case <-gp.stopSend:
		return false
	}
}
