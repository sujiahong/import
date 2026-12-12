#ifndef _RANDOM_DISORDER_HPP_
#define _RANDOM_DISORDER_HPP_

#include <vector>
#include <unordered_map>
#include <iostream>
#include <cstdint>
#include <cstdlib>
#include <random>
#include "../toolbox/time_function.hpp"

#ifndef RAND_MAX
#define RAND_MAX 32767
#endif

namespace su
{

/////产生[min--max]范围随机数
inline int RangeRandom(int a_min, int a_max)
{
    if (a_max < a_min)
        return 0;
    static thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_int_distribution<> distrib(a_min, a_max);
    int rand_num = distrib(gen);
    return rand_num;
}
/////产生[min--max]范围随机数，这个不对，概率不均匀
int RangeRandomV2(int a_min, int a_max)
{
    if (a_max < a_min)
        return 0;
    return rand() % (a_max-a_min+1) + a_min;
}

inline int UniformRangeRandom(int a_min, int a_max)
{
    if (a_max < a_min)
        return 0;

    const std::int64_t range = static_cast<std::int64_t>(a_max) - a_min + 1;
    const std::int64_t base = static_cast<std::int64_t>(RAND_MAX) + 1;
    for (;;)
    {
        std::int64_t sample = std::rand();
        std::int64_t sample_count = base;
        // 一次 rand() 覆盖不了目标区间时，按 base 进制拼接随机数。
        while (sample_count < range)
        {
            sample = sample * base + std::rand();
            sample_count *= base;
        }

        // 每个结果分配相同数量的样本，抽到无法均分的余数部分就重抽。
        const std::int64_t bucket_size = sample_count / range;
        if (sample < bucket_size * range)
            return static_cast<int>(a_min + sample / bucket_size);
    }
}

// 从 [1, n] 中等概率抽取 m 个不同的数，每种排列等可能。
inline void FloydSample(int n, int m, std::vector<int>& a_vec)
{
    a_vec.clear();
    if (m <= 0 || m > n)
        return;

    a_vec.reserve(m);
    std::unordered_map<int, int> positions;
    positions.reserve(m);
    for (int i = 0; i < m; ++i)
    {
        const int upper = n - m + i + 1;
        const int value = RangeRandom(1, upper);
        const auto found = positions.find(value);
        if (found != positions.end())
        {
            // upper 本轮才进入抽取范围，可以替换重复数字原来的位置。
            const int previous = found->second;
            a_vec[previous] = upper;
            positions[upper] = previous;
        }
        positions[value] = i;
        a_vec.push_back(value);
    }
}

template<typename T>
void DisorderArray(std::vector<T>& a_vec)
{
    T tmp;
    unsigned int rand_num = 0;
    for(unsigned int i = 0; i < a_vec.size(); ++i)
    {
        rand_num = RangeRandom(i, a_vec.size()-1);
        //std::cout << "rand_num="<<rand_num <<" i="<<i<<std::endl;
        tmp = a_vec[i];
        a_vec[i] = a_vec[rand_num];
        a_vec[rand_num] = tmp;
    }
}
///////数组乱序   这个更好
template<typename T>
void DisorderArrayV1(std::vector<T>& a_vec)
{
    if (a_vec.size() == 0) return;
    T tmp;
    unsigned int rand_num = 0;
    for(unsigned int i = a_vec.size()-1; i > 0; i--)
    {
        rand_num = RangeRandom(0, i);
        //std::cout << "rand_num="<<rand_num <<" i="<<i<<std::endl;
        tmp = a_vec[i];
        a_vec[i] = a_vec[rand_num];
        a_vec[rand_num] = tmp;
    }
}

//////数组乱序////有问题,会出现有的排列出现的概率高一点
template<typename T>
void DisorderArrayV2(std::vector<T>& a_vec)
{
    T tmp;
    unsigned int rand_num = 0;
    srand(SecondTime());
    for(unsigned int i = 0; i < a_vec.size(); ++i)
    {
        rand_num = RangeRandom(0, a_vec.size()-1);
        tmp = a_vec[i];
        a_vec[i] = a_vec[rand_num];
        a_vec[rand_num] = tmp;
    }
}

}


#endif
