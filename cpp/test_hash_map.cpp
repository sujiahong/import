// 即使项目使用 Release 配置，也要执行测试中的断言。
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "data_structure/hash_map.h"
#include "base/base_macro.h"
#include <cassert>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

using Map = su::HashMap<int, std::string, 2>;
using Iter = Map::iterator;
using ConstIter = Map::const_iterator;

static_assert(std::is_same<decltype(*std::declval<Iter>()), Map::Pair&>::value, "dereference");
static_assert(std::is_same<decltype(++std::declval<Iter&>()), Iter&>::value, "prefix ++");
static_assert(std::is_same<decltype(--std::declval<Iter&>()), Iter&>::value, "prefix --");
static_assert(!std::is_assignable<decltype((std::declval<Iter>()->key)), int>::value, "immutable key");
static_assert(!std::is_assignable<decltype((std::declval<ConstIter>()->value)), std::string>::value,
              "immutable value through const_iterator");
static_assert(!std::is_convertible<ConstIter, Iter>::value, "const_iterator is read only");

static void TestIterationAndGrowth()
{
    Map map;
    assert(map.length() == 2 && map.begin() == map.end());
    const auto first = map.insert(10, "ten");
    map[20] = "twenty";
    assert(map.insert(10, "duplicate") == first);
    assert(map.length() == 2 && map.size() == 2 && first->value == "ten");

    const auto* address = &*first;
    for (int i = 3; i <= 100; ++i)
        map[i * 10] = std::to_string(i);
    assert(map.length() >= 100 && map.size() == 100);
    assert(first == map.find(10) && &*first == address);
    (*first).value = "changed";
    const Map& view = map;
    ConstIter converted = first;
    assert(converted == view.begin() && first == view.cbegin());
    assert(view.find(10)->value == "changed" && view.find(-1) == view.end());
    assert(std::distance(view.begin(), view.end()) == 100);

    int index = 1;
    for (const auto& entry : view)
    {
        assert(entry.key == index * 10);
        assert(view.find(entry.key)->value == entry.value);
        ++index;
    }
    auto it = view.cend();
    for (int i = 100; i > 0; --i)
        assert((--it)->key == i * 10);
    assert(it == view.begin());
    assert((it++)->key == 10 && it->key == 20);
    assert((it--)->key == 20 && it->key == 10);
    assert(map.erase(first) == 0 && map.begin()->key == 20);
}

struct LegacyKey
{
    int id;
    unsigned int hash_value() const { return 1; } // 强制所有键落入同一个桶。
    bool operator==(const LegacyKey& rhs) const { return id == rhs.id; }
};

static void TestCollisionsAndErase()
{
    using LegacyMap = su::HashMap<LegacyKey, int, 2>;
    LegacyMap map, other;
    for (int i = 1; i <= 5; ++i)
        map.insert({i}, i * 10);
    auto foreign = other.insert({3}, 33);
    assert(map.erase(foreign) == -1 && map.erase(map.end()) == -1);
    assert(map.erase(LegacyMap::iterator()) == -1);
    assert(other.size() == 1 && other.find({3})->value == 33 && map.size() == 5);

    assert(map.erase(map.find({3})) == 0);
    assert(map.erase(LegacyKey{3}) == -1);
    assert(map.erase(LegacyKey{1}) == 0 && map.erase(LegacyKey{5}) == 0);
    assert(map.size() == 2 && map.find({2})->value == 20 && map.find({4})->value == 40);
    assert(map.begin()->key.id == 2 && (--map.end())->key.id == 4);
    map.clear();
    assert(map.size() == 0 && map.begin() == map.end());
    assert(map[LegacyKey{2}] == 0 && map.size() == 1);
}

struct CustomHash
{
    unsigned int seed;
    std::size_t operator()(int key) const { return seed + key; }
};

static void TestHashAndStorage()
{
    su::HashMap<std::string, int, 4> strings;
    assert(strings.length() == 5);
    assert(strings["count"] == 0);
    ++strings["count"];
    assert(strings.find("count")->value == 1);

    su::HashMap<int, int, 2, CustomHash> custom(CustomHash{17});
    custom[4] = 7;
    assert(custom.find(4)->value == 7);

    struct Record { int id; _double_list_link link; };
    Record record = {};
    assert(containerof_new(&record.link, Record, link) == &record);
}

static void TestFailedInsert()
{
    struct Value
    {
        explicit Value(int n) : number(n) {}
        Value(const Value& other) : number(other.number)
        {
            if (number < 0)
                throw std::runtime_error("copy failed");
        }
        int number;
    };

    su::HashMap<int, Value, 2> map;
    auto first = map.insert(1, Value(10));
    map.insert(2, Value(20));
    // 重复键不应复制新值。第三个不同的键才需要扩容。
    assert(map.insert(1, Value(-1)) == first);
    try
    {
        map.insert(3, Value(-1));
        assert(false && "expected copy to throw");
    }
    catch (const std::runtime_error&)
    {
        assert(map.size() == 2 && map.length() == 2);
        assert(map.find(1) == first && first->value.number == 10);
        assert(map.find(2)->value.number == 20 && map.find(3) == map.end());
    }
    map.insert(3, Value(30));
    assert(map.length() > 2 && map.find(1) == first && map.size() == 3);
}

int main()
{
    TestIterationAndGrowth();
    TestCollisionsAndErase();
    TestHashAndStorage();
    TestFailedInsert();
}
