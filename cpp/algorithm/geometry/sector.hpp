#ifndef SU_GEOMETRY_SECTOR_HPP
#define SU_GEOMETRY_SECTOR_HPP

#include "circle.hpp"

namespace su
{
/// @brief 检查扇形参数是否有效。
/// @param s 要检查的扇形
/// @return 坐标和角度均为有限数，半径和张角均为有限的非负数时返回 true。
inline bool IsValid(const Sector& s)
{
    // 朝向可以顺时针旋转，允许为负。张角表示覆盖范围，不能为负。
    return std::isfinite(s.center.x) && std::isfinite(s.center.y)
        && std::isfinite(s.direction) && std::isfinite(s.radius) && s.radius >= 0
        && std::isfinite(s.opening) && s.opening >= 0;
}

namespace geometry_detail
{
/// @brief 只检查方向是否落在扇形两条边之间，供点判断和包围矩形计算共用。
/// @param direction 扇形中线的方向，已换算到 [-π, π] 弧度
/// @param opening 扇形的总张角，单位为弧度
/// @param angle 待检查的方向，单位为弧度
/// @return 待检查方向在扇形内或正好沿着一条边时返回 true。
inline bool in_sector_angle(double direction, double opening, double angle)
{
    // 取最短角度差。例如 179° 和 -179° 只相差 2°。
    const double delta = std::remainder(angle - direction, 2 * kPi);
    // 总张角 90° 时左右各允许偏离 45°。给角度相减和 atan2 的舍入误差留一点余量。
    return std::abs(delta) <= opening / 2 + 8 * std::numeric_limits<double>::epsilon();
}
}

/// @brief 判断一个点是否在扇形内。
/// @param s 扇形，direction 指向中线，opening 是两侧合计的张角
/// @param p 要检查的目标点
/// @return 点在内部、圆弧、两条直边或顶点上时返回 true。扇形无效时返回 false。
inline bool Contains(const Sector& s, Point p)
{
    // 先检查距离。超过半径时，即使方向正确也在扇形外。
    if (!IsValid(s) || !IsInRange(s.center, p, s.radius))
        return false;
    // 整圆覆盖所有方向。顶点没有唯一的方向，但属于每个有效扇形。
    if (s.opening >= 2 * kPi || geometry_detail::same(s.center, p))
        return true;

    // 先去掉朝向中多转的整圈，使方向判断和随机取点使用同一个角度。
    const double direction = std::remainder(s.direction, 2 * kPi);
    double edge = direction;
    if (s.opening > 0)
    {
        const double angle = GetAngle(s.center, p);
        if (geometry_detail::in_sector_angle(direction, s.opening, angle))
            return true;
        // 方向角略微越界时，按最短角度差的正负找到离目标更近的那条直边。
        const double delta = std::remainder(angle - direction, 2 * kPi);
        edge += std::copysign(s.opening / 2, delta);
    }

    // 点越靠近顶点，坐标舍入对方向角的影响越大。用垂直距离复核边界，张角为 0 时也用此方法。
    const Point axis{std::cos(edge), std::sin(edge)};
    const Point offset = p - s.center;
    // 点积为负表示目标位于直边的反向延长线上。
    if (Dot(offset, axis) < 0)
        return false;
    // axis 长度为 1，叉积的绝对值就是垂直距离。按坐标大小给舍入误差留出余量。
    const double scale = std::abs(p.x * axis.y) + std::abs(p.y * axis.x)
                       + std::abs(offset.x) + std::abs(offset.y);
    return std::abs(Cross(offset, axis)) <= 4 * std::numeric_limits<double>::epsilon() * scale;
}

/// @brief 判断目标点是否在扇形范围内。
/// @param c 用圆心指定扇形顶点，用半径指定最远距离
/// @param direction 扇形正对的方向，单位为弧度。0 向右，π/2 向上
/// @param opening 从一侧边界到另一侧边界的总角度，单位为弧度，左右各占一半
/// @param p 要检查的目标点
/// @return 点在扇形内部或边界上时返回 true。负张角或负半径返回 false。
/// @note 例如朝正上方、总张角 90° 的扇形，可调用 IsInSector(c, kPi / 2, kPi / 2, p)。
inline bool IsInSector(const Circle& c, double direction, double opening, Point p)
{
    // 保留原来的调用方式，两种接口共用同一套距离和角度判断。
    return Contains(Sector{c.center, c.radius, direction, opening}, p);
}

/// @brief 计算扇形外侧圆弧的长度，不包括两条直边。
/// @param s 要计算的扇形
/// @return 弧长，张角达到或超过一整圈时返回圆的周长。
/// @throws std::invalid_argument 扇形参数无效。
inline double ArcLength(const Sector& s)
{
    geometry_detail::require(IsValid(s));
    // 弧长等于半径乘以弧度数。超过一圈的部分已经覆盖过，只计算一次。
    return s.radius * std::min(s.opening, 2 * kPi);
}

/// @brief 计算扇形覆盖的面积。
/// @param s 要计算的扇形
/// @return 面积，单位为坐标单位的平方。张角为 0 时面积为 0。
/// @throws std::invalid_argument 扇形参数无效。
inline double Area(const Sector& s)
{
    // 扇形面积等于弧长乘以半径再除以 2。例如张角为 π 时得到半个圆的面积。
    return ArcLength(s) * (s.radius / 2);
}

/// @brief 计算沿扇形边界走一圈的距离。
/// @param s 要计算的扇形
/// @return 一般为弧长加两条半径。张角为 0 时沿线段往返，整圆只计圆周。
/// @throws std::invalid_argument 扇形参数无效。
inline double Perimeter(const Sector& s)
{
    const double arc = ArcLength(s);
    // 覆盖整个圆后，两条半径已经不在外边界上。
    return s.opening >= 2 * kPi ? arc : arc + 2 * s.radius;
}

/// @brief 求能包住整个扇形、四条边平行于坐标轴的最小矩形。
/// @param s 要包围的扇形
/// @return 矩形的左下角坐标、宽度和高度。
/// @throws std::invalid_argument 扇形参数无效。
inline Rectangle BoundingRect(const Sector& s)
{
    geometry_detail::require(IsValid(s));
    if (s.opening >= 2 * kPi)
        return BoundingRect(Circle{s.center, s.radius});

    // 两条直边最远只能延伸到各自的端点，先用顶点和两个弧端点确定初始范围。
    const double direction = std::remainder(s.direction, 2 * kPi);
    const Point a = Move(s.center, direction - s.opening / 2, s.radius);
    const Point b = Move(s.center, direction + s.opening / 2, s.radius);
    double left = std::min({s.center.x, a.x, b.x});
    double right = std::max({s.center.x, a.x, b.x});
    double bottom = std::min({s.center.y, a.y, b.y});
    double top = std::max({s.center.y, a.y, b.y});

    // 圆弧中间可能比两个端点伸得更远。例如朝右的半圆，最右点在弧的正中间。
    // 只有正右、正左、正上、正下四个方向可能产生新的极值，逐一检查它们是否在圆弧上。
    using geometry_detail::in_sector_angle;
    if (in_sector_angle(direction, s.opening, 0))        right = s.center.x + s.radius;
    if (in_sector_angle(direction, s.opening, kPi))      left = s.center.x - s.radius;
    if (in_sector_angle(direction, s.opening, kPi / 2))  top = s.center.y + s.radius;
    if (in_sector_angle(direction, s.opening, -kPi / 2)) bottom = s.center.y - s.radius;
    return {{left, bottom}, right - left, top - bottom};
}

/// @brief 在扇形内按面积均匀随机选一个点。
/// @param s 指定顶点、半径、朝向和总张角的扇形
/// @param[in,out] gen 调用方提供的随机数引擎，取点时会更新它的状态
/// @return 随机点的坐标。半径为 0 时返回顶点，张角为 0 时沿线段均匀取点。
/// @throws std::invalid_argument 扇形参数无效。
template<typename Generator>
inline Point RandomPoint(const Sector& s, Generator& gen)
{
    geometry_detail::require(IsValid(s));
    if (s.opening >= 2 * kPi)
        return RandomPoint(Circle{s.center, s.radius}, gen);

    std::uniform_real_distribution<double> unit(0, 1);
    const double direction = std::remainder(s.direction, 2 * kPi);
    // 张角为 0 时只剩一条线段，直接按长度比例取点。
    if (s.opening == 0)
        return Move(s.center, direction, s.radius * unit(gen));

    // 在中线左右各半个张角的范围内均匀选方向。
    const double angle = direction + (unit(gen) - 0.5) * s.opening;
    // 离顶点越远，同样宽的圆环面积越大。对随机比例开平方，避免点过于集中在顶点附近。
    return Move(s.center, angle, s.radius * std::sqrt(unit(gen)));
}

/// @brief 在扇形的两条直边和外侧圆弧上按长度均匀取点。
/// @param s 指定顶点、半径、朝向和总张角的扇形
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 边界上的点。整圆只在圆周上取点，张角为 0 时在线段上取点。
/// @throws std::invalid_argument 扇形参数无效。
template<typename Generator>
inline Point RandomBoundaryPoint(const Sector& s, Generator& gen)
{
    geometry_detail::require(IsValid(s));
    if (s.opening >= 2 * kPi)
        return RandomBoundaryPoint(Circle{s.center, s.radius}, gen);
    if (s.radius == 0 || s.opening == 0)
        return RandomPoint(s, gen);

    // 以半径为长度单位。两条直边各长 1，圆弧长 opening，三段被选中的概率与各自长度成正比。
    const double d = std::uniform_real_distribution<double>(0, 2 + s.opening)(gen);
    const double direction = std::remainder(s.direction, 2 * kPi);
    const double start = direction - s.opening / 2;
    if (d < 1)
        return Move(s.center, start, s.radius * d);
    if (d < 2)
        return Move(s.center, direction + s.opening / 2, s.radius * (d - 1));
    // 扣除两条直边后，剩下的数值正好是从圆弧起点转过的弧度数。
    return Move(s.center, start + (d - 2), s.radius);
}
}

#endif
