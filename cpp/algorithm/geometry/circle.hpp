#ifndef SU_GEOMETRY_CIRCLE_HPP
#define SU_GEOMETRY_CIRCLE_HPP

#include "rectangle.hpp"
#include "segment.hpp"

namespace su
{
/// @brief 检查圆的半径是否有效。
/// @param c 要检查的圆
/// @return 半径大于或等于 0 时返回 true。半径为 0 的圆只包含圆心。
inline bool IsValid(const Circle& c) { return c.radius >= 0; }

/// @brief 计算圆的面积。
/// @param c 要计算的圆，radius 为半径
/// @return 圆面积，单位为坐标单位的平方。
/// @throws std::invalid_argument 半径为负。
inline double Area(const Circle& c)
{
    geometry_detail::require(IsValid(c));
    // 圆面积等于 π 乘以半径的平方。
    return kPi * c.radius * c.radius;
}

/// @brief 计算圆的周长。
/// @param c 要计算的圆，radius 为半径
/// @return 沿圆周走一圈的距离。
/// @throws std::invalid_argument 半径为负。
inline double Perimeter(const Circle& c)
{
    geometry_detail::require(IsValid(c));
    // 半径乘 2 得到直径，再乘 π 得到周长。
    return 2 * kPi * c.radius;
}

/// @brief 判断点是否在圆内。
/// @param c 指定圆心和半径的圆
/// @param p 要检查的点
/// @return 点在圆内或圆周上时返回 true。负半径返回 false。
inline bool Contains(const Circle& c, Point p) { return IsInRange(c.center, p, c.radius); }

/// @brief 判断两个实心圆是否相交。
/// @param a 第一个圆
/// @param b 第二个圆
/// @return 相切、部分重叠或一个圆完全包含另一个圆时返回 true。
inline bool Intersects(const Circle& a, const Circle& b)
{
    // 两个圆心之间的距离只要不超过半径之和，就至少有一个公共点。
    return IsValid(a) && IsValid(b) && IsInRange(a.center, b.center, a.radius + b.radius);
}

/// @brief 判断实心圆与线段是否有公共点。
/// @param c 指定圆心和半径的圆
/// @param s 要检查的线段，只考虑两个端点之间的部分
/// @return 线段穿过圆、接触圆周或完全在圆内时返回 true。半径为负时返回 false。
inline bool Intersects(const Circle& c, const Segment& s)
{
    // 先找线段上离圆心最近的点。垂足在线段外时，最近点是其中一个端点。
    const Point nearest = ClosestPoint(s, c.center);
    // 如果连最近点都在圆外，整条线段就与圆分离。
    return Contains(c, nearest);
}

/// @brief 判断线段与实心圆是否相交，支持先传线段。
/// @param s 要检查的线段
/// @param c 指定圆心和半径的圆
/// @return 与 Intersects(c, s) 相同，接触圆周也返回 true。
inline bool Intersects(const Segment& s, const Circle& c) { return Intersects(c, s); }

/// @brief 判断圆与矩形是否相交。
/// @param c 要检查的圆
/// @param r 要检查的矩形
/// @return 两者有公共点时返回 true，包括只碰到一条边或一个角。
inline bool Intersects(const Circle& c, const Rectangle& r)
{
    // 先找矩形中最靠近圆心的位置。连这个点都在圆外时，整个矩形都在圆外。
    return IsValid(r) && Contains(c, ClosestPoint(r, c.center));
}

/// @brief 判断矩形与圆是否相交，支持先传矩形。
/// @param r 要检查的矩形
/// @param c 要检查的圆
/// @return 与 Intersects(c, r) 相同，接触边界也返回 true。
inline bool Intersects(const Rectangle& r, const Circle& c) { return Intersects(c, r); }

/// @brief 求能包住整个圆的最小轴对齐矩形。
/// @param c 需要包围的圆
/// @return 中心与圆心重合、边长等于直径的正方形。
/// @throws std::invalid_argument 半径为负。
inline Rectangle BoundingRect(const Circle& c)
{
    geometry_detail::require(IsValid(c));
    // 从圆心向左、向下各移一个半径得到左下角。正方形边长等于圆的直径。
    return {c.center - Point{c.radius, c.radius}, 2 * c.radius, 2 * c.radius};
}

/// @brief 在圆内按面积均匀随机选一个点。
/// @param c 取点范围，由圆心和半径确定
/// @param[in,out] gen 调用方提供的随机数引擎，每次取点会更新它的状态
/// @return 随机点的坐标。半径为 0 时返回圆心。
/// @throws std::invalid_argument 半径为负。
template<typename Generator>
inline Point RandomPoint(const Circle& c, Generator& gen)
{
    geometry_detail::require(IsValid(c));
    std::uniform_real_distribution<double> unit(0, 1);
    // 先随机选方向，一整圈是 2π 弧度。
    const double angle = 2 * kPi * unit(gen);
    // 半径减半，面积就只剩 1/4。要让点按面积均匀分布，只有约 1/4 的点应该落在半径一半以内。
    // 因此先随机选一个面积比例，再开平方得到距离比例。例如面积占 1/4 时，离圆心的距离是半径的 1/2。
    return Move(c.center, angle, c.radius * std::sqrt(unit(gen)));
}

/// @brief 在圆周上按弧长均匀随机取点。
/// @param c 指定圆心和半径的圆
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 到圆心的距离等于半径的点。半径为 0 时返回圆心。
/// @throws std::invalid_argument 半径为负。
template<typename Generator>
inline Point RandomBoundaryPoint(const Circle& c, Generator& gen)
{
    geometry_detail::require(IsValid(c));
    // 半径固定时，等大的圆心角对应等长的圆弧，只需在一整圈里均匀选方向。
    const double angle = std::uniform_real_distribution<double>(0, 2 * kPi)(gen);
    return Move(c.center, angle, c.radius);
}
}

#endif
