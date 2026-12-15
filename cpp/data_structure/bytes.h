#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace su
{
// Bytes 自己管理一块连续内存，末尾额外留一个 '\0'，方便按 C 字符串读取。
// 例如 Bytes("a\0b", 3) 保存 [a, \0, b, \0]，GetLen() 返回 3。
class Bytes
{
public:
    Bytes() = default;

    // enable_if 让这个构造函数只接收整数。这样 0 表示长度，nullptr 表示空指针。
    template <typename Integer,
              typename std::enable_if<std::is_integral<Integer>::value, int>::type = 0>
    Bytes(Integer len)
    {
        if (len < 0)
            throw std::length_error("Negative byte length");
        if (len == 0)
            return;

        // Bytes(20) 申请 21 个字节。末尾的 () 把它们全部置零，
        // 避免从只有 1 个字节的空字符串 "" 中复制 20 个字节。
        data_ = new char[StorageSize(len)]();
        len_ = capacity_ = static_cast<std::size_t>(len);
    }

    // 只传指针时，用 strlen 找到第一个 '\0'，再交给下面的带长度构造函数。
    Bytes(const char* str)
        : Bytes(str, str ? std::strlen(str) : 0)
    {
    }

    // 传入长度时，调用方要保证 data 至少有 len 个可读字节。空指针按空数据处理。
    Bytes(const char* data, std::size_t len)
    {
        if (data)
            ResetBytes(data, len);
    }

    Bytes(const std::string& str)
        : Bytes(str.data(), str.size())
    {
    }

    // 深拷贝。两个对象各自保存一份数据，修改其中一个不会影响另一个。
    Bytes(const Bytes& other)
        : Bytes(other.GetData(), other.len_)
    {
    }

    // 移动构造。当前对象起初为空，交换后接管 other 的内存，other 变为空对象。
    Bytes(Bytes&& other) noexcept
    {
        Swap(other);
    }

    ~Bytes()
    {
        delete[] data_;
    }

    const char* GetData() const noexcept
    {
        // 默认构造或移走数据后，仍能安全读取 GetData()[0]。
        return data_ ? data_ : "";
    }

    std::size_t GetLen() const noexcept
    {
        return len_;
    }

    Bytes& operator=(const Bytes& other)
    {
        if (this != &other)
            ResetBytes(other.GetData(), other.len_);
        return *this;
    }

    Bytes& operator=(Bytes&& other) noexcept
    {
        // 以 a = std::move(b) 为例，moved 先接管 b 的内存，
        // 再与 a 交换。函数结束时，moved 析构并释放 a 原来的内存。
        Bytes moved(std::move(other));
        Swap(moved);
        return *this;
    }

    Bytes& operator=(const char* str)
    {
        ResetBytes(str, str ? std::strlen(str) : 0);
        return *this;
    }

    Bytes& operator=(const std::string& str)
    {
        ResetBytes(str.data(), str.size());
        return *this;
    }

    bool operator==(const Bytes& other) const noexcept
    {
        // 按长度比较所有字节，确保 "a\0b" 和 "a\0c" 能区分开。
        return len_ == other.len_ && std::memcmp(GetData(), other.GetData(), len_) == 0;
    }

private:
    /// 计算存储所需的字节数，末尾额外留一个 '\0'。
    static std::size_t StorageSize(std::uintmax_t len)
    {
        // 先用能容纳传入长度的无符号整数检查上限，防止 len + 1 溢出为 0。
        if (len >= std::numeric_limits<std::size_t>::max())
            throw std::length_error("Byte length leaves no room for a terminator");
        return static_cast<std::size_t>(len) + 1;
    }

    void ResetBytes(const char* data, std::size_t len)
    {
        // 例如先创建 Bytes(20)，再赋值 "abc"，此时 len_ 为 3，capacity_ 仍为 20。
        // 下次赋值 10 个字节可以复用这块内存，超过 20 个字节才需要重新申请。
        if (len > capacity_)
        {
            // 先完成分配和复制，分配失败时原对象仍然有效。
            char* buffer = new char[StorageSize(len)];
            std::memcpy(buffer, data, len);
            delete[] data_;
            data_ = buffer;
            capacity_ = len;
        }
        else if (len > 0)
        {
            // 例如 b = b.GetData() + 1，把 "abcdef" 中的 "bcdef" 往前移一位。
            // 源和目标有重叠，memmove 可以安全处理这种情况。
            std::memmove(data_, data, len);
        }

        // 即使新数据比原来短，也要在新末尾写入 '\0'，避免读出残留内容。
        len_ = len;
        if (data_)
            data_[len_] = '\0';
    }

    void Swap(Bytes& other) noexcept
    {
        std::swap(data_, other.data_);
        std::swap(len_, other.len_);
        std::swap(capacity_, other.capacity_);
    }

    char* data_ = nullptr;
    std::size_t len_ = 0;       // 有效字节数，不含末尾的 '\0'
    std::size_t capacity_ = 0;  // 已分配的可用字节数，不含末尾的 '\0'
};
}
