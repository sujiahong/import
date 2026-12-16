#ifndef SU_FUTURE_TASK_HPP
#define SU_FUTURE_TASK_HPP

#include "task_pool.hpp"
#include <exception>
#include <functional>
#include <future>
#include <tuple>
#include <type_traits>
#include <utility>

namespace su
{
namespace thread_pool_detail
{
// C++11 没有 std::index_sequence。生成 0 到 N-1 的下标，用来逐个取出保存的函数参数。
template<std::size_t... I>
struct Indices {};

template<std::size_t N, std::size_t... I>
struct MakeIndices : MakeIndices<N - 1, N - 1, I...> {};

template<std::size_t... I>
struct MakeIndices<0, I...> { using type = Indices<I...>; };

// 将成员函数指针转成可直接调用的对象，普通函数和 Lambda 保持原样。
template<typename F>
inline F& Callable(F& func) { return func; }

template<typename M, typename C>
inline auto Callable(M C::*func) -> decltype(std::mem_fn(func)) { return std::mem_fn(func); }

/// 把 Submit 提交的函数包装成 TaskBase。函数和参数按值保存，调用方用 future 接收结果。
template<typename F, typename... Args>
class FutureTask : public TaskBase
{
public:
    using Result = typename std::result_of<F&(Args&&...)>::type;

private:
    F m_func_;
    std::tuple<Args...> m_args_;
    std::promise<Result> m_promise_;

    template<std::size_t... I>
    Result Invoke(Indices<I...>)
    {
        // 每个任务只执行一次，允许把 unique_ptr 等参数的所有权移交给函数。
        return Callable(m_func_)(std::move(std::get<I>(m_args_))...);
    }

    // 普通函数保存返回值，void 函数只需通知调用方执行结束。
    template<typename R>
    void Execute(std::promise<R>& result)
    {
        result.set_value(Invoke(typename MakeIndices<sizeof...(Args)>::type{}));
    }

    void Execute(std::promise<void>& result)
    {
        Invoke(typename MakeIndices<sizeof...(Args)>::type{});
        result.set_value();
    }

public:
    template<typename Fn, typename... A>
    explicit FutureTask(Fn&& func, A&&... args)
        : m_func_(std::forward<Fn>(func)), m_args_(std::forward<A>(args)...) {}

    std::future<Result> GetFuture() { return m_promise_.get_future(); }

    void RunOnce(unsigned int) override
    {
        try
        {
            Execute(m_promise_);
        }
        catch (...)
        {
            // get() 重新抛出原始异常。工作线程也要知道本次执行失败，才能正确计数。
            m_promise_.set_exception(std::current_exception());
            throw;
        }
    }
};

template<typename F, typename... Args>
using StoredTask = FutureTask<typename std::decay<F>::type, typename std::decay<Args>::type...>;
}
}

#endif
