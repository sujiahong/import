#ifndef SU_TASK_POOL_HPP
#define SU_TASK_POOL_HPP

#include "../base/original_base.h"
#include "thread_lock.hpp"
#include <cstddef>
#include <list>
#include <utility>

namespace su
{
class TaskBase : public Noncopyable
{
public:
    virtual ~TaskBase() = default;
    // 普通任务收到的是池内固定编号，从 0 开始，不是操作系统的线程 ID。
    virtual void RunOnce(unsigned int /*a_thread_id*/ = 0) {}
    virtual void RunOnce(unsigned int /*a_thread_id*/, unsigned long long /*a_timer_id*/) {}

    // 任务执行完后返回 true 表示由线程池释放，返回 false 表示生命周期由调用方管理。
    virtual bool ClearStat() { return true; }
};

constexpr std::size_t kDefaultTaskCapacity = 10000;

/// 线程安全的先进先出队列。Stop 关闭入队，已经入队的任务仍可取出。
/// 单独使用时，调用方负责停止生产者，调用 Stop，并等待消费者退出后再销毁队列。
template<typename T>
class TaskPool : public Noncopyable
{
protected:
    // 线程池在同一把锁下完成取任务和更新忙碌线程数，避免 WaitIdle 误判。
    mutable LockMutex m_mutex_;

private:
    Condition m_cond_;
    std::list<T> m_task_list_;
    const std::size_t m_capacity_;
    bool m_stop_ = false;
    std::size_t m_waiting_ = 0;

    // 等待正常结束或抛出异常时都要撤销登记，避免析构时一直等待已经离开的线程。
    void EndWaitLocked()
    {
        --m_waiting_;
        if (m_waiting_ == 0 && m_stop_)
            m_cond_.NotifyAll();
    }

protected:
    // 名称以 Locked 结尾的函数要求调用者已经持有 m_mutex_。
    bool EmptyLocked() const { return m_task_list_.empty(); }

    template<typename U>
    bool EnqueueLocked(U&& task)
    {
        // 检查和插入在同一个临界区内，多个生产者同时提交也不会超过上限。
        // 先检查再移动，提交失败时保留调用方的对象。
        if (m_stop_ || m_task_list_.size() >= m_capacity_)
            return false;
        m_task_list_.push_back(std::forward<U>(task));
        m_cond_.Notify();
        return true;
    }

    bool PopTaskLocked(T& task)
    {
        if (EmptyLocked() && !m_stop_)
        {
            ++m_waiting_;
            try
            {
                // 每次醒来都要重新检查队列，其他消费者可能先一步取走任务。
                m_cond_.Wait([this] { return !EmptyLocked() || m_stop_; });
            }
            catch (...)
            {
                EndWaitLocked();
                throw;
            }
            EndWaitLocked();
        }
        // 即使已停止，也要让消费者取完剩余任务。
        if (EmptyLocked())
            return false;
        task = std::move(m_task_list_.front());
        m_task_list_.pop_front();
        return true;
    }

public:
    TaskPool() : TaskPool(kDefaultTaskCapacity) {}

    /// @param capacity 最多允许排队的任务数，不包括执行中的任务。传 0 时拒绝所有提交。
    explicit TaskPool(std::size_t capacity) : m_cond_(m_mutex_), m_capacity_(capacity) {}

    ~TaskPool()
    {
        LockMutexGuard guard(m_mutex_);
        m_stop_ = true;
        // 唤醒不等于退出。等已阻塞的 PopTask 重新拿到锁、离开等待区，再销毁条件变量。
        m_cond_.NotifyAll();
        m_cond_.Wait([this] { return m_waiting_ == 0; });
    }

    /// 停止接收新任务并唤醒所有消费者。可重复调用，停止后不能重新开启。
    void Stop()
    {
        LockMutexGuard guard(m_mutex_);
        if (m_stop_)
            return;
        m_stop_ = true;
        m_cond_.NotifyAll();
    }

    /// @brief 按入队顺序取出一个任务。运行中队列为空时阻塞等待。
    /// @param[out] task 成功时接收队首任务，失败时保持原值。
    /// @return 成功返回 true。队列已停止且剩余任务已取完时返回 false。
    bool PopTask(T& task)
    {
        LockMutexGuard guard(m_mutex_);
        return PopTaskLocked(task);
    }

    /// 拷贝入队。队列已满或停止时立即返回 false。
    bool PushTask(const T& task)
    {
        LockMutexGuard guard(m_mutex_);
        return EnqueueLocked(task);
    }

    /// 移动入队，支持 std::unique_ptr。队列已满或停止时返回 false，保留原对象。
    bool PushTask(T&& task)
    {
        LockMutexGuard guard(m_mutex_);
        return EnqueueLocked(std::move(task));
    }

    /// 是否已停止接收新任务。返回 true 时队列中仍可能有待处理任务。
    bool IsStopped() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_stop_;
    }

    /// 返回当前排队的任务数，不包括已取出、正在执行的任务。
    std::size_t TaskNum() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_task_list_.size();
    }

    /// 返回检查时队列是否为空。多线程取任务时应直接判断 PopTask 的返回值。
    bool Empty() const
    {
        LockMutexGuard guard(m_mutex_);
        return EmptyLocked();
    }

    /// 返回构造时指定的排队上限。
    std::size_t Capacity() const { return m_capacity_; }
};
}

#endif
