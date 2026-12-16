#ifndef SU_STD_THREAD_POOL_HPP
#define SU_STD_THREAD_POOL_HPP

#include "thread_pool_base.hpp"
#include <thread>
#include <vector>

namespace su
{
/// 使用 C++11 的 std::thread 创建工作线程。线程池由工作线程以外的所有者销毁。
class StdThreadPool : public thread_pool_detail::ThreadPoolBase
{
private:
    std::vector<std::thread> m_workers_;

    void StopAndJoin()
    {
        // 先唤醒等待中的线程，再在队列锁外等待所有线程退出。
        Stop();
        for (auto& worker : m_workers_)
            worker.join();
    }

public:
    StdThreadPool() : StdThreadPool(DEFAULT_THREAD_NUM) {}

    /// @brief 构造时启动工作线程。
    /// @param count 工作线程数，限制在 1 到 MAX_THREAD_NUM 之间。
    /// @param capacity 允许排队的任务数，默认 10000。传 0 时拒绝所有提交。
    /// @throws std::system_error 无法创建线程时，先回收已启动的线程，再抛出异常。
    StdThreadPool(unsigned int count, std::size_t capacity = kDefaultTaskCapacity)
        : ThreadPoolBase(count, capacity)
    {
        count = GetThreadNum();
        m_workers_.reserve(count);
        try
        {
            // 在容器中直接构造 std::thread，每个线程都执行当前实例的 RunWorker。
            for (unsigned int i = 0; i < count; ++i)
                m_workers_.emplace_back(&StdThreadPool::RunWorker, this);
        }
        catch (...)
        {
            // 构造失败时不会调用本类的析构函数，必须在这里回收已启动的线程。
            StopAndJoin();
            throw;
        }
    }

    /// 等待所有已接收的任务执行完成，再释放线程资源。
    ~StdThreadPool() { StopAndJoin(); }
};
}

#endif
