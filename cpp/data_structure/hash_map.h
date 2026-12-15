#ifndef SU_HASH_MAP_H
#define SU_HASH_MAP_H

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include "list_head.h"
#include "../base/original_base.h"

namespace su
{
namespace detail
{
inline unsigned int bucket_count_for(unsigned int num);

// 优先使用旧键类型的 hash_value()，普通整数、字符串等使用标准库哈希。
template<typename Key>
struct DefaultHash
{
    template<typename K>
    static auto compute(const K& key, int) -> decltype(key.hash_value())
    {
        return key.hash_value();
    }

    static std::size_t compute(const Key& key, long)
    {
        return std::hash<Key>()(key);
    }

    std::size_t operator()(const Key& key) const { return compute(key, 0); }
};
}

// 按插入顺序遍历。NumBuckets 是初始桶数的下限，第四个模板参数可指定哈希函数。
template<typename KeyT, typename ValueT, unsigned int NumBuckets,
         typename Hash = detail::DefaultHash<KeyT>>
class HashMap : public Noncopyable
{
    static_assert(NumBuckets > 0, "NumBuckets must be greater than 0");

public:
    struct Pair
    {
        const KeyT key;  // 修改键会使节点所在的桶与哈希值不匹配。
        ValueT value;

        Pair(const KeyT& k, const ValueT& v) : key(k), value(v) {}
        explicit Pair(const KeyT& k) : key(k), value() {}
    };

private:
    // 每个节点同时挂在两条双向链表上。用不同的基类区分两条链，
    // 通过 static_cast 取回节点，避免对任意键值类型使用 offsetof。
    struct OrderLink : _double_list_link {};
    struct BucketLink : _double_list_link {};
    struct HashEntity : OrderLink, BucketLink
    {
        const std::size_t hash;
        Pair pair;

        template<typename... Args>
        HashEntity(std::size_t h, const KeyT& key, const Args&... args)
            : OrderLink(), BucketLink(), hash(h), pair(key, args...) {}
    };

    static HashEntity* from_order(_double_list_link* link)
    {
        return static_cast<HashEntity*>(static_cast<OrderLink*>(link));
    }

    static HashEntity* from_bucket(_double_list_link* link)
    {
        return static_cast<HashEntity*>(static_cast<BucketLink*>(link));
    }

public:
    // 双向迭代器沿 OrderLink 按插入顺序移动，每次前进或后退只需 O(1)。
    // 例如依次插入 A、B、C，即使 A 和 C 落在同一个桶里，遍历顺序仍是
    //     begin() -> A <-> B <-> C -> end()
    // find(A) 通过桶链找到 A 后，++it 沿顺序链走到 B。
    //
    // 迭代器只记录位置，不负责释放节点。插入和扩容都不移动已有节点。
    // erase 只让指向被删节点的迭代器失效，clear 让所有元素迭代器失效。
    // 容器销毁后，包括 end() 在内的所有迭代器都不能再使用。
    template<bool IsConst>
    class BasicIterator
    {
        // HashMap 需要调用私有构造函数创建迭代器，并在 erase 时检查归属。
        friend class HashMap;
        // 普通版和只读版是两个不同的类型。互为友元后才能在转换和比较时读取对方的指针。
        template<bool> friend class BasicIterator;

        // 所属容器。即使到达 end()，仍需通过它找到最后一个节点。
        const HashMap* itor_master_ = nullptr;
        // 当前节点。end() 的节点为空，默认构造的迭代器则两个指针都为空。
        HashEntity* entity_ = nullptr;

        // begin() 传入首节点，end() 和查找失败的 find() 都传入 nullptr。
        BasicIterator(const HashMap* owner, HashEntity* entity)
            : itor_master_(owner), entity_(entity) {}

    public:
        // std::iterator_traits 通过下面五个类型了解迭代器的能力。
        // 例如 std::distance 通过逐步移动计算两个位置的距离，结果类型为 difference_type。
        typedef std::bidirectional_iterator_tag iterator_category;
        typedef std::ptrdiff_t difference_type;
        typedef Pair value_type;
        // std::conditional 在编译时根据 IsConst 选择解引用结果的类型。
        // false 对应 iterator，返回 Pair* 或 Pair&，允许修改 value。
        // true 对应 const_iterator，返回 const Pair* 或 const Pair&，只能读取。
        // Pair 中的 key 自身带有 const，两种迭代器都不能修改它。
        typedef typename std::conditional<IsConst, const Pair*, Pair*>::type pointer;
        typedef typename std::conditional<IsConst, const Pair&, Pair&>::type reference;

        BasicIterator() = default;

        // IsConst 表示目标类型是否只读，Other 表示来源类型是否只读。
        // enable_if 只在目标只读且来源可写时启用这个构造函数。
        // 因此可以写 const_iterator it = map.begin()，反向转换会编译失败。
        // 同类型复制使用编译器生成的拷贝构造函数，两个副本可以独立移动。
        template<bool Other, typename std::enable_if<IsConst && !Other, int>::type = 0>
        BasicIterator(const BasicIterator<Other>& other)
            : itor_master_(other.itor_master_), entity_(other.entity_) {}

        // (*it).value 和 it->value 访问同一个节点中的值，不复制 Pair。
        // 函数末尾的 const 表示读取时不移动迭代器。能否修改值由 IsConst 决定。
        // 调用前必须确保 it 指向有效节点，不能解引用 end() 或已失效的迭代器。
        reference operator*() const { return entity_->pair; }
        pointer operator->() const { return &entity_->pair; }

        // 允许 iterator 和 const_iterator 相互比较。只有容器和节点都相同才相等，
        // 因此两张不同的表即使都为空，它们的 end() 也不相等。
        template<bool Other>
        bool operator==(const BasicIterator<Other>& rhs) const
        {
            return itor_master_ == rhs.itor_master_ && entity_ == rhs.entity_;
        }

        template<bool Other>
        bool operator!=(const BasicIterator<Other>& rhs) const { return !(*this == rhs); }

        // 前置 ++it 先移动，再返回自身引用。若 it 原先指向 B，返回时已指向 C。
        // next_ptr 指向下一节点的链表部分，from_order 将它转回完整的 HashEntity 指针。
        // 最后一个节点的 next_ptr 为空，前进一步正好到达 end()。
        BasicIterator& operator++()
        {
            if (entity_)
                entity_ = from_order(entity_->OrderLink::next_ptr);
            return *this;
        }

        // 后置 it++ 用占位参数 int 区分前置版本。先保存旧位置，再复用 ++it。
        // 例如 it 指向 B 时执行 auto old = it++，old 指向 B，it 指向 C。
        // 遍历中调用 map.erase(it++) 就能先移到下一项，再删除旧位置的节点。
        BasicIterator operator++(int)
        {
            BasicIterator old(*this);
            ++(*this);
            return old;
        }

        // 前置 --it 沿当前节点的 prev_ptr 回到前一个节点。
        // 非空表的 end() 没有当前节点，需要从链表根取尾节点。
        // list_head.h 约定根的 prev_ptr 指向首节点，next_ptr 指向尾节点。
        // 反向遍历时应在 begin() 停下，避免越过首节点。
        BasicIterator& operator--()
        {
            if (entity_)
                entity_ = from_order(entity_->OrderLink::prev_ptr);
            else if (itor_master_)
                entity_ = from_order(itor_master_->itor_root_.next_ptr);
            return *this;
        }

        // 后置 it-- 返回移动前的副本。例如从 C 后退到 B，返回的副本仍指向 C。
        BasicIterator operator--(int)
        {
            BasicIterator old(*this);
            --(*this);
            return old;
        }
    };

    typedef HashMap _SelfType;
    typedef BasicIterator<false> _Iterator;
    typedef _Iterator iterator;
    typedef BasicIterator<true> const_iterator;

    HashMap() : hash_() { init_table(NumBuckets); }
    explicit HashMap(const Hash& hash) : hash_(hash) { init_table(NumBuckets); }
    virtual ~HashMap() { clear(); }

    unsigned int size() const { return total_entity_num_; }
    unsigned int length() const { return table_length_; }

    iterator begin() { return iterator(this, from_order(itor_root_.prev_ptr)); }
    iterator end() { return iterator(this, nullptr); }
    const_iterator begin() const { return const_iterator(this, from_order(itor_root_.prev_ptr)); }
    const_iterator end() const { return const_iterator(this, nullptr); }
    const_iterator cbegin() const { return begin(); }
    const_iterator cend() const { return end(); }

    iterator find(const KeyT& key)
    {
        return iterator(this, find_entity(key, hash_(key)));
    }

    const_iterator find(const KeyT& key) const
    {
        return const_iterator(this, find_entity(key, hash_(key)));
    }

    // 重复插入返回原节点，保留原值和原来的遍历位置。
    iterator insert(const KeyT& key, const ValueT& value)
    {
        return iterator(this, find_or_insert(key, value));
    }

    // 只有键不存在时才默认构造 value。
    ValueT& operator[](const KeyT& key)
    {
        return find_or_insert(key)->pair.value;
    }

    int erase(const KeyT& key) { return erase(find(key)); }

    int erase(iterator iter)
    {
        // 只接受当前表的非空迭代器。删除成功后，指向该节点的所有迭代器都失效。
        if (iter.itor_master_ != this || !iter.entity_)
            return -1;

        HashEntity* entity = iter.entity_;
        dlh_remove(&table_[entity->hash % table_length_], static_cast<BucketLink*>(entity));
        dlh_remove(&itor_root_, static_cast<OrderLink*>(entity));
        --total_entity_num_;
        delete entity;
        return 0;
    }

    // 逐个摘除节点，保留桶数组供下次插入使用。
    void clear()
    {
        while (itor_root_.prev_ptr)
            erase(begin());
    }

private:
    HashEntity* find_entity(const KeyT& key, std::size_t hash) const
    {
        for (auto* link = table_[hash % table_length_].prev_ptr; link; link = link->next_ptr)
        {
            HashEntity* entity = from_bucket(link);
            if (entity->hash == hash && entity->pair.key == key)
                return entity;
        }
        return nullptr;
    }

    template<typename... Args>
    HashEntity* find_or_insert(const KeyT& key, const Args&... args)
    {
        const std::size_t hash = hash_(key);
        if (HashEntity* existing = find_entity(key, hash))
            return existing;

        // 新节点和新桶都准备好后才挂入链表，分配失败时原表不变。
        std::unique_ptr<HashEntity> node(new HashEntity(hash, key, args...));
        if (total_entity_num_ == table_length_)
        {
            const unsigned int limit = std::numeric_limits<unsigned int>::max();
            if (table_length_ == limit)
                throw std::length_error("HashMap capacity exceeded");
            init_table(table_length_ > limit / 2 ? limit : table_length_ * 2);
        }

        dlh_right_push(&table_[hash % table_length_], static_cast<BucketLink*>(node.get()));
        dlh_right_push(&itor_root_, static_cast<OrderLink*>(node.get()));
        ++total_entity_num_;
        return node.release();
    }

    const Hash hash_;
    std::unique_ptr<_double_list_link[]> table_;
    _double_list_link itor_root_ = {};
    unsigned int total_entity_num_ = 0;
    unsigned int table_length_ = 0;

protected:
    // 选取不小于请求数量的素数作为桶数。扩容只重建桶链，迭代器和引用保持有效。
    int init_table(unsigned int num)
    {
        if (num <= table_length_)
            return 0;

        const unsigned int count = detail::bucket_count_for(num);
        std::unique_ptr<_double_list_link[]> buckets(new _double_list_link[count]());

        // 使用节点缓存的哈希值，重排期间无需调用用户的哈希函数。
        for (auto* link = itor_root_.prev_ptr; link; link = link->next_ptr)
        {
            HashEntity* entity = from_order(link);
            dlh_right_push(&buckets[entity->hash % count], static_cast<BucketLink*>(entity));
        }
        table_.swap(buckets);
        table_length_ = count;
        return 0;
    }
};

namespace detail
{
// 让不同键值类型的 HashMap 共用同一份桶数表。
inline unsigned int bucket_count_for(unsigned int num)
{
    static const unsigned int primes[] = {
        2u, 3u, 5u, 7u, 11u, 13u, 17u, 19u, 23u, 29u, 31u,
        37u, 41u, 43u, 47u, 53u, 59u, 61u, 67u, 71u, 73u, 79u,
        83u, 89u, 97u, 103u, 109u, 113u, 127u, 137u, 139u, 149u,
        157u, 167u, 179u, 193u, 199u, 211u, 227u, 241u, 257u,
        277u, 293u, 313u, 337u, 359u, 383u, 409u, 439u, 467u,
        503u, 541u, 577u, 619u, 661u, 709u, 761u, 823u, 887u,
        953u, 1031u, 1109u, 1193u, 1289u, 1381u, 1493u, 1613u,
        1741u, 1879u, 2029u, 2179u, 2357u, 2549u, 2753u, 2971u,
        3209u, 3469u, 3739u, 4027u, 4349u, 4703u, 5087u, 5503u,
        5953u, 6427u, 6949u, 7517u, 8123u, 8783u, 9497u, 10273u,
        11113u, 12011u, 12983u, 14033u, 15173u, 16411u, 17749u,
        19183u, 20753u, 22447u, 24281u, 26267u, 28411u, 30727u,
        33223u, 35933u, 38873u, 42043u, 45481u, 49201u, 53201u,
        57557u, 62233u, 67307u, 72817u, 78779u, 85229u, 92203u,
        99733u, 107897u, 116731u, 126271u, 136607u, 147793u,
        159871u, 172933u, 187091u, 202409u, 218971u, 236897u,
        256279u, 277261u, 299951u, 324503u, 351061u, 379787u,
        410857u, 444487u, 480881u, 520241u, 562841u, 608903u,
        658753u, 712697u, 771049u, 834181u, 902483u, 976369u,
        1056323u, 1142821u, 1236397u, 1337629u, 1447153u, 1565659u,
        1693859u, 1832561u, 1982627u, 2144977u, 2320627u, 2510653u,
        2716249u, 2938679u, 3179303u, 3439651u, 3721303u, 4026031u,
        4355707u, 4712381u, 5098259u, 5515729u, 5967347u, 6456007u,
        6984629u, 7556579u, 8175383u, 8844859u, 9569143u, 10352717u,
        11200489u, 12117689u, 13109983u, 14183539u, 15345007u,
        16601593u, 17961079u, 19431899u, 21023161u, 22744717u,
        24607243u, 26622317u, 28802401u, 31160981u, 33712729u,
        36473443u, 39460231u, 42691603u, 46187573u, 49969847u,
        54061849u, 58488943u, 63278561u, 68460391u, 74066549u,
        80131819u, 86693767u, 93793069u, 101473717u, 109783337u,
        118773397u, 128499677u, 139022417u, 150406843u, 162723577u,
        176048909u, 190465427u, 206062531u, 222936881u, 241193053u,
        260944219u, 282312799u, 305431229u, 330442829u, 357502601u,
        386778277u, 418451333u, 452718089u, 489790921u, 529899637u,
        573292817u, 620239453u, 671030513u, 725980837u, 785430967u,
        849749479u, 919334987u, 994618837u, 1076067617u, 1164186217u,
        1259520799u, 1362662261u, 1474249943u, 1594975441u, 1725587117u,
        1866894511u, 2019773507u, 2185171673u, 2364114217u, 2557710269u,
        2767159799u, 2993761039u, 3238918481u, 3504151727u, 3791104843u,
        4101556399u, 4294967291u
    };
    const auto it = std::lower_bound(std::begin(primes), std::end(primes), num);
    return it == std::end(primes) ? num : *it;
}
}
}

#endif
