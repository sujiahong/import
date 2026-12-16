#include "multi_thread/std_thread_pool.hpp"
#include <iostream>
#include <memory>

class PrintTask : public su::TaskBase
{
public:
    void RunOnce(unsigned int thread_id) override
    {
        std::cout << "执行 PrintTask 的线程编号为 " << thread_id << std::endl;
    }
};

int main()
{
    // 创建 4 个工作线程，最多允许 100 个任务排队。
    su::StdThreadPool pool(4, 100);
    std::unique_ptr<PrintTask> task(new PrintTask);
    if (!pool.PushTask(task.get()))
        return 1;
    task.release(); // 提交成功后，由线程池按 ClearStat 的约定释放任务。

    // Lambda 可以通过捕获线程池获取自己的工作线程编号。
    auto worker = pool.Submit([&pool] { return pool.GetCurrentThreadId(); });
    auto sum = pool.Submit([](int a, int b) { return a + b; }, 10, 20);
    pool.WaitIdle();
    std::cout << "执行 Lambda 的线程编号为 " << worker.get() << std::endl;
    std::cout << "求和结果为 " << sum.get() << std::endl;
    std::cout << "成功执行 " << pool.GetCompletedTaskNum() << " 个任务" << std::endl;
    return 0;
}
