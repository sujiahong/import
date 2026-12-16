#ifndef SU_THREAD_LOCK_HPP
#define SU_THREAD_LOCK_HPP

#include "../base/original_base.h"
#include <pthread.h>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <exception>
#include <mutex>
#include <system_error>
#include <utility>

namespace su
{
class Condition;

namespace lock_detail
{
// pthread 函数直接返回错误码。构造或加锁失败时不能继续执行受保护的代码。
inline void Check(int error, const char* operation)
{
    if (error != 0)
        throw std::system_error(error, std::generic_category(), operation);
}

// 解锁和析构不能向外抛异常。通知失败时任务可能已经入队，也不能向调用方报告提交失败。
inline void CheckNoexcept(int error, const char* operation) noexcept
{
    if (error != 0)
    {
        std::fprintf(stderr, "%s failed (pthread error %d)\n", operation, error);
        std::terminate();
    }
}

// Linux 下的限时等待需要绝对截止时间，使用的时钟必须与具体等待函数一致。
inline timespec Deadline(clockid_t clock, std::chrono::nanoseconds timeout)
{
    timespec now;
    if (clock_gettime(clock, &now) != 0)
        throw std::system_error(errno, std::generic_category(), "clock_gettime");
    // 先加整秒，再加不足一秒的纳秒，满十亿纳秒时向秒进位。
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(timeout);
    now.tv_sec += static_cast<time_t>(seconds.count());
    now.tv_nsec += static_cast<long>((timeout - seconds).count());
    if (now.tv_nsec >= 1000000000L)
    {
        ++now.tv_sec;
        now.tv_nsec -= 1000000000L;
    }
    return now;
}

// 普通锁和递归锁共用同一套加锁、解锁和超时处理，只有初始化属性不同。
template<bool Recursive>
class Mutex : public Noncopyable
{
    friend class su::Condition;
    pthread_mutex_t m_mutex_;

public:
    /// @throws std::system_error 锁属性配置或互斥锁初始化失败。
    Mutex()
    {
        if (!Recursive)
        {
            Check(pthread_mutex_init(&m_mutex_, nullptr), "pthread_mutex_init");
            return;
        }

        pthread_mutexattr_t attr;
        Check(pthread_mutexattr_init(&attr), "pthread_mutexattr_init");
        // 只有成功设置递归属性后才创建锁，避免递归锁意外变成普通锁。
        const int type_error = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        const int init_error = type_error == 0 ? pthread_mutex_init(&m_mutex_, &attr) : 0;
        // 先释放已经初始化的属性，再报告错误，避免构造异常时遗漏清理。
        CheckNoexcept(pthread_mutexattr_destroy(&attr), "pthread_mutexattr_destroy");
        Check(type_error, "pthread_mutexattr_settype");
        Check(init_error, "pthread_mutex_init");
    }

    ~Mutex() noexcept
    {
        CheckNoexcept(pthread_mutex_destroy(&m_mutex_), "pthread_mutex_destroy");
    }

    /// @brief 阻塞直到获得锁。递归锁每成功加锁一次，都要对应解锁一次。
    /// @throws std::system_error 加锁失败，lock_guard 构造随之失败。
    void lock()
    {
        Check(pthread_mutex_lock(&m_mutex_), "pthread_mutex_lock");
    }

    /// @brief 立即尝试加锁，不等待其他线程释放。
    /// @return 获得锁返回 true，锁正忙返回 false。仅成功时需要解锁。
    /// @throws std::system_error 除锁忙以外的 pthread 错误。
    bool try_lock()
    {
        const int error = pthread_mutex_trylock(&m_mutex_);
        if (error == EBUSY)
            return false;
        Check(error, "pthread_mutex_trylock");
        return true;
    }

    /// @brief 在指定时间内尝试加锁。
    /// @param timeout 最长等待时间，例如 std::chrono::milliseconds(100)。非正值只尝试一次。
    /// @return 获得锁返回 true，超时返回 false。
    /// @throws std::system_error 加锁操作失败。
    bool try_lock_for(std::chrono::nanoseconds timeout)
    {
        if (timeout.count() <= 0)
            return try_lock();
        // POSIX pthread_mutex_timedlock 使用系统实时时钟。
        const timespec deadline = Deadline(CLOCK_REALTIME, timeout);
        const int error = pthread_mutex_timedlock(&m_mutex_, &deadline);
        if (error == ETIMEDOUT)
            return false;
        Check(error, "pthread_mutex_timedlock");
        return true;
    }

    /// @param milliseconds 等待时间，单位为毫秒。例如 try_lock_for(100) 最多等待 100 毫秒。
    bool try_lock_for(int milliseconds)
    {
        return try_lock_for(std::chrono::milliseconds(milliseconds));
    }

    /// 释放当前线程持有的一次锁。通常由 lock_guard 或 unique_lock 自动调用。
    void unlock() noexcept
    {
        CheckNoexcept(pthread_mutex_unlock(&m_mutex_), "pthread_mutex_unlock");
    }
};
}

using LockMutex = lock_detail::Mutex<false>;
using LockMutexRecursive = lock_detail::Mutex<true>;
using LockMutexGuard = std::lock_guard<LockMutex>;
using LockMutexRecursiveGuard = std::lock_guard<LockMutexRecursive>;

/// 条件变量和一把普通互斥锁配合使用。所有 Wait 和 WaitFor 调用前都必须先持有这把锁。
/// 等待期间会自动释放锁，返回时已重新加锁。判断条件和修改条件也要使用同一把锁。
class Condition : public Noncopyable
{
private:
    LockMutex& m_mutex_;
    pthread_cond_t m_cond_;

    // deadline 是基于 CLOCK_MONOTONIC 的绝对截止时间。等待结束后已重新取得互斥锁。
    bool WaitUntil(const timespec& deadline)
    {
        const int error = pthread_cond_timedwait(&m_cond_, &m_mutex_.m_mutex_, &deadline);
        if (error == ETIMEDOUT)
            return false;
        lock_detail::Check(error, "pthread_cond_timedwait");
        return true;
    }

public:
    /// @param mutex 保护共享条件的互斥锁。它的生命周期必须长于本条件变量。
    /// @throws std::system_error 初始化失败。
    explicit Condition(LockMutex& mutex) : m_mutex_(mutex)
    {
        // 条件变量用单调时钟计算超时，避免修改系统时间影响等待时长。
        pthread_condattr_t attr;
        lock_detail::Check(pthread_condattr_init(&attr), "pthread_condattr_init");
        const int clock_error = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
        const int init_error = clock_error == 0 ? pthread_cond_init(&m_cond_, &attr) : 0;
        lock_detail::CheckNoexcept(pthread_condattr_destroy(&attr), "pthread_condattr_destroy");
        lock_detail::Check(clock_error, "pthread_condattr_setclock");
        lock_detail::Check(init_error, "pthread_cond_init");
    }

    ~Condition() noexcept
    {
        lock_detail::CheckNoexcept(pthread_cond_destroy(&m_cond_), "pthread_cond_destroy");
    }

    /// @brief 等待一次唤醒。可能发生虚假唤醒，返回后要重新检查条件。
    /// @throws std::system_error 等待操作失败。
    void Wait()
    {
        lock_detail::Check(pthread_cond_wait(&m_cond_, &m_mutex_.m_mutex_), "pthread_cond_wait");
    }

    /// @brief 等到指定条件成立。条件已经成立时立即返回。
    /// @param ready 在持锁状态下检查条件的函数，例如 [&] { return !queue.empty(); }
    template<typename Predicate>
    void Wait(Predicate ready)
    {
        // 即使收到通知，其他线程也可能先一步把任务取走。
        while (!ready())
            Wait();
    }

    /// @brief 在指定时间内等待一次唤醒。
    /// @param timeout 最长等待时间。非正值立即返回 false。
    /// @return 被唤醒返回 true，超时返回 false。需要确认条件成立时请使用带条件的重载。
    /// @throws std::system_error 等待操作失败。
    bool WaitFor(std::chrono::nanoseconds timeout)
    {
        if (timeout.count() <= 0)
            return false;
        return WaitUntil(lock_detail::Deadline(CLOCK_MONOTONIC, timeout));
    }

    /// @brief 限时等待条件成立，多次唤醒共用同一个等待期限。
    /// @param timeout 最长等待时间，例如 std::chrono::seconds(1)
    /// @param ready 在持锁状态下返回条件是否成立的函数
    /// @return 返回时条件成立为 true，超时且条件仍未成立为 false。
    template<typename Predicate>
    bool WaitFor(std::chrono::nanoseconds timeout, Predicate ready)
    {
        if (timeout.count() <= 0)
            return ready();
        // 只计算一次截止时间。即使多次收到无关通知，也不会重新开始计时。
        const timespec deadline = lock_detail::Deadline(CLOCK_MONOTONIC, timeout);
        while (!ready())
        {
            if (!WaitUntil(deadline))
                return ready(); // 超时后重新拿到锁时，条件可能已经成立。
        }
        return true;
    }

    /// @param milliseconds 最长等待时间，单位为毫秒。
    bool WaitFor(int milliseconds)
    {
        return WaitFor(std::chrono::milliseconds(milliseconds));
    }

    /// @param milliseconds 最长等待时间，单位为毫秒。
    /// @param ready 需要满足的条件，传 0 毫秒时也会检查一次。
    template<typename Predicate>
    bool WaitFor(int milliseconds, Predicate ready)
    {
        return WaitFor(std::chrono::milliseconds(milliseconds), std::move(ready));
    }

    /// 唤醒一个等待线程。例如队列中新加入了一个任务。
    void Notify() noexcept
    {
        lock_detail::CheckNoexcept(pthread_cond_signal(&m_cond_), "pthread_cond_signal");
    }

    /// 唤醒所有等待线程。例如队列已停止，需要让所有消费者退出。
    void NotifyAll() noexcept
    {
        lock_detail::CheckNoexcept(pthread_cond_broadcast(&m_cond_), "pthread_cond_broadcast");
    }
};
}

// 兼容已有宏调用。每次展开生成独立变量名，允许同一作用域中保护多把不同的锁。
#define SU_LOCK_JOIN_IMPL(a, b) a##b
#define SU_LOCK_JOIN(a, b) SU_LOCK_JOIN_IMPL(a, b)
#ifdef __COUNTER__
#define SU_LOCK_NAME(prefix) SU_LOCK_JOIN(prefix, __COUNTER__)
#else
#define SU_LOCK_NAME(prefix) SU_LOCK_JOIN(prefix, __LINE__)
#endif
#define MUTEX_RECURSIVE_GUARD(m) \
    ::su::LockMutexRecursiveGuard SU_LOCK_NAME(su_recursive_guard_){m};
#define MUTEX_GUARD(m) \
    ::su::LockMutexGuard SU_LOCK_NAME(su_mutex_guard_){m};

#endif
