#ifndef SU_GEOMETRY_POLYGON_HPP
#define SU_GEOMETRY_POLYGON_HPP

#include "circle.hpp"
#include "rectangle.hpp"
#include "segment.hpp"
#include "triangle.hpp"
#include <cstddef>

namespace su
{
namespace geometry_detail
{
/// @brief 统计多边形计算时要遍历的顶点数。
/// @param poly 沿边界排列的多边形
/// @return 如果末尾重复了首点，少计最后一个点。例如 A、B、C、A 返回 3。
inline std::size_t count(const Polygon& poly)
{
    const auto& v = poly.point_vec;
    // 如果末点就是首点，遍历时只保留首点那一次，原数组不变。
    return v.size() > 1 && same(v.front(), v.back()) ? v.size() - 1 : v.size();
}

/// @brief 计算多边形带方向的两倍面积，按需同时累加求重心需要的数据。
/// @param poly 沿边界排列的多边形
/// @param[in,out] weighted 传 nullptr 时只计算面积。求重心时传入初值为 (0, 0) 的点，接收加权和
/// @return 逆时针为正，顺时针为负。绝对值除以 2 是面积。
inline double twice_area(const Polygon& poly, Point* weighted = nullptr)
{
    const auto& v = poly.point_vec;
    const std::size_t n = count(poly);
    double sum = 0;
    // 固定第一个顶点，依次取后面相邻的两点组成三角形。例如四边形 ABCD 会取 ABC 和 ACD。
    for (std::size_t i = 1; i + 1 < n; ++i)
    {
        // 把首点当作原点，先算相对位移再做乘法，避免图形离原点很远时用两个很大的乘积相减。
        const Point a = v[i] - v[0], b = v[i + 1] - v[0];
        const double cross = Cross(a, b);
        // 保留正负号，让凹形边界外多算的部分相互抵消。全部加完再取绝对值。
        sum += cross;
        // 三个顶点的相对位置为 (0, 0)、a、b，所以小三角形的重心是 (a + b) / 3。
        // 用带正负号的两倍面积 cross 作为权重。公共的除数 3 留到 Centroid 中统一处理。
        if (weighted)
            *weighted = *weighted + (a + b) * cross;
    }
    return sum;
}
}

/// @brief 检查多边形的边是否互相穿过、重叠或发生额外接触。
/// @param poly 要检查的多边形，顶点沿边界依次排列
/// @return 存在自交时返回 true。相邻边只共用一个端点属于正常情况。
/// @note 少于三个顶点时返回 false。需要判断整个多边形是否有效时用 IsValid。
inline bool IsSelfIntersecting(const Polygon& poly)
{
    const auto& v = poly.point_vec;
    const std::size_t n = geometry_detail::count(poly);
    // 不足三个顶点时不检查自交。需要判断能否围成多边形，应调用 IsValid。
    if (n < 3)
        return false;
    for (std::size_t i = 0; i < n; ++i)
    {
        // 取当前顶点和相邻的两个顶点。下标绕回首尾，确保第一条边与最后一条边也被检查。
        const Point prev = v[(i + n - 1) % n], curr = v[i], next = v[(i + 1) % n];
        // 如果前后两个点在当前点的同一方向，说明沿同一直线走到这里又折返，两条相邻边发生重叠。
        if (geometry_detail::orientation(prev, curr, next) == 0 && Dot(prev - curr, next - curr) > 0)
            return true;

        // 从 i + 2 开始，跳过当前边和紧跟它的相邻边，避免把共用顶点当成交点。
        for (std::size_t j = i + 2; j < n; ++j)
        {
            // 第一条边和最后一条边也相邻，它们共用首点。
            if (i == 0 && j == n - 1)
                continue;
            // 其余边本来不应碰到当前边。只要有一对相交就可以结束检查。
            if (Intersects(Segment{curr, next}, Segment{v[j], v[(j + 1) % n]}))
                return true;
        }
    }
    return false;
}

/// @brief 判断一组顶点能否构成没有自交的多边形。
/// @param poly 要检查的多边形，可以是凹形或凸形
/// @return 至少有三个顶点、每条边长度非零、面积非零且没有自交时返回 true。
/// @note 最坏耗时 O(n²)。可在读入或修改顶点后检查一次，再多次查询。
inline bool IsValid(const Polygon& poly)
{
    const auto& v = poly.point_vec;
    const std::size_t n = geometry_detail::count(poly);
    // 至少要有三个顶点才可能围成一个区域。
    if (n < 3)
        return false;
    // 相邻顶点重合会产生长度为 0 的边，包括最后一点连回首点的那条边。
    for (std::size_t i = 0; i < n; ++i)
        if (geometry_detail::same(v[i], v[(i + 1) % n]))
            return false;
    // 先排除面积为 0 的情况，再进行耗时更长的逐对边相交检查。
    return geometry_detail::twice_area(poly) != 0 && !IsSelfIntersecting(poly);
}

/// @brief 计算多边形围成的面积。
/// @param poly 边界没有自交的多边形，允许凹形
/// @return 非负面积，顺时针和逆时针输入结果相同。
inline double Area(const Polygon& poly) { return std::abs(geometry_detail::twice_area(poly)) / 2; }

/// @brief 判断多边形的顶点排列方向。
/// @param poly 按边界顺序给出顶点的多边形
/// @return 顺时针时返回 true，逆时针或面积为 0 时返回 false。
inline bool IsClockwise(const Polygon& poly) { return geometry_detail::twice_area(poly) < 0; }

/// @brief 计算多边形周长。
/// @param poly 顶点沿边界排列的多边形
/// @return 所有边的长度之和，包含最后一个顶点到第一个顶点的距离。
inline double Perimeter(const Polygon& poly)
{
    const auto& v = poly.point_vec;
    const std::size_t n = geometry_detail::count(poly);
    double sum = 0;
    // 最后一次循环时，(i + 1) % n 回到下标 0，把闭合边也计入周长。
    for (std::size_t i = 0; i < n; ++i)
        sum += Distance(v[i], v[(i + 1) % n]);
    return sum;
}

/// @brief 求多边形的重心，可以理解成一块厚度均匀的薄板的平衡点。
/// @param poly 没有自交的多边形
/// @return 重心坐标。凹多边形的重心可能落在图形外。
/// @throws std::invalid_argument 多边形为空或带符号面积为 0。
inline Point Centroid(const Polygon& poly)
{
    Point weighted;
    // sum 保存带方向的两倍面积，weighted 保存各小三角形对重心位置的贡献之和。
    const double sum = geometry_detail::twice_area(poly, &weighted);
    // 面积为 0 时无法计算面积加权平均值，提前报错也避免除以 0。
    geometry_detail::require(sum != 0);
    // 每个三角形的重心是三个顶点的平均位置，所以还要除以 3。加回首点后得到实际坐标。
    return poly.point_vec.front() + weighted * (1 / (3 * sum));
}

/// @brief 判断点是否在多边形内。
/// @param poly 没有自交的多边形，凹形、凸形都支持
/// @param p 要检查的点
/// @return 点在内部、边上或顶点上时返回 true。少于三个顶点时返回 false。
inline bool Contains(const Polygon& poly, Point p)
{
    const auto& v = poly.point_vec;
    const std::size_t n = geometry_detail::count(poly);
    // 不足三个顶点时没有围成区域。
    if (n < 3)
        return false;
    // 想象从 p 向右画一条水平射线。每穿过一次边界就切换一次内外状态。
    bool inside = false;
    for (std::size_t i = 0; i < n; ++i)
    {
        const Point a = v[i], b = v[(i + 1) % n];
        // 先单独处理边和顶点，避免把正好落在边界上的点判到外面。
        if (Contains(Segment{a, b}, p))
            return true;
        // 第一个条件要求一个端点高于 p，另一个不高于 p。这样会跳过水平边。
        // 射线正好穿过顶点时，只计从顶点向上延伸的边。若两条边都向上，则连续翻转两次，内外状态不变。
        // 第二个条件检查交点是否在 p 右侧。边向上走时 p 应在边的左侧，向下走时相反。
        if ((a.y > p.y) != (b.y > p.y) && (Cross(a, b, p) > 0) == (b.y > a.y))
            inside = !inside;
    }
    // 穿过边界奇数次说明在内部，偶数次说明在外部。
    return inside;
}

/// @brief 判断实心圆和多边形是否有公共点，包括一方完全包含另一方的情况。
/// @param c 要检查的圆，center 是圆心，radius 是半径
/// @param poly 顶点沿边界排列且没有自交的多边形，支持凹形和凸形
/// @return 有重叠或仅接触边界时返回 true。半径为负或顶点不足三个时返回 false。
/// @note 为保持 O(n) 的查询时间，函数不检查自交。可在修改顶点后用 IsValid(poly) 检查一次。
inline bool Intersects(const Circle& c, const Polygon& poly)
{
    const std::size_t n = geometry_detail::count(poly);
    if (!IsValid(c) || n < 3)
        return false;

    // 圆心在多边形内或边界上时，圆心本身就是公共点。这样也能识别完全在多边形内的小圆。
    if (Contains(poly, c.center))
        return true;

    // 圆心在外面时，只要多边形有一条边碰到圆或落在圆内，两者就相交。
    // 不能只检查顶点，因为一条边的两端都在圆外，中间仍可能穿过圆。
    const auto& v = poly.point_vec;
    for (std::size_t i = 0; i < n; ++i)
    {
        // 最后一条边从末尾顶点连回首点。
        if (Intersects(c, Segment{v[i], v[(i + 1) % n]}))
            return true;
    }
    return false;
}

/// @brief 判断多边形与实心圆是否相交，支持先传多边形。
/// @param poly 顶点沿边界排列且没有自交的多边形
/// @param c 要检查的圆
/// @return 与 Intersects(c, poly) 相同，相切或完全包含也返回 true。
inline bool Intersects(const Polygon& poly, const Circle& c) { return Intersects(c, poly); }

/// @brief 判断多边形是否为凸多边形，即边界没有向内凹的角。
/// @param poly 按边界顺序给出顶点的多边形
/// @return 有效且没有凹角时返回 true，允许一条直边上有多个顶点。
/// @note 内部会检查自交，最坏耗时 O(n²)。
inline bool IsConvex(const Polygon& poly)
{
    // 先排除自交等无效输入。例如五角星的连线可能每次都向同一侧转，但它存在自交。
    if (!IsValid(poly))
        return false;
    const auto& v = poly.point_vec;
    const std::size_t n = geometry_detail::count(poly);
    // 用顶点的绕行方向确定正常的转弯方向，顺时针向右转，逆时针向左转。
    const int direction = IsClockwise(poly) ? -1 : 1;
    for (std::size_t i = 0; i < n; ++i)
        // 每次看连续三个顶点。一旦出现反方向转弯就找到了凹角。三点共线时允许继续直走。
        if (direction * geometry_detail::orientation(v[i], v[(i + 1) % n], v[(i + 2) % n]) < 0)
            return false;
    return true;
}

/// @brief 求能包住整个多边形的最小轴对齐矩形。
/// @param poly 需要包围的多边形
/// @return 覆盖所有顶点的矩形。
/// @throws std::invalid_argument 多边形没有顶点。
inline Rectangle BoundingRect(const Polygon& poly) { return BoundingRect(poly.point_vec); }

inline PolygonSampler::PolygonSampler(const Polygon& poly)
{
    geometry_detail::require(IsValid(poly));
    const std::size_t n = geometry_detail::count(poly);
    // 只在副本上删除顶点，去掉末尾重复的首点，统一按逆时针处理。
    std::vector<Point> v(poly.point_vec.begin(), poly.point_vec.begin() + n);
    if (IsClockwise(poly))
        std::reverse(v.begin(), v.end());
    triangles_.reserve(n - 2);
    cumulative_areas_.reserve(n - 2);

    double total = 0;
    while (v.size() >= 3)
    {
        bool removed = false;
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const std::size_t prev = (i + v.size() - 1) % v.size();
            const std::size_t next = (i + 1) % v.size();
            const Triangle ear{v[prev], v[i], v[next]};
            const int turn = geometry_detail::orientation(ear.a, ear.b, ear.c);
            // 凹角处直接连线可能切到多边形外面，换下一个顶点尝试。
            if (turn < 0)
                continue;
            if (turn > 0)
            {
                // 三角形内或新连线上的其他顶点会挡住这次切割。跳过它，避免留下自交或重叠的边。
                bool blocked = false;
                for (std::size_t j = 0; j < v.size(); ++j)
                {
                    if (j != prev && j != i && j != next && Contains(ear, v[j]))
                    {
                        blocked = true;
                        break;
                    }
                }
                if (blocked)
                    continue;
                // 记录累积面积。例如两块面积为 2 和 3，就保存 2 和 5，取点时按 2:3 分配概率。
                total += Area(ear);
                triangles_.push_back(ear);
                cumulative_areas_.push_back(total);
            }
            // 切下三角形后，前后两个顶点直接相连。若三点共线，只删除中间点，不增加面积。
            v.erase(v.begin() + i);
            removed = true;
            break;
        }
        // 一整圈都找不到可删除的顶点时停止，避免浮点误差导致死循环。
        geometry_detail::require(removed);
    }
    geometry_detail::require(total > 0 && std::isfinite(total));
}

/// @brief 在已剖分的多边形内按面积均匀随机取点，每次查找耗时 O(log n)。
/// @param sampler 用 PolygonSampler sampler(poly) 创建的采样器，可在循环中反复使用
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 多边形内的点，允许落在边界上。
template<typename Generator>
inline Point RandomPoint(const PolygonSampler& sampler, Generator& gen)
{
    const auto& areas = sampler.cumulative_areas_;
    geometry_detail::require(!areas.empty());
    // 把总面积看作一条刻度尺。随机落到哪一段，就从对应的三角形内取点。
    const double value = std::uniform_real_distribution<double>(0, areas.back())(gen);
    // 只查找前面的分界线，超过所有分界线时自然选中最后一个三角形。
    const auto it = std::upper_bound(areas.begin(), areas.end() - 1, value);
    return RandomPoint(sampler.triangles_[it - areas.begin()], gen);
}

/// @brief 在凹多边形或凸多边形内按面积均匀随机取点。
/// @param poly 顶点按边界顺序排列的多边形，允许末尾重复首点
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 多边形内的点，允许落在边界上。
/// @throws std::invalid_argument 多边形无效或无法完成剖分。
/// @note 每次调用都会重新剖分。连续取点时可在循环外创建 PolygonSampler。
template<typename Generator>
inline Point RandomPoint(const Polygon& poly, Generator& gen)
{
    return RandomPoint(PolygonSampler(poly), gen);
}

/// @brief 沿多边形的外边界按长度均匀随机取点，包含凹进去的边。
/// @param poly 顶点按边界顺序排列的多边形，最后一个顶点自动连接首点
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 位于多边形某条边上的点。
/// @throws std::invalid_argument 多边形无效或周长超出可表示范围。
template<typename Generator>
inline Point RandomBoundaryPoint(const Polygon& poly, Generator& gen)
{
    geometry_detail::require(IsValid(poly));
    // 直接沿原始边界取点，避免选到剖分时产生的内部对角线。
    return geometry_detail::random_edge_point(poly.point_vec.data(), geometry_detail::count(poly),
                                             Perimeter(poly), gen);
}
}

#endif
