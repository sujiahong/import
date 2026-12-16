#ifndef SU_GEOMETRY_SEGMENT_HPP
#define SU_GEOMETRY_SEGMENT_HPP

#include "point.hpp"
#include <cstddef>
#include <initializer_list>
#include <random>

namespace su
{
/// @brief 计算线段的长度。
/// @param s 包含起点 start 和终点 end 的线段
/// @return 两个端点之间的距离，端点重合时为 0。
inline double Length(const Segment& s) { return Distance(s.start, s.end); }

/// @brief 在线段上找到离指定点最近的位置。
/// @param s 要查找的线段
/// @param p 线段内外的任意点
/// @return 最近点的坐标，可能是线段中间的点，也可能是某个端点。
inline Point ClosestPoint(const Segment& s, Point p)
{
    const Point v = s.end - s.start;
    const double len2 = Dot(v, v);
    // 线段缩成一个点时，最近点只能是这个点。
    if (len2 == 0)
        return s.start;
    // 从 p 向线段所在的直线作垂线，交点叫垂足。把起点记为 0、终点记为 1，t 就是垂足的位置。
    // 例如 t = 0.5 表示中点，t = 1.2 表示垂足越过了终点，超出的距离是线段长度的 20%。
    const double t = Dot(p - s.start, v) / len2;
    // 垂足落在起点之前或终点之后时，取距离更近的端点。
    if (t <= 0) return s.start;
    if (t >= 1) return s.end;
    // 垂足落在线段内部，从起点沿线段方向走 t 倍的位移即可到达。
    return s.start + v * t;
}

/// @brief 计算点到线段的最短距离。
/// @param s 线段，只考虑两个端点之间的部分
/// @param p 要测量的点
/// @return p 到线段上最近点的距离。p 在线段上时理论距离为 0。
inline double Distance(const Segment& s, Point p) { return Distance(ClosestPoint(s, p), p); }

/// @brief 计算点到线段的最短距离，支持先传点再传线段。
/// @param p 要测量的点
/// @param s 目标线段
/// @return 与 Distance(s, p) 相同的距离。
inline double Distance(Point p, const Segment& s) { return Distance(s, p); }

/// @brief 判断一个点是否在线段上。
/// @param s 要检查的线段
/// @param p 待判断的点
/// @return 点在线段上或与端点重合时返回 true。只在延长线上时返回 false。
inline bool Contains(const Segment& s, Point p)
{
    // 先检查是否共线，再检查横纵坐标是否都在两端之间，排除延长线上的点。
    return geometry_detail::orientation(s.start, s.end, p) == 0
        && std::min(s.start.x, s.end.x) <= p.x && p.x <= std::max(s.start.x, s.end.x)
        && std::min(s.start.y, s.end.y) <= p.y && p.y <= std::max(s.start.y, s.end.y);
}

/// @brief 求两条线段的交点或重叠部分。
/// @param a 第一条线段
/// @param b 第二条线段
/// @param[out] result 接收交集。只有一个交点时，start 和 end 都是该点。重叠时分别保存两端，顺序不固定
/// @return 有公共点返回 true。没有公共点返回 false，result 保持原值。
inline bool Intersection(const Segment& a, const Segment& b, Segment& result)
{
    using geometry_detail::orientation;
    // ab0、ab1 分别记录 b 的两个端点在直线 a 的哪一侧。ba0、ba1 反过来检查。
    const int ab0 = orientation(a.start, a.end, b.start);
    const int ab1 = orientation(a.start, a.end, b.end);
    const int ba0 = orientation(b.start, b.end, a.start);
    const int ba1 = orientation(b.start, b.end, a.end);
    // 情况一，两组符号都相反，说明两条线段从内部交叉，只有一个交点。
    if (ab0 * ab1 < 0 && ba0 * ba1 < 0)
    {
        const Point u = a.end - a.start, v = b.end - b.start;
        // 把交点写成 a.start + t * u。例如 t = 0.25 表示从 a 的起点走到全长的四分之一处。
        // 交点也在 b 上，所以从 b.start 到交点的位移与 v 的叉积为 0。展开这个等式就能求出 t。
        const double t = Cross(b.start - a.start, v) / Cross(u, v);
        // 若 b 是竖线或横线，直接使用它固定的 x 或 y。其余坐标用一次乘加计算，减少舍入误差。
        const Point hit{v.x == 0 ? b.start.x : std::fma(t, u.x, a.start.x),
                        v.y == 0 ? b.start.y : std::fma(t, u.y, a.start.y)};
        // 用首尾相同的线段表示单个交点，调用方读取 result.start 即可。
        result = {hit, hit};
        return true;
    }
    // 情况二，两个端点严格位于另一条直线的同一侧，线段之间没有交点。
    if (ab0 * ab1 > 0 || ba0 * ba1 > 0)
        return false;

    // 情况三，可能只接触一个端点，也可能共线重叠。检查四个端点就能找到公共部分的两端。
    Segment overlap{};
    bool found = false;
    for (Point p : {a.start, a.end, b.start, b.end})
    {
        // 只保留同时落在两条线段上的端点。
        if (!Contains(a, p) || !Contains(b, p))
            continue;
        // 先按单个交点保存。若再找到另一个不同的公共端点，两个点之间就是重叠部分。
        if (!found)
            overlap = {p, p};
        else if (!geometry_detail::same(overlap.start, p))
            overlap.end = p;
        found = true;
    }
    // 确认有交集后才写回，查找失败时保留调用方原来的 result。
    if (found)
        result = overlap;
    return found;
}

/// @brief 判断两条线段是否有公共点。
/// @param a 第一条线段
/// @param b 第二条线段
/// @return 交叉、端点接触或重叠时均返回 true。需要交点坐标时调用 Intersection。
inline bool Intersects(const Segment& a, const Segment& b)
{
    // 复用求交函数，只把是否相交的结果交给调用方。
    Segment result;
    return Intersection(a, b, result);
}

/// @brief 求能包住整条线段的最小轴对齐矩形。
/// @param s 需要包围的线段
/// @return 包围矩形。水平线段的高度为 0，竖直线段的宽度为 0。
inline Rectangle BoundingRect(const Segment& s)
{
    // 分别取两个端点较小的 x 和 y 得到左下角，坐标差的绝对值就是宽度和高度。
    return {{std::min(s.start.x, s.end.x), std::min(s.start.y, s.end.y)},
            std::abs(s.start.x - s.end.x), std::abs(s.start.y - s.end.y)};
}

/// @brief 在线段上按长度均匀随机选一个点，等长的各段被选中的概率相同。
/// @param s 取点范围，从 s.start 到 s.end 的线段
/// @param[in,out] gen 调用方提供的随机数引擎，每次取点会更新它的状态
/// @return 随机点的坐标。两个端点重合时返回起点。
template<typename Generator>
inline Point RandomPoint(const Segment& s, Generator& gen)
{
    // t 表示从起点向终点走过的比例。例如 t 为 0.5 时，取到的是线段中点。
    std::uniform_real_distribution<double> unit(0, 1);
    const double t = unit(gen);
    // 两个坐标必须使用同一个比例，否则随机点可能偏离线段。
    const Point delta = s.end - s.start;
    if (std::isfinite(delta.x) && std::isfinite(delta.y))
        return s.start + delta * t;

    // 两端坐标一正一负且数值极大时，相减可能溢出。改为先乘各自的比例再相加。
    return s.start * (1 - t) + s.end * t;
}

/// @brief 在线段的两个端点中随机选一个。要在整条线段上取点，请用 RandomPoint。
/// @param s 提供起点和终点的线段
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 起点和终点各有一半概率被选中。
template<typename Generator>
inline Point RandomBoundaryPoint(const Segment& s, Generator& gen)
{
    return std::bernoulli_distribution(0.5)(gen) ? s.start : s.end;
}

namespace geometry_detail
{
/// @brief 在首尾相连的多条直边上按长度均匀取点，供三角形、矩形和多边形共用。
/// @param v 按边界顺序排列的顶点数组
/// @param n 顶点数，至少为 3，末尾不重复首点
/// @param perimeter 所有边的长度之和
/// @param[in,out] gen 用来决定沿边界走多远的随机数引擎
/// @return 从首点沿边界走过随机距离后到达的位置。
template<typename Generator>
inline Point random_edge_point(const Point* v, std::size_t n, double perimeter, Generator& gen)
{
    require(std::isfinite(perimeter) && perimeter > 0);
    // 从整圈周长中选一段距离。长度占周长一半的边，被选中的概率也为一半。
    double remaining = std::uniform_real_distribution<double>(0, perimeter)(gen);
    for (std::size_t i = 0; i < n; ++i)
    {
        const Point a = v[i], b = v[(i + 1) % n];
        const double length = Distance(a, b);
        // 剩下的距离不足以走完当前边时，按比例求出停下的位置。
        if (remaining < length)
            return a + (b - a) * (remaining / length);
        remaining -= length;
    }
    // 浮点舍入可能使行走距离恰好达到一整圈，此时回到起点。
    return v[0];
}
}
}

#endif
