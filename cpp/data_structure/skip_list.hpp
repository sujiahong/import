#ifndef SU_SKIP_LIST_HPP
#define SU_SKIP_LIST_HPP

#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <sstream>
#include <vector>

// 每个节点预留 8 层指针和跨度，下标为 0～7。第 0 层串起所有数据节点。
constexpr int MAX_LEVEL = 8;

// 返回节点的层数。例如返回 2 表示该节点会出现在第 0、1 层。
// 所有节点都进入底层，平均约一半进入第 1 层，约四分之一进入第 2 层。
inline int GetRandomLevel()
{
    // 每个线程各自初始化一次随机数引擎。共享一张跳表时，读写同步仍由调用方负责。
    static thread_local std::mt19937 gen(std::random_device{}());
    int level = 1;
    // 每次有一半的概率晋升一层，到达上限后不再抽取随机数。
    while (level < MAX_LEVEL && (gen() & 1u) == 0)
        ++level;
    return level;
}

template<typename Value>
struct BasicSkiplistNode
{
    Value value;                       // 成员值，例如用户编号或 Zset 中的成员名
    double score;                      // 主排序字段，分数越小越靠前
    BasicSkiplistNode* prev = nullptr;  // 只记录第 0 层的前驱，首个数据节点的前驱为空

    // 同一个节点可以出现在多层。每层有独立的前进指针，成员值和分数只存一份。
    struct SkiplistLevel
    {
        BasicSkiplistNode* next = nullptr; // 本层的下一个节点
        // span 表示沿这条连接前进时，底层排名增加多少。计入终点，不计入起点。
        // 若本层已到末尾，span 记录底层还剩多少个节点。未参与的层保持为 0。
        unsigned long span = 0;
    } level_arr[MAX_LEVEL];

    BasicSkiplistNode(const Value& v = Value(), double s = 0) : value(v), score(s) {}
};

// 按 (score, value) 升序排列。同分时，按分数查询的接口定位到该分数的第一项。
// 例如依次插入 A(70)、B(80)、C(80)、D(90)、E(100)，下面是一种可能的随机分层。
// 括号里是分数，箭头上的数字是 span，head 是不参与排名的哨兵节点。
//
//   第 2 层    head --4--> D
//   第 1 层    head --1--> A --2--> C --1--> D --1--> E
//   第 0 层    head --1--> A --1--> B --1--> C --1--> D --1--> E
//   底层排名                1        2        3        4        5
//
// 在第 1 层从 A 到 C，只移动一次指针就走过底层的 B、C 两项，所以跨度为 2。
// 第 2 层的 D 没有本层后继，底层还有 E，所以 D 在第 2 层的 span 为 1。
// 层数有固定上限，数据量很大时顶层也可能需要扫描许多节点。
template<typename Value>
class BasicSkiplist
{
public:
    using Node = BasicSkiplistNode<Value>;

    // 哨兵提供每层的起点。即使有负分成员，搜索也只比较哨兵后面的数据节点。
    BasicSkiplist() : head_(new Node()) {}
    // 各层的裸指针都指向本表拥有的节点，禁止拷贝，避免两个对象重复释放同一条链。
    BasicSkiplist(const BasicSkiplist&) = delete;
    BasicSkiplist& operator=(const BasicSkiplist&) = delete;

    ~BasicSkiplist()
    {
        // 第 0 层恰好包含每个数据节点一次。删除前先保存后继，最后由 head_ 释放哨兵。
        Node* cur = head_->level_arr[0].next;
        while (cur)
        {
            Node* next = cur->level_arr[0].next;
            delete cur;
            cur = next;
        }
    }

    unsigned long length() const { return length_; }

    // 每次插入都创建节点，即使 value 和 score 完全相同。Zset 在上层按成员名去重。
    // NaN 无法参与有序比较，返回 nullptr。成功时返回的节点由跳表管理。
    // 节点还在表中时不要直接修改 value、score 或连接。改分需要重新定位节点。
    Node* Insert(const Value& value, double score)
    {
        if (std::isnan(score))
            return nullptr;

        // 先记录每层的插入位置，再随机决定哪些层需要接入新节点。
        Path path;
        lower_bound(score, &value, &path);
        const int height = GetRandomLevel();
        // 在修改链表之前完成分配和复制，构造失败时原有层级和跨度保持不变。
        Node* node = new Node(value, score);
        // 若新节点高于当前最高层，新增的每层暂时只有哨兵。
        // 哨兵的排名为 0，从它到原表末尾的距离等于插入前的节点数。
        for (int i = levels_; i < height; ++i)
        {
            path.prev[i] = head_.get();
            path.rank[i] = 0;
            head_->level_arr[i].span = length_;
        }
        if (height > levels_)
            levels_ = height;

        for (int i = 0; i < height; ++i)
        {
            // before 属于本层前驱，after 属于新节点。offset 是本层前驱到
            // 底层插入点前驱的距离，用两者的底层排名相减即可得到。
            // 以上图插入 C 的过程为例，假设 C 之前尚未入表，插入高度为 2。
            // 第 1 层原来是 A --2--> D，底层前驱 B 排第 2，A 排第 1，offset 为 1。
            // 插入后变为 A --2--> C --1--> D，两段跨度之和比原来多 1。
            auto& before = path.prev[i]->level_arr[i];
            auto& after = node->level_arr[i];
            const unsigned long offset = path.rank[0] - path.rank[i];
            after.next = before.next;
            after.span = before.span - offset;
            before.next = node;
            before.span = offset + 1;
        }
        // 更高层只增加跨度。例如 C 不进入第 2 层，head 到 D 的跨度从 3 增至 4。
        for (int i = height; i < levels_; ++i)
            ++path.prev[i]->level_arr[i].span;

        // 修复底层反向连接。插入 C 后，C 的前驱是 B，D 的前驱从 B 改成 C。
        node->prev = path.prev[0] == head_.get() ? nullptr : path.prev[0];
        if (node->level_arr[0].next)
            node->level_arr[0].next->prev = node;
        ++length_;
        return node;
    }

    // 上图中 Find(80) 返回 B，Find("C", 80) 返回 C。未找到返回 nullptr。
    // 查找结果是借用的指针，调用方不能释放仍在表内的节点。
    Node* Find(double score) { return find(score, nullptr); }
    Node* Find(const Value& value, double score) { return find(score, &value); }

    // Erase 将节点摘下并转交给调用方。调用方负责 delete，未找到时返回 nullptr。
    // Erase(80) 只删除同分组的第一项 B。若要保留 B 并删除 C，可写 delete list.Erase("C", 80)。
    Node* Erase(double score) { return erase(score, nullptr); }
    Node* Erase(const Value& value, double score) { return erase(score, &value); }

    // 排名从 1 开始，未找到返回 0。精确查询时同时比较成员值和分数。
    // 上图中 Rank(80) 为 2，Rank("C", 80) 为 3。
    long Rank(double score) const { return rank(score, nullptr); }
    long Rank(const Value& value, double score) const { return rank(score, &value); }

    // 闭区间查询。先从高层定位下界，再沿底层收集所有符合条件的节点，避免跳过同分项。
    // 上图中 RangeByScore(80, 90) 依次返回 B、C、D。结果只保存指针，节点仍由跳表管理。
    std::vector<Node*> RangeByScore(double min_score, double max_score) const
    {
        std::vector<Node*> result;
        if (!(min_score <= max_score)) // 也排除任一边界为 NaN 的情况
            return result;
        Node* cur = lower_bound(min_score, nullptr);
        while (cur && cur->score <= max_score)
        {
            result.push_back(cur);
            cur = cur->level_arr[0].next;
        }
        return result;
    }

    // 从最高层打印到底层。每项的 span 描述从该项出发的距离，输出中省略哨兵。
    void dump() const
    {
        for (int i = levels_ - 1; i >= 0; --i)
        {
            std::printf("level %d: ", i);
            for (auto* cur = head_->level_arr[i].next; cur; cur = cur->level_arr[i].next)
            {
                std::ostringstream value;
                value << cur->value;
                std::printf("[val=%s score=%.2f span=%lu] -> ",
                            value.str().c_str(), cur->score, cur->level_arr[i].span);
            }
            std::printf("NULL\n");
        }
    }

private:
    // 一次搜索同时记录每层停下的位置。插删按 prev 修改连接，排名和跨度按 rank 计算。
    // prev[i] 是第 i 层严格小于目标的最后一个节点，没有时为哨兵。
    // rank[i] 是该节点在底层的排名。查询上图中的 C 时记录如下。
    //     层 i       prev[i]       rank[i]
    //       2         head             0
    //       1         A                1
    //       0         B                2
    struct Path
    {
        Node* prev[MAX_LEVEL];
        unsigned long rank[MAX_LEVEL];
    };

    // 自顶向下寻找第一个不小于目标的节点。省略 value 时只按分数定位。
    // 例如查找 C(80)，第 2 层遇到 D(90) 就下移，第 1 层走到 A，遇到 C 时再次下移。
    // 第 0 层走到同分但排在 C 之前的 B，最后返回 B 的后继 C。
    // 下移时保留当前位置和累计距离，无需从 head 重新走一遍。
    Node* lower_bound(double score, const Value* value, Path* path = nullptr) const
    {
        Node* cur = head_.get();
        unsigned long distance = 0;
        for (int i = levels_ - 1; i >= 0; --i)
        {
            while (Node* next = cur->level_arr[i].next)
            {
                // 下一项分数更高时停下。同分时，若只按分数查询，立即停下；
                // 若指定了成员值，只越过成员值比目标小的节点。
                if (next->score > score ||
                    (next->score == score && (!value || !(next->value < *value))))
                    break;
                // 跨度保存在出发节点上，所以先累计距离，再移动指针。
                distance += cur->level_arr[i].span;
                cur = next;
            }
            if (path)
            {
                path->prev[i] = cur;
                path->rank[i] = distance;
            }
        }
        return cur->level_arr[0].next;
    }

    // lower_bound 也可能返回比目标更大的节点。例如查 85 分会定位到 D(90)，
    // 因此精确查找还需核对分数和可选的成员值。
    Node* find(double score, const Value* value, Path* path = nullptr) const
    {
        if (std::isnan(score))
            return nullptr;
        Node* node = lower_bound(score, value, path);
        if (!node || node->score != score || (value && node->value != *value))
            return nullptr;
        return node;
    }

    long rank(double score, const Value* value) const
    {
        Path path;
        if (!find(score, value, &path))
            return 0;
        // 底层前驱的排名等于排在目标之前的节点数，目标本身再加 1。
        return static_cast<long>(path.rank[0] + 1);
    }

    Node* erase(double score, const Value* value)
    {
        Path path;
        Node* target = find(score, value, &path);
        if (!target)
            return nullptr;

        for (int i = 0; i < levels_; ++i)
        {
            // 所有跨过目标的跨度都减 1。直接指向目标的层还要合并目标后面的跨度。
            // 例如删除 C，第 1 层 A 到 D 的新跨度为 2 + 1 - 1 = 2。
            // 第 2 层原本就从 head 直达 D，只需把跨度从 4 减到 3。
            auto& before = path.prev[i]->level_arr[i];
            --before.span;
            if (before.next == target)
            {
                before.span += target->level_arr[i].span;
                before.next = target->level_arr[i].next;
            }
        }
        if (target->level_arr[0].next)
            target->level_arr[0].next->prev = target->prev;
        // 删除后可能有多层同时变空。跳过这些空层，始终保留第 0 层。
        while (levels_ > 1 && !head_->level_arr[levels_ - 1].next)
            --levels_;
        --length_;

        // 移交所有权之前断开每一层的连接，避免调用方经由已摘下的节点访问表内其他节点。
        target->prev = nullptr;
        for (auto& level : target->level_arr)
        {
            level.next = nullptr;
            level.span = 0;
        }
        return target;
    }

    std::unique_ptr<Node> head_; // 哨兵节点，所有层共用同一个起点
    unsigned long length_ = 0;   // 底层数据节点数，不包含哨兵
    int levels_ = 1;             // 当前启用的层数，最高层下标为 levels_ - 1
};

// 保留原有整数跳表接口，Zset 使用相同的算法存储字符串成员。
using SkiplistNode = BasicSkiplistNode<unsigned int>;
using Skiplist = BasicSkiplist<unsigned int>;

#endif
