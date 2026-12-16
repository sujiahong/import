#ifdef NDEBUG
#undef NDEBUG
#endif
#include "multi_thread/std_thread_pool.hpp"
#include "multi_thread/pthread_pool.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <future>
#include <memory>
#include <type_traits>

namespace
{
void TestStopAndDrain()
{
    su::TaskPool<int> queue;
    const auto& view = queue;
    static_assert(std::is_same<decltype(view.TaskNum()), std::size_t>::value, "task count");
    assert(!view.IsStopped() && view.Empty());
    const int first = 1;
    assert(queue.PushTask(first) && queue.PushTask(2));
    queue.Stop();
    queue.Stop();
    assert(view.IsStopped() && !queue.PushTask(3) && view.TaskNum() == 2);

    int value = -1;
    assert(queue.PopTask(value) && value == 1);
    assert(queue.PopTask(value) && value == 2);
    assert(view.Empty() && !queue.PopTask(value) && value == 2);

    su::TaskPool<std::unique_ptr<int>> owners(1);
    assert(owners.Capacity() == 1);
    std::unique_ptr<int> item(new int(42));
    assert(owners.PushTask(std::move(item)) && !item);
    std::unique_ptr<int> overflow(new int(100));
    assert(!owners.PushTask(std::move(overflow)) && *overflow == 100);
    owners.Stop();
    assert(owners.PopTask(item) && *item == 42);
    // 提交被拒绝时，调用方仍持有原对象。
    assert(!owners.PushTask(std::move(item)) && item && *item == 42);
}

void TestWakeAll()
{
    su::TaskPool<int> queue;
    std::atomic<int> ready{0};
    std::vector<std::thread> consumers;
    for (int i = 0; i < 8; ++i)
    {
        consumers.emplace_back([&] {
            int value = 0;
            ++ready;
            assert(!queue.PopTask(value));
        });
    }
    while (ready != 8)
        std::this_thread::yield();
    queue.Stop();
    for (auto& consumer : consumers)
        consumer.join();
}

void TestConcurrentStop()
{
    su::TaskPool<int> queue;
    std::atomic<int> accepted{0}, consumed{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
    {
        threads.emplace_back([&] {
            int value;
            while (queue.PopTask(value))
                consumed += value;
        });
        threads.emplace_back([&] {
            for (int j = 0; j < 1000 && queue.PushTask(1); ++j)
                ++accepted;
        });
    }
    while (accepted < 100)
        std::this_thread::yield();
    queue.Stop();
    for (auto& thread : threads)
        thread.join();
    assert(accepted == consumed && queue.Empty());
}

struct CountTask : su::TaskBase
{
    std::atomic<int>& ran;
    std::atomic<int>& destroyed;

    CountTask(std::atomic<int>& ran, std::atomic<int>& destroyed)
        : ran(ran), destroyed(destroyed) {}
    ~CountTask() override { ++destroyed; }
    void RunOnce(unsigned int) override { ++ran; }
};

struct BlockingTask : su::TaskBase
{
    std::promise<void> started;
    std::promise<void> release;
    int runs = 0;
    unsigned int id = 99;

    void RunOnce(unsigned int thread_id) override
    {
        id = thread_id;
        ++runs;
        started.set_value();
        release.get_future().wait();
    }

    bool ClearStat() override { return false; }
};

template<typename Pool>
void TestThreadPool()
{
    std::atomic<int> ran{0}, destroyed{0};
    BlockingTask first;
    {
        Pool pool(1);
        assert(pool.Start() && pool.GetThreadNum() == 1);
        assert(!pool.PushTask(nullptr));
        assert(pool.PushTask(&first));
        first.started.get_future().wait();

        // 唯一的工作线程尚未执行完第一个任务，确保关闭时队列中还有待处理任务。
        for (int i = 0; i < 100; ++i)
            assert(pool.PushTask(new CountTask(ran, destroyed)));
        pool.Stop();
        assert(pool.IsStopped() && !pool.Start() && pool.GetTaskNum() == 100);
        std::unique_ptr<CountTask> rejected(new CountTask(ran, destroyed));
        assert(!pool.PushTask(rejected.get()));
        first.release.set_value();
    }
    // 离开作用域时必须已全部执行并释放，ClearStat 返回 false 的任务仍由调用方持有。
    assert(first.runs == 1 && ran == 100 && destroyed == 101);

    {
        Pool pool(4);
        for (int i = 0; i < 100; ++i)
            assert(pool.PushTask(new CountTask(ran, destroyed)));
        // 不显式 Stop，析构也必须等待所有任务完成。
    }
    assert(ran == 200 && destroyed == 201);

    Pool stopped(0);
    assert(stopped.GetThreadNum() == 1);
    stopped.Stop();
    su::TaskBase* task = &first;
    assert(!stopped.PopTask(task) && task == nullptr);
}

template<typename Error, typename F>
void ExpectThrows(F func)
{
    try
    {
        func();
        assert(false && "expected exception");
    }
    catch (const Error&) {}
}

int Add(int a, int b) { return a + b; }

struct ThrowingTask : su::TaskBase
{
    std::atomic<int>& destroyed;
    explicit ThrowingTask(std::atomic<int>& count) : destroyed(count) {}
    ~ThrowingTask() override { ++destroyed; }
    void RunOnce(unsigned int) override { throw 42; }
};

template<typename Pool>
void TestSubmit()
{
    std::atomic<int> destroyed{0};
    Pool pool(1);
    assert(pool.GetTaskCapacity() == su::kDefaultTaskCapacity);
    assert(pool.PushTask(new ThrowingTask(destroyed)));
    auto error = pool.Submit([]() -> int { throw std::invalid_argument("bad argument"); });
    auto sum = pool.Submit(Add, 10, 20);
    int x = 1;
    auto update = pool.Submit([](int& n) { ++n; }, std::ref(x));
    auto size = pool.Submit(&std::string::size, std::string("test"));
    auto moved = pool.Submit([](std::unique_ptr<int> n) { return n; },
                             std::unique_ptr<int>(new int(12)));
    // 任务从内部等待自己会死锁，应通过 future 收到异常，并能继续执行下一项任务。
    auto self_wait = pool.Submit([&] { pool.WaitIdle(); });
    auto id = pool.Submit([&] { return pool.GetCurrentThreadId(); });
    pool.WaitIdle();
    assert(destroyed == 1);
    ExpectThrows<std::invalid_argument>([&] { error.get(); });
    ExpectThrows<std::logic_error>([&] { self_wait.get(); });
    ExpectThrows<std::logic_error>([&] { pool.GetCurrentThreadId(); });
    update.get();
    assert(sum.get() == 30 && x == 2 && size.get() == 4 && *moved.get() == 12);
    assert(id.get() == 0 && pool.GetCompletedTaskNum() == 5);
    assert(pool.GetFailedTaskNum() == 3 && pool.GetRejectedTaskNum() == 0);
    assert(pool.GetIdleThreadNum() == 1 && pool.GetBusyThreadNum() == 0);
    // WaitIdle 不会关闭线程池。
    assert(pool.Submit([] { return 9; }).get() == 9);
    pool.WaitIdle();
    assert(pool.GetCompletedTaskNum() == 6);
}

template<typename Pool>
void TestCapacityAndWait()
{
    BlockingTask first;
    Pool pool(1, 1);
    assert(pool.GetTaskCapacity() == 1);
    assert(pool.PushTask(&first));
    first.started.get_future().wait();
    assert(first.id == 0 && pool.Empty() && pool.GetBusyThreadNum() == 1);
    // 队列为空，工作线程仍在执行。两个等待者都必须等到执行和清理完成。
    auto wait1 = std::async(std::launch::async, [&] { pool.WaitIdle(); });
    auto wait2 = std::async(std::launch::async, [&] { pool.WaitIdle(); });
    assert(wait1.wait_for(std::chrono::milliseconds(5)) == std::future_status::timeout);
    assert(wait2.wait_for(std::chrono::milliseconds(5)) == std::future_status::timeout);

    auto queued = pool.Submit(Add, 2, 3);
    su::TaskBase rejected;
    assert(!pool.PushTask(&rejected));
    ExpectThrows<std::runtime_error>([&] { pool.Submit([] {}); });
    assert(pool.GetTaskNum() == 1 && pool.GetRejectedTaskNum() == 2);
    pool.Stop();
    first.release.set_value();
    wait1.get();
    wait2.get();
    assert(queued.get() == 5 && pool.GetCompletedTaskNum() == 2);
    assert(pool.GetBusyThreadNum() == 0 && pool.Empty());
    ExpectThrows<std::runtime_error>([&] { pool.Submit([] {}); });
    assert(pool.GetRejectedTaskNum() == 3);

    Pool zero(1, 0);
    assert(!zero.PushTask(&rejected));
    zero.WaitIdle();
}

template<typename Pool>
void TestWorkerIds()
{
    BlockingTask tasks[4];
    Pool pool(4);
    // 四个任务同时阻塞，确保分别由四个工作线程领取。
    for (auto& task : tasks)
        assert(pool.PushTask(&task));
    unsigned int seen = 0;
    for (auto& task : tasks)
    {
        task.started.get_future().wait();
        assert(task.id < 4);
        seen |= 1u << task.id;
    }
    assert(seen == 15 && pool.GetBusyThreadNum() == 4 && pool.GetIdleThreadNum() == 0);
    for (auto& task : tasks)
        task.release.set_value();
    pool.WaitIdle();
    assert(pool.GetIdleThreadNum() == 4 && pool.GetCompletedTaskNum() == 4);
}

template<typename Pool>
void TestPoolFeatures()
{
    TestThreadPool<Pool>();
    TestSubmit<Pool>();
    TestCapacityAndWait<Pool>();
    TestWorkerIds<Pool>();
}

}

int main()
{
    TestStopAndDrain();
    TestWakeAll();
    TestConcurrentStop();
    TestPoolFeatures<su::StdThreadPool>();
    TestPoolFeatures<su::PThreadPool>();
}
