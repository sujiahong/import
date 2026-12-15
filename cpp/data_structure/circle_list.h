#ifndef SU_CIRCLE_LIST_H
#define SU_CIRCLE_LIST_H

#include <algorithm>
#include <limits>
#include <memory>
#include <new>

namespace su
{
// 固定容量的先进先出队列。使用前先调用 Create，队满时写入失败，已有数据不会被覆盖。
// 把数组首尾相接，读写下标走到末尾后就回到 0，出队时无需搬动其他元素。
// 例如 Create(5) 会分配 6 个位置。下面的队列按顺序存着 A、B、C、D。
//   下标    0   1   2   3   4   5
//   内容    C   D   -   -   A   B
// 此时 head = 4，下一次从这里读出 A。tail = 2，下一次从这里写入。
// 始终留一个空位，这样 head == tail 表示队空，tail 再走一步就到 head 表示队满。
// T 需要支持默认构造和拷贝赋值。多个线程共用队列时，调用方需要自行同步。
template<typename T>
class CircleQueue
{
public:
    typedef T* _ptr_type;

    CircleQueue() = default;
    // 每个队列独占自己的数组，禁止拷贝。
    CircleQueue(const CircleQueue&) = delete;
    CircleQueue& operator=(const CircleQueue&) = delete;

    // 创建最多容纳 a_size 个元素的空队列。重复创建成功后，原有数据会被清空。
    // 容量无效或内存分配失败时返回 false，原队列保持不变。
    bool Create(unsigned int a_size)
    {
        // 排除最大值，防止为预留位置加 1 时溢出。
        if (a_size == 0 || a_size == std::numeric_limits<unsigned int>::max())
            return false;

        T* elements = new (std::nothrow) T[a_size + 1];
        if (!elements)
            return false;

        m_elements_.reset(elements);
        m_size_ = a_size + 1;
        Clear();
        return true;
    }

    // 释放数组，恢复到未创建状态。对象析构时也会自动释放数组。
    void Destroy()
    {
        m_elements_.reset();
        m_size_ = 0;
        Clear();
    }

    // 兼容原来的拼写。
    void Destory() { Destroy(); }

    // 清空队列并保留容量，可直接再次写入。
    // Clear 和出队操作只移动下标，槽位中的对象会保留到被覆盖或数组释放时。
    void Clear()
    {
        m_head_ = 0;
        m_tail_ = 0;
    }

    // 将一个元素复制到队尾。未创建或队满时返回 false。
    bool Push(const T& a_ele)
    {
        if (GetFreeSpace() == 0)
            return false;
        m_elements_[m_tail_] = a_ele;
        m_tail_ = Advance(m_tail_, 1);
        return true;
    }

    // 取出队头元素并推进队头。队空时返回 false，a_ele 保持原值。
    bool Pop(T& a_ele)
    {
        if (!PeekFront(a_ele))
            return false;
        m_head_ = Advance(m_head_, 1);
        return true;
    }

    // 只查看队头元素，下一次 Pop 仍会取到它。
    bool PeekFront(T& a_ele) const
    {
        if (IsEmpty())
            return false;
        a_ele = m_elements_[m_head_];
        return true;
    }

    // 丢弃队头元素，无需提供接收变量。队空时返回 false。
    bool RemoveFront()
    {
        return Pop(nullptr, 1);
    }

    // 返回还能写入的元素个数，不包含预留的空位。
    unsigned int GetFreeSpace() const
    {
        return GetMaxQueueLen() - GetQueueLen();
    }

    // 批量接口中的 a_size 都按元素个数计算，调用方需保证缓冲区至少有 a_size 个位置。
    // 从源数组依次写入队尾。源指针为空、数量为 0 或空间不足时，整批都不写入。
    bool Push(const T* a_ele_ptr, unsigned int a_size)
    {
        if (!a_ele_ptr || a_size == 0 || a_size > GetFreeSpace())
            return false;

        // 先从队尾写到数组末尾，剩余元素从下标 0 继续写。
        const unsigned int first = std::min(a_size, m_size_ - m_tail_);
        std::copy_n(a_ele_ptr, first, m_elements_.get() + m_tail_);
        if (first < a_size)
            std::copy_n(a_ele_ptr + first, a_size - first, m_elements_.get());
        m_tail_ = Advance(m_tail_, a_size);
        return true;
    }

    // 从队头取出 a_size 个元素。传入 nullptr 时直接丢弃这些元素。
    // 数量为 0 或队列中元素不足时返回 false，队头不移动。
    bool Pop(T* a_ele_ptr, unsigned int a_size)
    {
        if (a_size == 0 || a_size > GetQueueLen())
            return false;
        if (a_ele_ptr)
            CopyOut(a_ele_ptr, m_head_, a_size);
        m_head_ = Advance(m_head_, a_size);
        return true;
    }

    // 跳过队头的 a_offset 个元素，复制接下来的 a_size 个元素，不改变队头。
    // 例如对上图调用 GetData(buf, 2, 1)，buf 中会得到 B、C，队头仍是 A。
    bool GetData(T* a_ele_ptr, unsigned int a_size, unsigned int a_offset = 0) const
    {
        const unsigned int len = GetQueueLen();
        // 先检查偏移，再用剩余长度判断，避免直接计算 a_offset + a_size 时溢出。
        if (!a_ele_ptr || a_size == 0 || a_offset > len || a_size > len - a_offset)
            return false;
        CopyOut(a_ele_ptr, Advance(m_head_, a_offset), a_size);
        return true;
    }

    // 返回当前元素个数。队尾绕回数组开头时，长度为末段和首段的元素数之和。
    unsigned int GetQueueLen() const
    {
        if (m_head_ > m_tail_)
            return m_size_ - (m_head_ - m_tail_);
        return m_tail_ - m_head_;
    }

    // 返回 Create 指定的可用容量。未创建或已销毁时返回 0。
    unsigned int GetMaxQueueLen() const
    {
        return m_size_ == 0 ? 0 : m_size_ - 1;
    }

    // 未创建时队列为空，但不算满。
    bool IsFull() const
    {
        return m_size_ != 0 && GetFreeSpace() == 0;
    }

    bool IsEmpty() const
    {
        return m_head_ == m_tail_;
    }

private:
    // 从 pos 向前走 count 步，返回新下标。调用方保证移动距离不超过队列容量。
    // 先算走到下标 0 需要几步，避免 pos + count 溢出。恰好走完时返回 0。
    unsigned int Advance(unsigned int pos, unsigned int count) const
    {
        const unsigned int remaining = m_size_ - pos;
        return count < remaining ? pos + count : count - remaining;
    }

    // Pop 和 GetData 共用的读取逻辑。start 是数组下标，调用前已检查可读数量。
    // 例如上图从下标 4 读 4 个元素，先复制 A、B，再从下标 0 复制 C、D。
    void CopyOut(T* dest, unsigned int start, unsigned int count) const
    {
        const unsigned int first = std::min(count, m_size_ - start);
        std::copy_n(m_elements_.get() + start, first, dest);
        if (first < count)
            std::copy_n(m_elements_.get(), count - first, dest + first);
    }

    std::unique_ptr<T[]> m_elements_;
    unsigned int m_size_ = 0; // 数组实际长度，包含预留的空位
    unsigned int m_head_ = 0; // 下一个待读取的位置
    unsigned int m_tail_ = 0; // 下一个待写入的位置
};
}

#endif
