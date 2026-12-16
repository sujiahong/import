#ifndef SU_GEOMETRY_POINT_HPP
#define SU_GEOMETRY_POINT_HPP

#include "../../data_structure/struct_define.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>

namespace su
{
// 坐标向右为 x 正方向，向上为 y 正方向。角度用弧度，逆时针为正。
// 传入的坐标和尺寸应为有限数值，所有距离都使用同一单位。
// kPi 表示圆周率。角度换算示例：90 度 = 90 * kPi / 180 弧度。
constexpr double kPi = 3.14159265358979323846;

// 点和向量

/// @brief 判断两个数是否足够接近。
/// @param a 要比较的第一个数
/// @param b 要比较的第二个数
/// @param epsilon 允许的最大差值，默认 1e-9，应大于或等于 0
/// @return 两数之差的绝对值不超过 epsilon 时返回 true。
inline bool AlmostEqual(double a, double b, double epsilon = 1e-9)
{
    // 只关心相差多少，交换 a、b 不会改变结果。
    return std::abs(a - b) <= epsilon;
}

/// @brief 将一个点按给定的位移平移。
/// @param a 原来的位置
/// @param b 横向和纵向分别移动的距离
/// @return 移动后的坐标。例如 (1, 2) 加 (3, -1) 得到 (4, 1)。
inline Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }

/// @brief 计算从一个点到另一个点要移动多少。
/// @param a 终点
/// @param b 起点
/// @return 从 b 到 a 的位移。例如 (4, 1) 减 (1, 2) 得到 (3, -1)。
inline Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }

/// @brief 按同一倍数缩放向量的两个分量。
/// @param p 要缩放的向量
/// @param scale 缩放倍数，负数会反转方向
/// @return 缩放后的向量。
inline Point operator*(Point p, double scale) { return {p.x * scale, p.y * scale}; }

/// @brief 计算两个向量的点积，可用来判断它们是否垂直。
/// @param a 第一个向量
/// @param b 第二个向量
/// @return 对两个非零向量，正数表示夹角小于 90°，零表示垂直，负数表示夹角大于 90°。
inline double Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }

/// @brief 计算二维叉积，判断从一个方向转向另一个方向时往哪边转。
/// @param a 起始向量
/// @param b 目标向量
/// @return 正数表示左转，负数表示右转，零表示两个向量平行或其中有零向量。
inline double Cross(Point a, Point b) { return a.x * b.y - a.y * b.x; }

/// @brief 判断点 c 在从 a 指向 b 的直线哪一侧。
/// @param a 起点
/// @param b 终点
/// @param c 要判断的点
/// @return 正数表示左侧，负数表示右侧，零表示三点共线。绝对值是三角形面积的两倍。
inline double Cross(Point a, Point b, Point c) { return Cross(b - a, c - a); }

/// @brief 计算两点距离的平方，适合只需比较远近的场景。
/// @param a 第一个点
/// @param b 第二个点
/// @return 距离的平方。例如 (0, 0) 到 (3, 4) 的距离为 5，这里返回 25。
inline double DistanceSquared(Point a, Point b) { return Dot(b - a, b - a); }

/// @brief 计算两点之间的直线距离。
/// @param a 第一个点
/// @param b 第二个点
/// @return 与坐标使用相同单位的距离。例如 (0, 0) 到 (3, 4) 返回 5。
inline double Distance(Point a, Point b) { return std::hypot(b.x - a.x, b.y - a.y); }

/// @brief 求两点连线的中点。
/// @param a 第一个端点
/// @param b 第二个端点
/// @return 中点坐标。例如 (0, 0) 和 (3, 5) 的中点为 (1.5, 2.5)。
inline Point MidPoint(Point a, Point b) { return a * 0.5 + b * 0.5; }

namespace geometry_detail
{
/// @brief 判断沿 a、b、c 依次行走时，在 b 处的转向。
/// @param a 上一个点
/// @param b 当前点
/// @param c 下一个点
/// @return 左转返回 1，右转返回 -1，在浮点误差范围内共线返回 0。
inline int orientation(Point a, Point b, Point c)
{
    // u 表示从 a 到 b 的方向。v、w 分别记录从两个端点到 c 的位移。
    const Point u = b - a, v = c - a, w = c - b;
    // 取两端估算值中较大的一个，防止 c 靠近某个端点时把误差估得太小。
    const double scale = std::max(std::abs(u.x * v.y) + std::abs(u.y * v.x),
                                  std::abs(u.x * w.y) + std::abs(u.y * w.x));
    // 坐标越大，乘法产生的舍入误差也可能越大，因此按本次运算的量级调整容差。
    const double tolerance = 8 * std::numeric_limits<double>::epsilon() * scale;
    const double cross = Cross(u, v);
    // 叉积超过正阈值时返回 1，低于负阈值时返回 -1，落在两者之间时按共线处理。
    return (cross > tolerance) - (cross < -tolerance);
}

/// @brief 检查两个点的坐标是否完全相同。
/// @param a 第一个点
/// @param b 第二个点
/// @return x 和 y 都相等时返回 true，不使用近似比较。
inline bool same(Point a, Point b) { return a.x == b.x && a.y == b.y; }

/// @brief 把一个数限制在指定范围内。
/// @param value 输入值
/// @param low 允许的最小值
/// @param high 允许的最大值，须大于或等于 low
/// @return 范围内返回原值，越界时返回离它最近的边界值。
inline double clamp(double value, double low, double high)
{
    // 先把大于 high 的值压到上限，再把小于 low 的值提到下限。
    return std::max(low, std::min(value, high));
}

/// @brief 判断 a 是否小于或近似等于 b，允许计算时产生的微小舍入误差。
/// @param a 待检查的数
/// @param b 上限
/// @return a 未超过上限或只超出舍入容差时返回 true。
inline bool leq(double a, double b)
{
    if (a <= b)
        return true;
    // a 略大于 b 时再考虑误差。例如矩形右边界 0.1 + 0.7 可能略小于 0.8。
    const double scale = std::max(std::abs(a), std::abs(b));
    return std::isfinite(scale) && a - b <= 8 * std::numeric_limits<double>::epsilon() * scale;
}

/// @brief 检查计算所需的条件是否成立。
/// @param condition 必须满足的条件，例如半径不能为负
/// @throws std::invalid_argument 条件为 false 时抛出异常。
inline void require(bool condition)
{
    if (!condition)
        throw std::invalid_argument("Invalid geometry or undefined result");
}
}

// 方向、旋转和移动

/// @brief 求从起点指向终点的单位方向向量。
/// @param from 起点坐标
/// @param to 目标坐标
/// @return 表示方向的向量，长度为 1。两点重合时返回 (0, 0)。
inline Point GetDirection(Point from, Point to)
{
    const double d = Distance(from, to);
    // 起点和终点重合时没有方向，提前返回也避免下面除以 0。
    if (d == 0)
        return {};
    // 横向、纵向位移分别除以总距离。例如位移 (3, 4) 除以 5，得到方向 (0.6, 0.8)。
    return {(to.x - from.x) / d, (to.y - from.y) / d};
}

/// @brief 计算从起点看向目标时的方向角。
/// @param from 观察点
/// @param to 目标点
/// @return 弧度值，范围为 [-π, π]。向右为 0，向上为 π/2，两点重合时返回 0。
inline double GetAngle(Point from, Point to)
{
    // atan2 先接收纵向位移，再接收横向位移。即使目标在正上方，也不需要除以横向位移。
    return geometry_detail::same(from, to) ? 0 : std::atan2(to.y - from.y, to.x - from.x);
}

/// @brief 计算两个方向之间较小的夹角，不区分左右转。
/// @param u 第一个非零方向向量
/// @param v 第二个非零方向向量
/// @return 弧度值，范围为 [0, π]。垂直时返回 π/2，反向时返回 π。
/// @throws std::invalid_argument 任一向量为 (0, 0) 时无法确定方向。
inline double AngleBetween(Point u, Point v)
{
    // 零向量没有方向，不能用来求夹角。
    geometry_detail::require(!geometry_detail::same(u, {}) && !geometry_detail::same(v, {}));
    // 叉积取绝对值后不区分左右转，点积的正负用来区分锐角和钝角。
    return std::atan2(std::abs(Cross(u, v)), Dot(u, v));
}

/// @brief 让一个点绕指定中心旋转。
/// @param p 要旋转的点
/// @param center 旋转中心
/// @param radians 旋转角度，单位为弧度。正值逆时针，负值顺时针
/// @return 旋转后的坐标。例如 (4, 2) 绕 (2, 2) 旋转 π/2 后得到 (2, 4)。
inline Point Rotate(Point p, Point center, double radians)
{
    // 先把旋转中心当作原点，得到 p 相对中心的位置。
    const Point v = p - center;
    const double c = std::cos(radians), s = std::sin(radians);
    // 先旋转相对位置，再加回 center，得到原坐标系中的新位置。
    return center + Point{c * v.x - s * v.y, s * v.x + c * v.y};
}

/// @brief 从当前位置沿指定方向移动一段距离。
/// @param p 出发点
/// @param radians 移动方向，单位为弧度。0 向右，π/2 向上
/// @param distance 移动距离。负值表示反向移动
/// @return 移动后的坐标。
inline Point Move(Point p, double radians, double distance)
{
    // cos 给出向右的分量，sin 给出向上的分量，各自乘以移动距离后加到起点。
    return p + Point{std::cos(radians), std::sin(radians)} * distance;
}

/// @brief 从起点朝目标走一步，最多走到目标点。
/// @param from 当前位置
/// @param to 目标位置
/// @param step 这一步最多移动的距离，单位与坐标相同
/// @return 移动后的坐标。剩余距离不超过 step 时返回 to。
/// @throws std::invalid_argument step 不能为负。
inline Point MoveTowards(Point from, Point to, double step)
{
    geometry_detail::require(step >= 0);
    const double d = Distance(from, to);
    // 剩余距离不超过步长时直接停在目标点，避免走过头。起点和目标重合时也不会除以 0。
    // 否则按 step / d 缩放剩余位移。例如还差 8 米，这一步走 2 米，就走完剩余距离的 1/4。
    return d <= step ? to : from + (to - from) * (step / d);
}

/// @brief 判断目标是否在指定距离内。
/// @param a 检测范围的中心点
/// @param b 要检查的目标点
/// @param radius 最大允许距离，包含这个距离本身
/// @return 两点距离不超过 radius 时返回 true。负半径返回 false。
inline bool IsInRange(Point a, Point b, double radius)
{
    // 先排除负半径，因为平方以后正负号会丢失。
    if (radius < 0)
        return false;
    // 通常比较距离平方和半径平方就够了，可以省去开方。
    const double r2 = radius * radius;
    const double d2 = DistanceSquared(a, b);
    // 当平方过大、过小或半径为 0 时，改用实际距离，避免平方结果失去区分度。
    if (!std::isnormal(r2) || !std::isfinite(d2))
        return Distance(a, b) <= radius;
    return geometry_detail::leq(d2, r2);
}

/// @brief 使用函数自带的随机数引擎，在图形内均匀随机选一个点。
/// @param shape 线段、矩形、圆、扇形、三角形、多边形，或预先剖分好的 PolygonSampler
/// @return 随机点的坐标。需要固定随机种子时请使用带 gen 参数的重载。
/// @throws std::invalid_argument 图形参数无效。
template<typename Shape>
inline Point RandomPoint(const Shape& shape)
{
    // 每种图形在每个线程里只初始化一次随机数引擎，后续调用接着上一次的状态取数。
    static thread_local std::mt19937 gen(std::random_device{}());
    return RandomPoint(shape, gen);
}

/// @brief 使用函数自带的随机数引擎，在图形边界上按长度均匀取点。
/// @param shape 矩形、圆、扇形、三角形或多边形。传入线段时等概率选择两个端点之一
/// @return 边界上的随机点。需要固定随机种子时请使用带 gen 参数的重载。
/// @throws std::invalid_argument 图形参数无效。
template<typename Shape>
inline Point RandomBoundaryPoint(const Shape& shape)
{
    static thread_local std::mt19937 gen(std::random_device{}());
    return RandomBoundaryPoint(shape, gen);
}
}

#endif
