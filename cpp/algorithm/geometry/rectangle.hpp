#ifndef SU_GEOMETRY_RECTANGLE_HPP
#define SU_GEOMETRY_RECTANGLE_HPP

#include "segment.hpp"
#include <random>
#include <vector>

namespace su
{
/// @brief 检查矩形的尺寸是否有效。
/// @param r 要检查的矩形
/// @return 宽、高都大于或等于 0 时返回 true。
inline bool IsValid(const Rectangle& r) { return r.width >= 0 && r.height >= 0; }

/// @brief 计算矩形面积。
/// @param r 要计算的矩形
/// @return 宽乘以高，单位为坐标单位的平方。
/// @throws std::invalid_argument 矩形的宽或高为负。
inline double Area(const Rectangle& r)
{
    geometry_detail::require(IsValid(r));
    // 宽或高为 0 时，乘积自然为 0。
    return r.width * r.height;
}

/// @brief 计算矩形周长。
/// @param r 要计算的矩形
/// @return 四条边的总长度。宽为 0 时仍计入两条高。
/// @throws std::invalid_argument 矩形的宽或高为负。
inline double Perimeter(const Rectangle& r)
{
    geometry_detail::require(IsValid(r));
    // 两条横边各长 width，两条竖边各长 height。
    return 2 * (r.width + r.height);
}

/// @brief 求矩形的中心点。
/// @param r 矩形，origin 表示左下角
/// @return 两条对角线的交点坐标。
/// @throws std::invalid_argument 矩形的宽或高为负。
inline Point Center(const Rectangle& r)
{
    geometry_detail::require(IsValid(r));
    // 从左下角向右走半个宽度，再向上走半个高度。
    return r.origin + Point{r.width / 2, r.height / 2};
}

/// @brief 在矩形覆盖的区域内，找到离 p 最近的点。
/// @param r 目标矩形
/// @param p 待查询的点
/// @return p 在矩形内时返回 p 自身，在外部时返回边上或角上的最近点。
/// @throws std::invalid_argument 矩形的宽或高为负。
inline Point ClosestPoint(const Rectangle& r, Point p)
{
    geometry_detail::require(IsValid(r));
    // 只调整越界的坐标。例如点在矩形右侧且高度合适，只把 x 改成右边界。
    return {geometry_detail::clamp(p.x, r.origin.x, r.origin.x + r.width),
            geometry_detail::clamp(p.y, r.origin.y, r.origin.y + r.height)};
}

/// @brief 判断一个点是否在矩形内。
/// @param r 要检查的矩形
/// @param p 待判断的点
/// @return 点在内部、边上或角上时返回 true。矩形尺寸无效时返回 false。
inline bool Contains(const Rectangle& r, Point p)
{
    using geometry_detail::leq;
    // 以左下角为起点，向右加宽度得到右边界，向上加高度得到上边界。两轴都在范围内才算包含。
    return IsValid(r) && leq(r.origin.x, p.x) && leq(p.x, r.origin.x + r.width)
                      && leq(r.origin.y, p.y) && leq(p.y, r.origin.y + r.height);
}

/// @brief 求两个矩形共同覆盖的区域。
/// @param a 第一个矩形
/// @param b 第二个矩形
/// @param[out] result 接收交集矩形。只接触一条边时宽或高为 0，只接触一个角时宽高都为 0
/// @return 有公共点返回 true。分离或尺寸无效时返回 false，result 保持原值。
inline bool Intersection(const Rectangle& a, const Rectangle& b, Rectangle& result)
{
    // 任一矩形尺寸无效时，无法计算交集。
    if (!IsValid(a) || !IsValid(b))
        return false;
    // 公共区域的左下角取两条左边中靠右的一条、两条底边中靠上的一条。
    const double left = std::max(a.origin.x, b.origin.x);
    const double bottom = std::max(a.origin.y, b.origin.y);
    // 右上角反过来取较小的右边界和上边界。
    const double right = std::min(a.origin.x + a.width, b.origin.x + b.width);
    const double top = std::min(a.origin.y + a.height, b.origin.y + b.height);
    // 任一方向没有重叠就返回 false。边界刚好相等时仍有公共点。
    if (!geometry_detail::leq(left, right) || !geometry_detail::leq(bottom, top))
        return false;
    // 相贴时小数运算可能得到极小的负宽度或负高度，将它修正为 0。
    result = {{left, bottom}, std::max(0.0, right - left), std::max(0.0, top - bottom)};
    return true;
}

/// @brief 判断两个矩形是否相交。
/// @param a 第一个矩形
/// @param b 第二个矩形
/// @return 有重叠、贴边或角相接时都返回 true。需要交集尺寸时调用 Intersection。
inline bool Intersects(const Rectangle& a, const Rectangle& b)
{
    // 复用交集计算，不向调用方输出矩形。
    Rectangle result;
    return Intersection(a, b, result);
}

/// @brief 求能包住所有点、四条边平行于坐标轴的最小矩形。
/// @param points 要包住的点，可以按任意顺序传入
/// @return 包围矩形。只有一个点时，宽和高都为 0。
/// @throws std::invalid_argument 点集为空。
inline Rectangle BoundingRect(const std::vector<Point>& points)
{
    // 空点集没有可以确定矩形边界的坐标。
    geometry_detail::require(!points.empty());
    // 从第一个点开始记录最小值和最大值，即使所有坐标都是负数也能正确计算。
    Point low = points.front(), high = low;
    for (Point p : points)
    {
        // low 记录最左和最下的位置，high 记录最右和最上的位置。
        low.x = std::min(low.x, p.x);
        low.y = std::min(low.y, p.y);
        high.x = std::max(high.x, p.x);
        high.y = std::max(high.y, p.y);
    }
    // 用右上角减去左下角，得到宽度和高度。
    return {low, high.x - low.x, high.y - low.y};
}

/// @brief 把两个矩形合并成一个能包住它们的最小轴对齐矩形。
/// @param a 第一个矩形
/// @param b 第二个矩形
/// @return 覆盖两个矩形及其中间空隙的矩形。
/// @throws std::invalid_argument 任一矩形的宽或高为负。
inline Rectangle BoundingRect(const Rectangle& a, const Rectangle& b)
{
    geometry_detail::require(IsValid(a) && IsValid(b));
    // 合并时取最靠左和最靠下的坐标，作为新矩形的左下角。
    const Point origin{std::min(a.origin.x, b.origin.x), std::min(a.origin.y, b.origin.y)};
    // 找最远的右边界和上边界，减去新原点得到合并后的宽高。
    return {origin, std::max(a.origin.x + a.width, b.origin.x + b.width) - origin.x,
                    std::max(a.origin.y + a.height, b.origin.y + b.height) - origin.y};
}

/// @brief 在矩形内均匀随机选一个点。
/// @param r 取点范围，宽或高为 0 时对应坐标固定
/// @param[in,out] gen 调用方提供的随机数引擎，每次取点会更新它的状态
/// @return 随机点的坐标。
/// @throws std::invalid_argument 矩形的宽或高为负。
/// @note 要复现取点顺序，可在循环外创建 std::mt19937 gen(42)，循环内调用 RandomPoint(r, gen)。
template<typename Generator>
inline Point RandomPoint(const Rectangle& r, Generator& gen)
{
    geometry_detail::require(IsValid(r));
    // 分别随机选取宽度和高度的比例，再从左下角出发加上这两个方向的偏移。
    std::uniform_real_distribution<double> unit(0, 1);
    return r.origin + Point{unit(gen) * r.width, unit(gen) * r.height};
}

/// @brief 在矩形的四条边上按长度均匀随机取点。
/// @param r 目标矩形，origin 是左下角
/// @param[in,out] gen 调用方提供的随机数引擎，取点时更新其状态
/// @return 边界上的点。宽或高为 0 时在线段上取点，两者都为 0 时返回左下角。
/// @throws std::invalid_argument 宽、高为负或周长超出可表示范围。
template<typename Generator>
inline Point RandomBoundaryPoint(const Rectangle& r, Generator& gen)
{
    // 宽或高为 0 时，整个矩形都在边界上。
    if (r.width == 0 || r.height == 0)
        return RandomPoint(r, gen);
    const double perimeter = Perimeter(r);
    const Point a = r.origin, c = a + Point{r.width, r.height};
    // 从左下角出发，依次经过右下角、右上角和左上角。
    const Point corners[] = {a, {c.x, a.y}, c, {a.x, c.y}};
    return geometry_detail::random_edge_point(corners, 4, perimeter, gen);
}
}

#endif
