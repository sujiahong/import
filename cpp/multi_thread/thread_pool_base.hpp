#ifndef SU_THREAD_POOL_BASE_HPP
#define SU_THREAD_POOL_BASE_HPP

#include "future_task.hpp"
#include <cstdint>
#include <memory>
#include <stdexcept>

#define MAX_THREAD_NUM 50
#define DEFAULT_THREAD_NUM 10

namespace su
{
namespace thread_pool_detail
{
// 复用队列的锁，让取任务、统计忙碌数和判断空闲使用同一份状态。每个线程池有独立的队列。
class ThreadPoolBase : private TaskPool<TaskBase*>
{
private:
    using Queue = TaskPool<TaskBase*>;
    const unsigned int m_thread_count_;
    Condition m_idle_;
    unsigned int m_next_id_ = 0;
    unsigned int m_exited_ = 0;
    unsigned int m_busy_ = 0;
    std::uint64_t m_completed_ = 0;
    std::uint64_t m_failed_ = 0;
    std::uint64_t m_rejected_ = 0;

    struct WorkerContext
    {
        const ThreadPoolBase* pool;
        unsigned int id;
    };

    // 每个线程只保存自己的池和编号，Lambda 获取编号时不用给函数额外增加参数。
    static WorkerContext& CurrentWorker()
    {
        static thread_local WorkerContext worker = {nullptr, 0};
        return worker;
    }

    bool TakeTask(TaskBase*& task)
    {
        LockMutexGuard guard(m_mutex_);
        if (!PopTaskLocked(task))
        {
            ++m_exited_;
            return false;
        }
        // 取走最后一个任务后先增加忙碌数再解锁，避免 WaitIdle 在任务开始前就返回。
        ++m_busy_;
        return true;
    }

    // 捕获单个任务的异常，后续任务仍可由当前工作线程继续处理。
    static bool ExecuteTask(TaskBase* task, unsigned int id)
    {
        bool success = true;
        try
        {
            task->RunOnce(id);
        }
        catch (...)
        {
            success = false;
        }

        // 执行失败时也要遵守 ClearStat 的所有权约定。
        try
        {
            if (task->ClearStat())
                delete task;
        }
        catch (...)
        {
            // ClearStat 自身抛出异常时无法判断所有权，不能擅自删除调用方的对象。
            success = false;
        }
        return success;
    }

    void FinishTask(bool success)
    {
        LockMutexGuard guard(m_mutex_);
        --m_busy_;
        if (success)
            ++m_completed_;
        else
            ++m_failed_;
        if (m_busy_ == 0 && EmptyLocked())
            m_idle_.NotifyAll();
    }

protected:
    ThreadPoolBase(unsigned int count, std::size_t capacity)
        : Queue(capacity), m_thread_count_(count == 0 ? 1 : (count > MAX_THREAD_NUM ? MAX_THREAD_NUM : count)),
          m_idle_(m_mutex_) {}

    // 派生类必须先回收全部工作线程，再销毁这里的任务队列。
    ~ThreadPoolBase() = default;

    /// 工作线程启动时领取固定编号，从 0 开始，之后反复取任务直到队列关闭并清空。
    void RunWorker()
    {
        WorkerContext& worker = CurrentWorker();
        {
            LockMutexGuard guard(m_mutex_);
            worker.pool = this;
            worker.id = m_next_id_++;
        }
        TaskBase* task = nullptr;
        while (TakeTask(task))
        {
            // 任务执行和清理都放在队列锁外，允许其他线程并发提交、执行任务。
            const bool success = ExecuteTask(task, worker.id);
            FinishTask(success);
        }
        worker.pool = nullptr;
    }

public:
    /// 兼容原来的 Start 调用。构造时已启动，停止后不能重启，返回 false。
    bool Start() { return !IsStopped(); }

    // Stop 只关闭入队，已接收的任务会继续执行。析构时才等待全部线程退出。
    using Queue::Stop;
    using Queue::IsStopped;
    using Queue::Empty;

    /// @brief 手动取出队首任务，调用方接手执行和清理。此任务不计入线程池的执行统计和等待范围。
    /// @param[out] task 成功时接收任务，停止且队列为空时置空。
    /// @return 是否取得任务。
    bool PopTask(TaskBase*& task)
    {
        LockMutexGuard guard(m_mutex_);
        if (!PopTaskLocked(task))
        {
            task = nullptr;
            return false;
        }
        if (m_busy_ == 0 && EmptyLocked())
            m_idle_.NotifyAll();
        return true;
    }

    /// @brief 提交一个任务，不等待队列腾出空间。
    /// @param task 成功后由工作线程执行，并根据 ClearStat 决定是否释放。
    /// @return 空指针、队列已满或已停止时返回 false，未入队的任务仍由调用方管理。
    bool PushTask(TaskBase* task)
    {
        LockMutexGuard guard(m_mutex_);
        if (task && EnqueueLocked(task))
            return true;
        ++m_rejected_;
        return false;
    }

    /// @brief 提交 Lambda、普通函数或成员函数。例如 auto f = pool.Submit(Add, 1, 2)。
    /// @param func 要执行的函数
    /// @param args 函数参数，默认按值保存。传引用时用 std::ref，并保证对象在任务结束前有效
    /// @return 通过 future.get() 获取返回值，执行失败时 get() 抛出任务的原始异常。
    /// @throws std::runtime_error 队列已满或线程池已停止，提交时立即抛出。
    template<typename F, typename... Args>
    auto Submit(F&& func, Args&&... args)
        -> std::future<typename StoredTask<F, Args...>::Result>
    {
        using Task = StoredTask<F, Args...>;
        std::unique_ptr<Task> task(new Task(std::forward<F>(func), std::forward<Args>(args)...));
        auto result = task->GetFuture();
        // 工作线程可能立即执行并释放任务，因此必须在入队前取出 future。
        if (!PushTask(task.get()))
            throw std::runtime_error("Thread pool stopped or task queue full");
        task.release();
        return result;
    }

    /// @brief 等到队列为空，且工作线程已经完成任务和清理。返回后仍可继续提交任务。
    /// @throws std::logic_error 在本池任务中等待自身结束会死锁，因此拒绝该调用。
    void WaitIdle()
    {
        if (CurrentWorker().pool == this)
            throw std::logic_error("A worker cannot wait for its own pool");
        LockMutexGuard guard(m_mutex_);
        m_idle_.Wait([this] { return EmptyLocked() && m_busy_ == 0; });
    }

    /// @return 当前工作线程在本池的固定编号，范围为 0 到 GetThreadNum() - 1。
    /// @throws std::logic_error 调用线程不属于本线程池。
    unsigned int GetCurrentThreadId() const
    {
        const WorkerContext& worker = CurrentWorker();
        if (worker.pool != this)
            throw std::logic_error("Not a worker of this pool");
        return worker.id;
    }

    /// 构造时创建的工作线程数量。停止后该值保持不变。
    unsigned int GetThreadNum() const { return m_thread_count_; }

    /// 最大排队数量，不包含正在执行的任务。
    std::size_t GetTaskCapacity() const { return Capacity(); }

    /// 当前排队的任务数。
    std::size_t GetTaskNum() const { return TaskNum(); }

    /// 空闲线程数，不包含停止后已经退出的线程。
    unsigned int GetIdleThreadNum() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_thread_count_ - m_exited_ - m_busy_;
    }

    /// 正在执行任务或清理任务的线程数。
    unsigned int GetBusyThreadNum() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_busy_;
    }

    /// 累计执行成功的任务数，不含失败任务。
    std::uint64_t GetCompletedTaskNum() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_completed_;
    }

    /// 累计执行或清理时抛出异常的任务数，每个任务最多计一次。
    std::uint64_t GetFailedTaskNum() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_failed_;
    }

    /// 累计因队列已满、已经停止或空指针而被拒绝的任务数。
    std::uint64_t GetRejectedTaskNum() const
    {
        LockMutexGuard guard(m_mutex_);
        return m_rejected_;
    }
};
}
}

#endif
