#ifndef SU_GEOMETRY_TRIANGLE_HPP
#define SU_GEOMETRY_TRIANGLE_HPP

#include "rectangle.hpp"
#include "segment.hpp"

namespace su
{
/// @brief 判断三个顶点能否围成有面积的三角形。
/// @param t 由 a、b、c 三个顶点组成的三角形
/// @return 三个顶点互不重合且不共线时返回 true。
inline bool IsValid(const Triangle& t) { return geometry_detail::orientation(t.a, t.b, t.c) != 0; }

/// @brief 判断三个顶点的排列方向。
/// @param t 按 a、b、c 的顺序检查的三角形
/// @return 顺时针时返回 true，逆时针或三角形无效时返回 false。
inline bool IsClockwise(const Triangle& t) { return geometry_detail::orientation(t.a, t.b, t.c) < 0; }

/// @brief 计算三角形面积。
/// @param t 要计算的三角形
/// @return 面积大小，顶点顺序不影响结果。三点共线或重合时返回 0。
inline double Area(const Triangle& t) { return IsValid(t) ? std::abs(Cross(t.a, t.b, t.c)) / 2 : 0; }

/// @brief 计算三角形周长。
/// @param t 要计算的三角形
/// @return 按 a 到 b、b 到 c、c 到 a 走一圈的总距离。
inline double Perimeter(const Triangle& t)
{
    // 最后一段从 c 回到 a，三条边才组成一圈。
    return Distance(t.a, t.b) + Distance(t.b, t.c) + Distance(t.c, t.a);
}

/// @brief 求三角形的重心，也就是三条中线的交点。
/// @param t 要计算的三角形
/// @return 重心坐标。例如 (0, 0)、(3, 0)、(0, 3) 的重心是 (1, 1)。
/// @throws std::invalid_argument 三个顶点无法围成三角形。
inline Point Centroid(const Triangle& t)
{
    geometry_detail::require(IsValid(t));
    // 取三个顶点的平均位置。先以 a 为原点求相对位置，最后再加回 a。
    return t.a + ((t.b - t.a) + (t.c - t.a)) * (1.0 / 3);
}

/// @brief 判断点是否在三角形内。
/// @param t 顶点按顺时针或逆时针排列的三角形
/// @param p 待判断的点
/// @return 点在内部、边上或顶点上时返回 true。无效三角形返回 false。
inline bool Contains(const Triangle& t, Point p)
{
    using geometry_detail::orientation;
    // 先确定三个顶点的绕行方向。direction 为 0 时三角形无效。
    const int direction = orientation(t.a, t.b, t.c);
    // 逆时针走时内部在每条边的左侧，顺时针时在右侧。乘以 direction 后可以统一判断，等号保留边界。
    return direction && direction * orientation(t.a, t.b, p) >= 0
                     && direction * orientation(t.b, t.c, p) >= 0
                     && direction * orientation(t.c, t.a, p) >= 0;
}

/// @brief 求能包住整个三角形的最小轴对齐矩形。
/// @param t 需要包围的三角形
/// @return 覆盖三个顶点的矩形，三点共线时也能计算。
inline Rectangle BoundingRect(const Triangle& t)
{
    // 矩形只要包住三个顶点，就能包住连接它们的三条直边。
    return BoundingRect(std::vector<Point>{t.a, t.b, t.c});
}

/// @brief 在三角形内按面积均匀随机取点，面积相同的区域被选中的概率相同。
/// @param t 取点范围，三个顶点可以按顺时针或逆时针排列
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 三角形内的点，允许落在边界上。
/// @throws std::invalid_argument 顶点重合或三点共线。
template<typename Generator>
inline Point RandomPoint(const Triangle& t, Generator& gen)
{
    geometry_detail::require(IsValid(t));
    std::uniform_real_distribution<double> unit(0, 1);
    // 从 a 出发，沿着 ab 走 u 倍、沿着 ac 走 v 倍。两个比例独立取值时，覆盖整个平行四边形。
    double u = unit(gen), v = unit(gen);
    // u + v 超过 1 时，点越过了 bc 边。绕 bc 的中点旋转半圈，把外面的半块移回三角形内。
    if (u + v > 1)
    {
        u = 1 - u;
        v = 1 - v;
    }
    return t.a + ((t.b - t.a) * u + (t.c - t.a) * v);
}

/// @brief 在三角形的三条边上按长度均匀随机取点。
/// @param t 要取边界点的三角形
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 位于 ab、bc 或 ca 上的点。
/// @throws std::invalid_argument 三角形无效或周长超出可表示范围。
template<typename Generator>
inline Point RandomBoundaryPoint(const Triangle& t, Generator& gen)
{
    geometry_detail::require(IsValid(t));
    const Point vertices[] = {t.a, t.b, t.c};
    return geometry_detail::random_edge_point(vertices, 3, Perimeter(t), gen);
}
}

#endif
