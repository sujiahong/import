#ifndef SU_PTHREAD_POOL_HPP
#define SU_PTHREAD_POOL_HPP

#include "thread_pool_base.hpp"
#include <exception>
#include <pthread.h>
#include <system_error>
#include <vector>

namespace su
{
/// 使用 POSIX 的 pthread_create 创建工作线程。线程池由工作线程以外的所有者销毁。
class PThreadPool : public thread_pool_detail::ThreadPoolBase
{
private:
    std::vector<pthread_t> m_workers_;

    /// @brief 将 pthread 的入口参数还原为当前线程池，再执行公共的取任务循环。
    /// @param arg 创建线程时传入的 this 指针
    /// @return 工作线程退出时返回空指针。
    static void* ThreadEntry(void* arg)
    {
        static_cast<PThreadPool*>(arg)->RunWorker();
        return nullptr;
    }

    void StopAndJoin()
    {
        Stop();
        for (pthread_t worker : m_workers_)
        {
            // 回收失败时无法保证工作线程不再访问队列，不能继续销毁线程池。
            if (pthread_join(worker, nullptr) != 0)
                std::terminate();
        }
    }

public:
    PThreadPool() : PThreadPool(DEFAULT_THREAD_NUM) {}

    /// @brief 构造时启动工作线程，保留线程句柄用于析构时等待退出。
    /// @param count 工作线程数，限制在 1 到 MAX_THREAD_NUM 之间。
    /// @param capacity 允许排队的任务数，默认 10000。传 0 时拒绝所有提交。
    /// @throws std::system_error 无法创建线程时，先回收已启动的线程，再报告错误码。
    PThreadPool(unsigned int count, std::size_t capacity = kDefaultTaskCapacity)
        : ThreadPoolBase(count, capacity)
    {
        count = GetThreadNum();
        // 提前分配句柄空间，避免线程创建成功后因容器扩容失败而丢失句柄。
        m_workers_.reserve(count);
        for (unsigned int i = 0; i < count; ++i)
        {
            pthread_t worker;
            const int error = pthread_create(&worker, nullptr, &PThreadPool::ThreadEntry, this);
            if (error != 0)
            {
                // 只回收前面创建成功的线程。pthread_create 直接返回错误码，无需读取 errno。
                StopAndJoin();
                throw std::system_error(error, std::generic_category(), "pthread_create");
            }
            m_workers_.push_back(worker);
        }
    }

    /// 等待所有已接收的任务执行完成，再释放线程资源。
    ~PThreadPool() { StopAndJoin(); }
};
}

#endif
