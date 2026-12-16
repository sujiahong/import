#ifndef SU_STRUCT_DEFINE_H
#define SU_STRUCT_DEFINE_H

#include <vector>

namespace su
{
// Point 表示平面上的位置，也可以表示横向和纵向的移动距离。
struct Point
{
    double x; // 横坐标，向右增大
    double y; // 纵坐标，向上增大

    /// @brief 创建一个位于原点 (0, 0) 的点。
    constexpr Point() : x(0), y(0) {}

    /// @brief 按坐标创建一个点。例如 Point{1.5, 2.5}。
    /// @param x 横坐标
    /// @param y 纵坐标
    constexpr Point(double x, double y) : x(x), y(y) {}
};

// 包含两个端点的有限线段。交换起点和终点只改变方向，端点重合时长度为 0。
struct Segment
{
    Point start; // 线段起点
    Point end;   // 线段终点
};

// 矩形的上下边水平，左右边竖直。
struct Rectangle
{
    Point origin;
    double width;
    double height;

    /// @brief 创建左下角为 (0, 0)、宽高均为 0 的矩形。
    constexpr Rectangle() : origin(), width(0), height(0) {}

    /// @brief 根据左下角和尺寸创建矩形。例如 Rectangle{{1, 2}, 4, 3} 的右上角是 (5, 5)。
    /// @param origin 左下角的坐标
    /// @param width 从左下角向右延伸的距离，应大于或等于 0
    /// @param height 从左下角向上延伸的距离，应大于或等于 0
    constexpr Rectangle(Point origin, double width, double height)
        : origin(origin), width(width), height(height) {}
};

// 表示包含内部和圆周的圆形区域。center 是圆心，radius 是半径。
struct Circle
{
    Point center;
    double radius;

    /// @brief 创建圆心为 (0, 0)、半径为 0 的圆。
    constexpr Circle() : center(), radius(0) {}

    /// @brief 根据圆心和半径创建圆。例如 Circle{{1, 2}, 3} 的直径为 6。
    /// @param center 圆心坐标
    /// @param radius 从圆心到圆周的距离，应大于或等于 0
    constexpr Circle(Point center, double radius) : center(center), radius(radius) {}
};

// 扇形由圆心、半径、朝向和总张角确定。角度用弧度表示，逆时针为正。
struct Sector
{
    Point center;     // 扇形顶点，也是圆弧所在圆的圆心
    double radius;    // 从顶点到圆弧的距离
    double direction; // 扇形中线的朝向，0 向右，π/2 向上
    double opening;   // 两条边之间的总张角，中线两侧各占一半

    /// @brief 创建位于原点、半径和张角都为 0 的扇形。
    constexpr Sector() : center(), radius(0), direction(0), opening(0) {}

    /// @brief 创建扇形。例如 Sector{{1, 2}, 10, 0, kPi / 2} 朝右，上下各覆盖 45°。
    /// @param center 扇形顶点坐标
    /// @param radius 覆盖的最远距离，不能为负
    /// @param direction 中线朝向，单位为弧度，可以为负
    /// @param opening 总张角，单位为弧度。0 表示一条线段，达到或超过 2π 时覆盖整个圆
    constexpr Sector(Point center, double radius, double direction, double opening)
        : center(center), radius(radius), direction(direction), opening(opening) {}
};

// 按 a -> b -> c -> a 连接。交换任意两个顶点会反转有效三角形的绕行方向。
struct Triangle
{
    Point a;
    Point b;
    Point c;
};

// 单条闭合边界，顶点沿边界顺序排列，支持顺时针和逆时针。最后一条边自动连接回起点。
// 例如 Polygon{{{0, 0}, {2, 0}, {2, 1}, {0, 1}}} 表示宽 2、高 1 的矩形。
// 允许在末尾重复一次首点。凹多边形也可使用，带孔区域需另行表示。
struct Polygon
{
    std::vector<Point> point_vec;
};

// 多次在同一个多边形内取点时，用 PolygonSampler 保存一次剖分的结果。
// 使用时包含 algorithm/geometry/polygon.hpp。原多边形的顶点改变后，需重新创建采样器。
class PolygonSampler
{
public:
    /// @brief 把多边形拆成互不重叠的三角形，供 RandomPoint 重复使用。
    /// @param poly 顶点按边界顺序排列的简单多边形，可以是凹形或凸形
    /// @throws std::invalid_argument 多边形无效或无法完成剖分。
    explicit PolygonSampler(const Polygon& poly);

private:
    std::vector<Triangle> triangles_;      // 保存顶点坐标，不依赖原多边形的生命周期
    std::vector<double> cumulative_areas_; // 第 i 项是从第 0 个到第 i 个三角形的面积之和

    template<typename Generator>
    friend Point RandomPoint(const PolygonSampler& sampler, Generator& gen);
};
}

#endif
