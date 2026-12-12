/////////哈希值算法
#pragma once

#include <cstdint>
#include <string>

namespace su
{
// DJB2哈希算法（经典字符串哈希算法）
inline uint32_t djb2_hash(const std::string& str, uint32_t seed = 5381)
{
    uint32_t hash = seed;
    for (unsigned char c : str) {
        hash = ((hash << 5) + hash) + c; // hash * 33 + c
    }
    return hash;
}

// FNV-1a哈希算法（适用于小数据）
inline uint32_t fnv1a_hash(const std::string& str, uint32_t seed = 0x811C9DC5)
{
    const uint32_t prime = 0x01000193; // 16777619
    uint32_t hash = seed;
    for (unsigned char c : str) {
        hash ^= static_cast<uint32_t>(c);
        hash *= prime;
    }
    return hash;
}

// 高 32 位为 FNV-1a，低 32 位为 DJB2。
inline uint64_t combined_hash(const std::string& str)
{
    return (static_cast<uint64_t>(fnv1a_hash(str)) << 32) | djb2_hash(str);
}

// 按小端序读取最多 8 个字节，支持未对齐的地址。
inline uint64_t load_bytes(const char* p, int n)
{
    uint64_t result = 0;
    while (n > 0) {
        result = (result << 8) | static_cast<unsigned char>(p[--n]);
    }
    return result;
}

inline uint64_t shift_mix(uint64_t v)
{
    return v ^ (v >> 47);
}

static const uint64_t f_m = 0xc6a4a7935bd1e995ULL;

/// @brief 使用 MurmurHash64A 计算 len 个字节的哈希值。
inline uint64_t supcHash(const void* ptr, uint32_t len, uint64_t seed = 0xc70f6907UL)
{
    const char* buf = static_cast<const char*>(ptr);
    uint64_t hash = seed ^ (len * f_m);
    while (len >= 8)
    {
        const uint64_t block = load_bytes(buf, 8);
        hash ^= shift_mix(block * f_m) * f_m;
        hash *= f_m;
        buf += 8;
        len -= 8;
    }
    if (len > 0)
    {
        hash ^= load_bytes(buf, len);
        hash *= f_m;
    }
    hash = shift_mix(hash) * f_m;
    hash = shift_mix(hash);
    return hash;
}

}
