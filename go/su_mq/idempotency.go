package su_mq

import (
	"context"
	"sync"
)

// Idempotency 定义消息幂等检查和处理成功后的标记接口。
type Idempotency interface {
	Seen(ctx context.Context, key string) (bool, error)
	Mark(ctx context.Context, key string) error
}

// IdempotencyLocker 是可选接口：同一业务 ID 要排队，不同 ID 可并行。
// 从检查是否处理过，一直到业务完成并记录成功，都要持有此 ID 的锁。
type IdempotencyLocker interface {
	LockMessage(context.Context, string) (release func(), err error)
}

// messageLocks 只为正在处理的 ID 留一个等待信号，处理结束即删除。
type messageLocks struct {
	mu   sync.Mutex
	busy map[string]chan struct{} // key 是业务 ID；关闭对应通道会唤醒等待者。
}

// LockMessage 等待前一个处理者释放 ID；等待期间可通过 ctx 取消。
func (l *messageLocks) LockMessage(ctx context.Context, key string) (func(), error) {
	for {
		if err := ctx.Err(); err != nil {
			return nil, err
		}
		l.mu.Lock()
		if l.busy == nil {
			l.busy = make(map[string]chan struct{})
		}
		done := l.busy[key]
		if done == nil {
			done = make(chan struct{})
			l.busy[key] = done
			l.mu.Unlock()
			return func() {
				l.mu.Lock()
				delete(l.busy, key)
				close(done)
				l.mu.Unlock()
			}, nil
		}
		l.mu.Unlock()
		select {
		case <-ctx.Done():
			return nil, ctx.Err()
		case <-done:
		}
	}
}

// NopIdempotency 是不做幂等检查的默认实现。
type NopIdempotency struct{}

// Seen 永远返回未处理。
func (NopIdempotency) Seen(ctx context.Context, key string) (bool, error) {
	return false, nil
}

// Mark 忽略幂等标记并返回成功。
func (NopIdempotency) Mark(ctx context.Context, key string) error {
	return nil
}

// MemoryIdempotency 使用内存 map 保存已处理消息 ID。
type MemoryIdempotency struct {
	locks messageLocks        // 共享该实例的消费者也共享同一套业务 ID 锁。
	mu    sync.Mutex          // 保护 seen。
	seen  map[string]struct{} // 已处理消息 ID 集合。
}

// NewMemoryIdempotency 创建内存幂等记录器。
func NewMemoryIdempotency() *MemoryIdempotency {
	return &MemoryIdempotency{seen: make(map[string]struct{})}
}

// LockMessage 按 ID 排队，拿到锁后仍需调用 Seen 判断前一个处理者是否成功。
func (i *MemoryIdempotency) LockMessage(ctx context.Context, key string) (func(), error) {
	if i == nil {
		return func() {}, nil
	}
	return i.locks.LockMessage(ctx, key)
}

// Seen 判断消息 ID 是否已在内存中标记。
func (i *MemoryIdempotency) Seen(ctx context.Context, key string) (bool, error) {
	if i == nil {
		return false, nil
	}
	i.mu.Lock()
	defer i.mu.Unlock()
	_, ok := i.seen[key]
	return ok, nil
}

// Mark 将消息 ID 标记为已处理。
func (i *MemoryIdempotency) Mark(ctx context.Context, key string) error {
	if i == nil {
		return nil
	}
	i.mu.Lock()
	defer i.mu.Unlock()
	if i.seen == nil {
		i.seen = make(map[string]struct{})
	}
	i.seen[key] = struct{}{}
	return nil
}
