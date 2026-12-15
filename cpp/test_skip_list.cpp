#ifdef NDEBUG
#undef NDEBUG
#endif
#include "data_structure/skip_list.hpp"
#include "data_structure/redis_zset.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(!std::is_copy_constructible<Skiplist>::value, "skiplist owns its nodes");
static_assert(!std::is_copy_assignable<Skiplist>::value, "skiplist owns its nodes");
static_assert(!std::is_copy_constructible<Zset>::value, "Zset owns its skiplist");

static void test_exact_match()
{
    Skiplist list;
    assert(list.length() == 0 && !list.Find(90) && !list.Erase(90));
    auto* b = list.Insert(1002, 90);
    auto* c = list.Insert(1003, 90);
    auto* a = list.Insert(1001, 90);
    auto* first = list.Insert(42, -1);
    assert(list.length() == 4 && list.Find(90) == a && list.Rank(90) == 2);
    assert(list.Find(1002, 90) == b && list.Rank(1002, 90) == 3);
    assert(!list.Find(1002, -1) && list.Rank(1002, -1) == 0);
    assert(!list.Erase(999, 90) && !list.Erase(1003, 91));
    assert(list.RangeByScore(90, 90) == std::vector<SkiplistNode*>({a, b, c}));
    assert(list.RangeByScore(91, 90).empty());
    assert(first->prev == nullptr && a->prev == first && b->prev == a && c->prev == b);

    auto* removed = list.Erase(1002, 90);
    assert(removed == b && !removed->prev);
    for (const auto& level : removed->level_arr)
        assert(!level.next && level.span == 0);
    delete removed;
    assert(c->prev == a && list.Rank(1003, 90) == 3);
    removed = list.Erase(90);
    assert(removed == a && list.Find(90) == c);
    delete removed;

    // 同一成员值也可以出现在不同分数下，改分时会短暂出现这种情况。
    list.Insert(1003, -10);
    delete list.Erase(1003, 90);
    assert(list.Find(1003, -10) && list.length() == 2);
    delete list.Erase(-10);
    delete list.Erase(-1);
    assert(list.length() == 0 && !list.Find(-1));
}

static void test_score_boundaries()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    Skiplist list;
    list.Insert(1, -inf);
    list.Insert(0, -0.0);
    list.Insert(2, inf);
    assert(!list.Insert(3, nan) && list.length() == 3);
    assert(!list.Find(nan) && !list.Erase(nan) && list.Rank(nan) == 0);
    assert(list.Rank(0, 0.0) == 2 && list.Rank(inf) == 3);
    assert(list.RangeByScore(nan, 1).empty() && list.RangeByScore(-1, nan).empty());
    assert(list.RangeByScore(-inf, inf).size() == 3);

    Zset z;
    assert(!z.zadd("new", nan) && z.zcard() == 0);
    assert(z.zadd("A", 42));
    assert(!z.zadd("A", nan));
    double score = 0;
    assert(z.zscore("A", score) && score == 42 && z.zrank("A") == 0);
}

static void test_zset_ties()
{
    Zset z;
    assert(z.zadd("A", 100) && z.zadd("B", 100));
    assert(z.zrank("A") == 0 && z.zrank("B") == 1);
    assert(z.zrem("A") && !z.zrem("A"));
    const auto entries = z.zrangebyscore(100, 100);
    assert(entries.size() == 1 && entries[0].member == "B" && z.zcard() == 1);
    assert(z.zrank("B") == 0 && z.zrank("A") == -1);

    assert(z.zadd("C", 100) && z.zadd("A", 100));
    assert(!z.zadd("B", 100) && !z.zadd("B", 101));
    assert(z.zrank("A") == 0 && z.zrank("C") == 1 && z.zrank("B") == 2);
    assert(!z.zadd("B", 100) && z.zrank("B") == 1);
    assert(z.zcard() == 3 && z.zrangebyscore(101, 101).empty());
}

// 用标准库按 (分数, 成员名) 排序，核对连续插入、改分和删除后的状态。
static void test_zset_against_reference()
{
    Zset z;
    std::map<std::string, int> scores;
    std::mt19937 rng(2026);
    for (int i = 0; i < 10000; ++i)
    {
        const auto member = std::to_string(rng() % 200);
        const int score = static_cast<int>(rng() % 21) - 10;
        if (rng() % 3 == 0)
        {
            const bool existed = scores.erase(member) != 0;
            assert(z.zrem(member) == existed);
            assert(z.zrank(member) == -1);
        }
        else
        {
            const bool added = scores.count(member) == 0;
            scores[member] = score;
            assert(z.zadd(member, score) == added);
        }
        assert(z.zcard() == scores.size());
        if (i % 100 != 99)
            continue;

        std::vector<std::pair<int, std::string>> ordered;
        for (const auto& entry : scores)
            ordered.emplace_back(entry.second, entry.first);
        std::sort(ordered.begin(), ordered.end());
        const auto result = z.zrangebyscore(-10, 10);
        assert(result.size() == ordered.size());
        for (std::size_t j = 0; j < ordered.size(); ++j)
        {
            assert(result[j].member == ordered[j].second && result[j].score == ordered[j].first);
            assert(z.zrank(result[j].member) == static_cast<long>(j));
            double actual = 0;
            assert(z.zscore(result[j].member, actual) && actual == result[j].score);
        }
    }
}

int main()
{
    test_exact_match();
    test_score_boundaries();
    test_zset_ties();
    test_zset_against_reference();
}
