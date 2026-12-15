#include "data_structure/circle_list.h"

#include <cassert>
#include <limits>
#include <string>
#include <type_traits>

using su::CircleQueue;

static_assert(!std::is_copy_constructible<CircleQueue<int>>::value, "queue owns its storage");
static_assert(!std::is_copy_assignable<CircleQueue<int>>::value, "queue owns its storage");

static void TestLifecycle()
{
    CircleQueue<int> q;
    int value = 0;
    assert(q.IsEmpty() && !q.IsFull());
    assert(q.GetMaxQueueLen() == 0 && q.GetFreeSpace() == 0);
    assert(!q.Push(1) && !q.Push(&value, 1));
    assert(!q.Pop(value) && !q.PeekFront(value) && !q.RemoveFront());

    assert(q.Create(3));
    assert(q.Push(1) && q.Push(2) && q.RemoveFront());
    assert(!q.Create(0));
    assert(!q.Create(std::numeric_limits<unsigned int>::max()));
    assert(q.PeekFront(value) && value == 2);
    assert(q.Create(1));
    assert(q.IsEmpty() && q.GetFreeSpace() == 1);
    assert(q.Push(3) && q.IsFull() && !q.Push(4));
    assert(q.Pop(value) && value == 3);
    assert(q.Push(5));
    q.Clear();
    assert(q.IsEmpty() && q.GetMaxQueueLen() == 1);
    q.Destory();
    assert(q.GetMaxQueueLen() == 0 && !q.Push(6));
    q.Destroy();
    assert(q.Create(2) && q.Push(7));
}

static void TestWrap()
{
    CircleQueue<int> q;
    const int input[] = {1, 2, 3, 4, 5, 6, 7, 8};
    int output[5] = {};
    assert(q.Create(5));
    assert(q.Push(input, 4));
    assert(q.Pop(output, 3));
    assert(std::equal(output, output + 3, input));

    // 内部数组长度为 6，此时队头在下标 3，队尾在下标 4。
    assert(q.Push(input + 4, 4));
    assert(q.IsFull() && q.GetFreeSpace() == 0 && q.GetQueueLen() == 5);
    assert(!q.Push(input, 1));
    assert(q.GetData(output, 3, 1));
    assert(std::equal(output, output + 3, input + 4));
    assert(q.GetData(output, 2, 3));
    assert(std::equal(output, output + 2, input + 6));
    assert(!q.GetData(output, 3, 3));
    assert(!q.GetData(output, 1, std::numeric_limits<unsigned int>::max()));
    assert(!q.Pop(output, 6) && q.GetQueueLen() == 5);
    assert(q.Pop(output, 5));
    assert(std::equal(output, output + 5, input + 3));
    assert(q.IsEmpty() && q.GetFreeSpace() == 5);

    // 读写恰好到数组末尾。
    assert(q.Push(input, 4) && q.Pop(output, 4));
    assert(std::equal(output, output + 4, input));
    assert(!q.Push(nullptr, 1) && !q.Push(input, 0));
    assert(q.Push(input, 2));
    assert(!q.GetData(nullptr, 1) && !q.Pop(output, 0));
    assert(q.Pop(nullptr, 2) && q.IsEmpty());
}

static void TestStrings()
{
    CircleQueue<std::string> q;
    std::string input[] = {"first", std::string(128, 'b'), "third"};
    std::string output[3];
    assert(q.Create(3));
    assert(q.Push(input, 3) && q.Pop(nullptr, 3));
    assert(q.Push(input, 3));
    input[1].clear();
    assert(q.Pop(output, 3));
    assert(output[0] == "first" && output[1] == std::string(128, 'b') && output[2] == "third");
}

int main()
{
    TestLifecycle();
    TestWrap();
    TestStrings();
}
