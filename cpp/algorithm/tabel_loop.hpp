#ifndef _TABEL_LOOP_HPP_
#define _TABEL_LOOP_HPP_

#include <functional>
#include <set>
#include <vector>

namespace su
{
namespace detail
{
// 从起点最多遍历一圈。过滤函数返回 true 时跳过该元素。
template <typename Container, typename Condition>
typename Container::const_iterator ReadLoop(
    const Container& container, typename Container::const_iterator start,
    std::vector<typename Container::value_type>& output, unsigned int limit,
    const Condition& skip)
{
    auto current = start;
    auto first = container.end();
    do
    {
        if (!skip || !skip(*current))
        {
            if (output.empty())
                first = current;
            output.push_back(*current);
        }

        ++current;
        if (current == container.end())
            current = container.begin();
    } while (current != start && output.size() < limit);

    // 取满时从下一项继续；一圈仍未取满时从首个有效项继续。
    return output.size() == limit ? current : first;
}
}

// 每次覆盖输出列表。起始值不存在时从头读取，返回下一次读取的起始值。
template <typename T>
void GetLoopSetData(std::set<T>& a_container, T& a_start, std::vector<T>& a_out_vec,
                    unsigned int a_limit_num, std::function<bool(const T&)> a_condition_func)
{
    a_out_vec.clear();
    if (a_container.empty() || a_limit_num == 0)
        return;

    auto start = a_container.find(a_start);
    if (start == a_container.end())
        start = a_container.begin();

    const auto next = detail::ReadLoop(a_container, start, a_out_vec, a_limit_num, a_condition_func);
    if (next != a_container.end())
        a_start = *next;
}

template <typename T>
void GetLoopSetData(std::set<T>& a_container, T& a_start, std::vector<T>& a_out_vec,
                    unsigned int a_limit_num, bool (*a_condition_func)(const T&))
{
    GetLoopSetData<T>(a_container, a_start, a_out_vec, a_limit_num,
                      std::function<bool(const T&)>(a_condition_func));
}

// 每次覆盖输出列表。起始下标越界时从 0 开始，返回下一次读取的下标。
template <typename T>
void GetLoopVectorData(std::vector<T>& a_container, unsigned int& a_start_subscript,
                       std::vector<T>& a_out_vec, unsigned int a_limit_num,
                       bool (*a_condition_func)(const T&))
{
    if (a_container.empty() || a_limit_num == 0)
    {
        a_out_vec.clear();
        return;
    }

    // 输入和输出共用一个数组时，读完后再替换原数据。
    std::vector<T> temporary;
    auto& output = (&a_container == &a_out_vec) ? temporary : a_out_vec;
    output.clear();

    const auto index = a_start_subscript < a_container.size() ? a_start_subscript : 0;
    const auto start = a_container.cbegin() + index;
    const auto next = detail::ReadLoop(a_container, start, output, a_limit_num, a_condition_func);
    if (next != a_container.cend())
        a_start_subscript = static_cast<unsigned int>(next - a_container.cbegin());
    if (&a_container == &a_out_vec)
        a_out_vec.swap(temporary);
}

}

#endif
