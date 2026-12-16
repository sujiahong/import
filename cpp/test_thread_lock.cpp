#ifdef NDEBUG
#undef NDEBUG
#endif

#include "multi_thread/thread_lock.hpp"
#include <atomic>
#include <cassert>
#include <future>
#include <thread>
#include <type_traits>
#include <vector>

namespace
{
using namespace std::chrono;

static_assert(!std::is_move_constructible<su::LockMutex>::value, "mutex must stay in place");
static_assert(!std::is_copy_constructible<su::LockMutexRecursive>::value, "mutex cannot be copied");
static_assert(!std::is_move_constructible<su::Condition>::value, "condition must stay in place");

template<typename Mutex>
void TestTimedLock()
{
    Mutex mutex;
    assert(mutex.try_lock_for(0));
    // 另一个线程持有锁时，立即尝试和限时尝试都应失败。
    std::thread blocked([&] {
        assert(!mutex.try_lock());
        assert(!mutex.try_lock_for(-1));
        const auto start = steady_clock::now();
        assert(!mutex.try_lock_for(milliseconds(10)));
        assert(steady_clock::now() - start >= milliseconds(8));
    });
    blocked.join();

    // 等待期间释放锁，等待者应该能够得到锁。
    std::promise<void> ready;
    std::thread waiter([&] {
        ready.set_value();
        std::unique_lock<Mutex> lock(mutex, milliseconds(2000));
        assert(lock.owns_lock());
    });
    ready.get_future().wait();
    std::this_thread::sleep_for(milliseconds(2));
    mutex.unlock();
    waiter.join();
    assert(mutex.try_lock_for(50));
    mutex.unlock();
}

void TestGuards()
{
    su::LockMutex a, b;
    su::LockMutexRecursive recursive;
    try
    {
        MUTEX_GUARD(a);
        MUTEX_GUARD(b);
        MUTEX_RECURSIVE_GUARD(recursive);
        MUTEX_RECURSIVE_GUARD(recursive);
        assert(recursive.try_lock());
        recursive.unlock();
        assert(recursive.try_lock_for(5));
        recursive.unlock();
        throw 1;
    }
    catch (int) {}

    // 异常离开作用域时，普通锁和每一次递归加锁都应自动释放。
    std::thread check([&] {
        assert(a.try_lock() && b.try_lock() && recursive.try_lock());
        recursive.unlock();
        b.unlock();
        a.unlock();
    });
    check.join();
}

void TestCondition()
{
    su::LockMutex mutex;
    su::Condition condition(mutex);
    bool ready = false;
    {
        su::LockMutexGuard guard(mutex);
        assert(!condition.WaitFor(0));
        assert(!condition.WaitFor(-1, [&] { return ready; }));
        assert(condition.WaitFor(0, [] { return true; }));
        assert(!condition.WaitFor(milliseconds(5), [&] { return ready; }));
    }

    std::promise<void> waiting;
    std::thread waiter([&] {
        su::LockMutexGuard guard(mutex);
        waiting.set_value();
        assert(condition.WaitFor(seconds(2), [&] { return ready; }));
    });
    waiting.get_future().wait();
    {
        su::LockMutexGuard guard(mutex);
        ready = true;
        condition.Notify();
    }
    waiter.join();

    // 多个消费者等待同一条件，通知全部后都要重新获得锁、检查条件。
    ready = false;
    std::vector<std::thread> workers;
    int entered = 0;
    su::Condition all_waiting(mutex);
    for (int i = 0; i < 4; ++i)
        workers.emplace_back([&] {
            su::LockMutexGuard guard(mutex);
            ++entered;
            all_waiting.Notify();
            condition.Wait([&] { return ready; });
        });
    {
        su::LockMutexGuard guard(mutex);
        assert(all_waiting.WaitFor(2000, [&] { return entered == 4; }));
        ready = true;
        condition.NotifyAll();
    }
    for (auto& worker : workers)
        worker.join();
}

void TestTimeoutWithNotifications()
{
    su::LockMutex mutex;
    su::Condition condition(mutex);
    std::atomic<bool> done{false};
    // 周期性唤醒，但条件始终不成立。总等待时间不能随每次唤醒重新计时。
    std::thread notifier([&] {
        for (int i = 0; i < 500 && !done; ++i)
        {
            std::this_thread::sleep_for(milliseconds(2));
            condition.Notify();
        }
    });
    {
        su::LockMutexGuard guard(mutex);
        const auto start = steady_clock::now();
        assert(!condition.WaitFor(40, [] { return false; }));
        const auto elapsed = steady_clock::now() - start;
        assert(elapsed >= milliseconds(35) && elapsed < milliseconds(800));
    }
    done = true;
    notifier.join();
}
}

int main()
{
    TestTimedLock<su::LockMutex>();
    TestTimedLock<su::LockMutexRecursive>();
    TestGuards();
    TestCondition();
    TestTimeoutWithNotifications();
}
