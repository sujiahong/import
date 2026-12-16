///
///简单定时器
///

#ifndef _TIMER_HPP_
#define _TIMER_HPP_

#include <set>
#include <vector>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <climits>
#include "../multi_thread/thread_lock.hpp"
#include "../multi_thread/std_thread_pool.hpp"
#include "../multi_thread/task_pool.hpp"
#include "time_function.hpp"

namespace su
{

struct TimerKey
{
    unsigned long long expire_time;
    unsigned long long timer_id;
    TimerKey()
    {
        expire_time = 0;
        timer_id = 0;
    }
    bool operator < (const TimerKey& a_other) const
    {
        if(expire_time == a_other.expire_time)
            return (timer_id < a_other.timer_id);
        return (expire_time < a_other.expire_time);
    }
};

class TaskTimer: public TaskBase
{
private:
    unsigned long long m_timer_id_;
    TaskBase* m_task_ptr_;
public:
    TaskTimer(unsigned long long a_timer_id, TaskBase* a_task_ptr):m_timer_id_(a_timer_id),m_task_ptr_(a_task_ptr)
    {}
    ~TaskTimer()
    {}
    void RunOnce(unsigned int a_thread_id)//////ron
    {
        if (m_task_ptr_)
            m_task_ptr_->RunOnce(a_thread_id);
    }
};

struct TimerValue
{
    unsigned int interval;
    int count;
    TaskBase* task_ptr;
    TimerValue()
    {
        interval = 0;
        count = 0;
        task_ptr = 0;
    }
};

class SimpleTimer: public Noncopyable
{
private:
    std::set<TimerKey> m_timer_set_;
    std::unordered_map<unsigned long long, TimerValue> m_timer_handler_map_;
    struct TimerKey m_tmp_key_;/////////插入，查找临时使用
    struct TimerValue m_tmp_val_;/////////插入，查找临时使用
    mutable LockMutex m_timer_mutex_;
    bool m_stopping_ = false;
    std::condition_variable_any m_wakeup_;
    StdThreadPool m_pool_;
    std::thread m_scheduler_;
private:
    // 调度线程持有 m_timer_mutex_ 时调用。停止调度并等待它退出后，才会关闭私有线程池。
    void FindExpiredAndHandle()
    {
        m_tmp_key_.expire_time = SecondTime();
        m_tmp_key_.timer_id = ULLONG_MAX;
        std::set<struct TimerKey>::iterator itor = m_timer_set_.lower_bound(m_tmp_key_);
        std::vector<struct TimerKey> vec(m_timer_set_.begin(), itor);
        for (const TimerKey& key : vec)
        {
            auto it = m_timer_handler_map_.find(key.timer_id);
            if (it == m_timer_handler_map_.end())
            {
                m_timer_set_.erase(key);
                continue;
            }

            TimerValue& timer = it->second;
            const bool repeat = timer.count > 0 || (timer.count < 0 && timer.interval != 0);
            if (!repeat)
            {
                // 队列满时保留原来的到期时间和任务，下次调度再试，不能提前删除任务。
                if (timer.task_ptr && !m_pool_.PushTask(timer.task_ptr))
                    break;
                m_timer_handler_map_.erase(it);
                m_timer_set_.erase(key);
                continue;
            }

            // 只有提交成功才扣除重复次数、更新下一次触发时间。失败时自动回收本次包装对象。
            std::unique_ptr<TaskTimer> task(new TaskTimer(key.timer_id, timer.task_ptr));
            if (!m_pool_.PushTask(task.get()))
                break;
            task.release();
            if (timer.count > 0)
                --timer.count;
            m_timer_set_.erase(key);
            TimerKey next = key;
            next.expire_time += timer.interval;
            m_timer_set_.insert(next);
        }
    }
    void ThreadFunc()
    {
        std::unique_lock<LockMutex> lock(m_timer_mutex_);
        while (!m_stopping_)
        {
            FindExpiredAndHandle();
            // 等待时释放定时器锁，析构时可以立即唤醒调度线程。
            m_wakeup_.wait_for(lock, std::chrono::milliseconds(100), [this] { return m_stopping_; });
        }
    }

public:
    SimpleTimer() = default;

    void InitTimerDataFromRedis()
    {}

    ~SimpleTimer()
    {
        {
            LockMutexGuard guard(m_timer_mutex_);
            m_stopping_ = true;
            m_wakeup_.notify_all();
        }
        // 在锁外等待，避免调度线程醒来后无法获取锁。随后 m_pool_ 析构并处理完已提交任务。
        if (m_scheduler_.joinable())
            m_scheduler_.join();
    }

public:
    inline void Start()
    {
        LockMutexGuard guard(m_timer_mutex_);
        if (!m_stopping_ && !m_scheduler_.joinable())
            m_scheduler_ = std::thread(&SimpleTimer::ThreadFunc, this);
    }

    inline unsigned long long RunAt(TaskBase* a_task_ptr, unsigned long long a_timestamp)
    {
        MUTEX_GUARD(m_timer_mutex_)
        m_tmp_key_.timer_id = NanoTime();
        m_tmp_key_.expire_time = a_timestamp;
        m_timer_set_.insert(m_tmp_key_);
        m_tmp_val_.interval = 0;
        m_tmp_val_.count = 0;
        m_tmp_val_.task_ptr = a_task_ptr;
        m_timer_handler_map_[m_tmp_key_.timer_id] = m_tmp_val_;
        return  m_tmp_key_.timer_id;
    }

    inline unsigned long long RunAfter(TaskBase* a_task_ptr, unsigned long long a_when)
    {
        return RunAt(a_task_ptr, SecondTime()+a_when);
    }

    inline unsigned long long RunEvery(TaskBase* a_task_ptr, unsigned long long a_interval, int a_count = -1)
    {
        MUTEX_GUARD(m_timer_mutex_)
        m_tmp_key_.timer_id = NanoTime();
        m_tmp_key_.expire_time = SecondTime()+a_interval;
        m_timer_set_.insert(m_tmp_key_);
        m_tmp_val_.interval = (unsigned int)a_interval;
        m_tmp_val_.count = a_count;
        m_tmp_val_.task_ptr = a_task_ptr;
        m_timer_handler_map_[m_tmp_key_.timer_id] = m_tmp_val_;
        return  m_tmp_key_.timer_id;
    }

    inline void SetRepeatCount(unsigned long long a_itmer_id, int a_count)//////设置重复次数 -1 无限循环
    {
        MUTEX_GUARD(m_timer_mutex_)
        std::unordered_map<unsigned long long, TimerValue>::iterator itor = m_timer_handler_map_.find(a_itmer_id);
        if (itor != m_timer_handler_map_.end())
        {
            itor->second.count = a_count;
        }
    }

    inline void Cancel(unsigned long long a_id)
    {
        MUTEX_GUARD(m_timer_mutex_)
        std::unordered_map<unsigned long long, TimerValue>::iterator map_itor = m_timer_handler_map_.find(a_id);
        if (map_itor != m_timer_handler_map_.end())
        {
            if (map_itor->second.task_ptr)
                delete map_itor->second.task_ptr;
            m_timer_handler_map_.erase(map_itor);
        }
    }

};



}


#endif
