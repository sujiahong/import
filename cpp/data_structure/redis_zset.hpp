#ifndef SU_REDIS_ZSET_HPP
#define SU_REDIS_ZSET_HPP

#include "skip_list.hpp"
#include <unordered_map>
#include <string>
#include <vector>
#include <cmath>

// 字典负责按成员名查分数。哈希表的键是完整成员名，值是当前分数。
// 平均只需一次哈希表查找就能知道成员是否存在，或取得改分前的旧分数。
struct Dict
{
    std::unordered_map<std::string, double> data;

    // 只新增成员，遇到同名成员返回 false，保留原分数。
    bool insert(const std::string& member, double score) {
        return data.emplace(member, score).second;
    }
    // 只更新已有成员，避免在更新时意外创建新成员。
    bool update(const std::string& member, double score) {
        auto it = data.find(member);
        if (it == data.end()) return false;
        it->second = score;
        return true;
    }
    // 只有实际删除了一个成员才返回 true。
    bool erase(const std::string& member) {
        return data.erase(member) > 0;
    }
    // 找到时通过引用写回分数，未找到时保持调用方的 score 不变。
    bool find(const std::string& member, double& score) const {
        auto it = data.find(member);
        if (it == data.end()) return false;
        score = it->second;
        return true;
    }
};

// 区间查询返回的数据副本。即使之后删除了成员，之前取得的结果仍可使用。
struct ZsetEntry
{
    std::string member;
    double score;
};

// 一个成员名在 Zset 中只出现一次，不同成员可以同分。同分时按完整成员名的字典序排序。
// 例如依次添加 A(70)、C(80)、B(80)、D(90)、E(100)，两种结构保存的内容如下。
//
//   字典 m_dict_       成员名 -> 分数，表内顺序不固定
//                      A -> 70    C -> 80    B -> 80    D -> 90    E -> 100
//   跳表 m_skiplist_   A(70) -> B(80) -> C(80) -> D(90) -> E(100)
//   跳表 Rank            1        2        3        4        5
//   Zset zrank           0        1        2        3        4
//
// C 虽然先插入，B 仍排在 C 前面。跳表直接保存完整成员名，哈希碰撞不会混淆成员。
// 每次增删或改分完成后，字典中的每个成员都应在跳表中有且只有一个对应节点。
class Zset
{
    Dict m_dict_;                           // 根据成员名查询分数
    BasicSkiplist<std::string> m_skiplist_; // 根据分数和成员名定位节点、计算排名、查询区间

public:
    // 新增返回 true，更新或分数不变返回 false。NaN 返回 false 且不修改任何数据。
    // 返回值表示成员数量是否增加。已有成员改分成功也返回 false。
    bool zadd(const std::string& member, double score)
    {
        if (std::isnan(score))
            return false;

        double old_score;
        if (m_dict_.find(member, old_score))
        {
            // 分数未变时，成员在跳表中的位置也不变，无需分配新节点。
            if (old_score == score)
                return false;

            // 以 zadd("C", 95) 为例，C 需要从 B 后面移到 D 后面。
            // 先插入 C(95)，分配失败时旧节点和字典仍然有效。
            // 再按成员名和旧分数精确摘下 C(80)，保留同分的 B(80)，最后更新字典。
            // Erase 把节点交给调用方，这里用 delete 释放它。
            m_skiplist_.Insert(member, score);
            delete m_skiplist_.Erase(member, old_score);
            m_dict_.update(member, score);
            return false;
        }

        // 新成员需要同时写入两处。如果跳表插入抛出异常，撤销刚写入的字典记录，
        // 避免出现 zscore 能查到成员，而 zrank 查不到该成员的情况。
        m_dict_.insert(member, score);
        try
        {
            m_skiplist_.Insert(member, score);
        }
        catch (...)
        {
            m_dict_.erase(member);
            throw;
        }
        return true;
    }

    // 先从字典得到分数，再用 (分数, 成员名) 精确删除跳表节点，最后移除字典记录。
    // 例如在上图中删除 C 后，B 仍排第 1（从 0 开始），D 从第 3 前移到第 2。
    // 成员不存在时返回 false，重复删除不会改变集合大小。
    bool zrem(const std::string& member)
    {
        double score;
        if (!m_dict_.find(member, score))
            return false;
        delete m_skiplist_.Erase(member, score);
        m_dict_.erase(member);
        return true;
    }

    // 直接查字典，平均 O(1)。分数可以为 0 或负数，调用方应根据返回值判断是否找到。
    bool zscore(const std::string& member, double& score) const
    {
        return m_dict_.find(member, score);
    }

    // 跳表排名从 1 开始，Zset 排名从 0 开始，成员不存在时返回 -1。
    // 例如 zrank("C") 先查到 80 分，再用 Rank("C", 80) 得到 3，最终返回 2。
    // 若只调用 Rank(80)，会得到第一个同分成员 B 的排名。
    long zrank(const std::string& member) const
    {
        double score;
        if (!m_dict_.find(member, score))
            return -1;
        return m_skiplist_.Rank(member, score) - 1;
    }

    // 按排名顺序返回闭区间 [min_score, max_score] 内的所有成员。
    // 例如 zrangebyscore(80, 90) 返回 B(80)、C(80)、D(90)。
    // 下界大于上界、任一边界为 NaN 或区间内没有成员时，返回空数组。
    std::vector<ZsetEntry> zrangebyscore(double min_score, double max_score) const
    {
        std::vector<ZsetEntry> result;
        const auto nodes = m_skiplist_.RangeByScore(min_score, max_score);
        // 先按命中数量预留空间，再复制成员名和分数，内部节点指针只在本函数内使用。
        result.reserve(nodes.size());
        for (const auto* node : nodes)
            result.push_back({node->value, node->score});
        return result;
    }

    // 直接读取跳表维护的节点数，耗时 O(1)。同分的不同成员分别计数。
    unsigned long zcard() const { return m_skiplist_.length(); }

    // 从最高层到底层打印跳表，用于核对排序和每条连接的跨度。
    void dump() const { m_skiplist_.dump(); }
};

#endif
