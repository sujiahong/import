#ifdef NDEBUG
#undef NDEBUG
#endif
#include "algorithm/geometry.hpp"
#include <cassert>
#include <limits>
#include <type_traits>

namespace
{
using namespace su;

static_assert(std::is_same<decltype(Point::x), double>::value, "double coordinate");
static_assert(std::is_same<decltype(Circle::radius), double>::value, "double radius");

void check_point(Point p, Point expected)
{
    assert(AlmostEqual(p.x, expected.x) && AlmostEqual(p.y, expected.y));
}

void check_bounds(Rectangle r, Point origin, double width, double height)
{
    check_point(r.origin, origin);
    assert(AlmostEqual(r.width, width) && AlmostEqual(r.height, height));
}

template<typename F>
void expect_invalid(F f)
{
    try
    {
        f();
        assert(false && "expected std::invalid_argument");
    }
    catch (const std::invalid_argument&) {}
}

void test_points()
{
    const Point a, b{3, 4};
    check_point(a, {0, 0});
    assert(AlmostEqual(0.1 + 0.2, 0.3));
    assert(Distance(a, b) == 5 && DistanceSquared(a, b) == 25);
    assert(IsInRange(a, b, 5) && !IsInRange(a, b, 4.99) && !IsInRange(a, b, -5));
    assert(!IsInRange(a, {1e200, 0}, 1e199) && !IsInRange(a, {1e-200, 0}, 0));
    check_point(MidPoint(a, b), {1.5, 2});
    assert(Dot({1, 2}, {3, 4}) == 11 && Cross({1, 2}, {3, 4}) == -2);
    check_point(GetDirection(a, b), {0.6, 0.8});
    check_point(GetDirection(b, b), {});
    assert(AlmostEqual(GetAngle(a, {0, -1}), -kPi / 2));
    assert(AlmostEqual(AngleBetween({1, 0}, {0, 1}), kPi / 2));
    expect_invalid([] { AngleBetween({}, {1, 0}); });
    check_point(Rotate({4, 2}, {2, 2}, kPi / 2), {2, 4});
    check_point(Move(a, kPi, 2.5), {-2.5, 0});
    check_point(MoveTowards(a, b, 2.5), {1.5, 2});
    check_point(MoveTowards(a, b, 10), b);
    check_point(MoveTowards(b, b, 0), b);
    expect_invalid([&] { MoveTowards(a, b, -1); });
}

void test_segments()
{
    const Segment base{{0, 0}, {4, 0}}, point{{2, 0}, {2, 0}};
    assert(Length(base) == 4 && Length(point) == 0);
    assert(Contains(base, {3, 0}) && !Contains(base, {5, 0}));
    assert(Contains(point, {2, 0}) && !Contains(point, {2, 1}));
    check_point(ClosestPoint(base, {-1, 3}), base.start);
    check_point(ClosestPoint(base, {7, 2}), base.end);
    check_point(ClosestPoint(point, {5, 5}), point.start);
    assert(Distance(base, {3, 2}) == 2 && Distance(Point{3, 2}, base) == 2);

    Segment hit;
    assert(Intersection({{0, 0}, {3, 3}}, {{0, 3}, {3, 0}}, hit));
    check_point(hit.start, {1.5, 1.5});
    check_point(hit.end, hit.start);
    assert(Intersection(base, {{6, 0}, {2, 0}}, hit));
    check_bounds(BoundingRect(hit), {2, 0}, 2, 0);
    assert(!Intersection(base, {{5, 0}, {6, 0}}, hit));
    check_bounds(BoundingRect(hit), {2, 0}, 2, 0);
    assert(Intersects(base, Segment{{4, 0}, {4, 2}}));
    assert(!Intersects(base, Segment{{0, 1}, {4, 1}}));
    assert(Intersects(base, point) && Intersects(point, point));
    assert(!Intersects(point, Segment{{0, 0}, {0, 0}}));

    // 交点靠近第二条线段起点，浮点舍入后仍应判定在两条线段上。
    const Segment a{{-2, -2}, {1, 2}}, b{{0, 1}, {1, -1}};
    assert(Intersection(a, b, hit));
    check_point(hit.start, {0.1, 0.8});
    assert(Contains(a, hit.start) && Contains(b, hit.start));
    assert(Contains(Segment{b.end, b.start}, hit.start));
}

void test_rectangles_and_circles()
{
    const Rectangle r{{-1, 2}, 4, 3};
    assert(Area(r) == 12 && Perimeter(r) == 14);
    check_point(Center(r), {1, 3.5});
    assert(Contains(r, {3, 5}) && !Contains(r, {3.01, 5}));
    Rectangle overlap;
    assert(Intersection(r, {{2, 1}, 4, 2}, overlap));
    check_bounds(overlap, {2, 2}, 1, 1);
    assert(Intersection(r, {{3, 5}, 1, 2}, overlap));
    check_bounds(overlap, {3, 5}, 0, 0);
    assert(!Intersects(r, Rectangle{{4, 1}, 2, 2}));
    assert(Intersects(r, Rectangle{{3, 1}, 2, 2}));
    const Rectangle decimal{{0.1, 0}, 0.7, 1};
    assert(Contains(decimal, {0.8, 0.5}));
    assert(Intersection(decimal, {{0.8, 0}, 2, 1}, overlap));
    check_bounds(overlap, {0.8, 0}, 0, 1);

    const Circle c{{1, 2}, 2};
    assert(AlmostEqual(Area(c), 4 * kPi) && AlmostEqual(Perimeter(c), 4 * kPi));
    assert(Contains(c, {1, 4}) && !Contains(c, {1, 4.01}));
    assert(Intersects(c, Circle{{4, 2}, 1}));
    assert(Intersects(c, Circle{{1, 2}, 0.5}));
    assert(!Intersects(c, Circle{{4.1, 2}, 1}));
    // 圆心 (1, 2)，半径 2。线段只要有一个点在圆内或圆周上就算相交。
    assert(Intersects(c, Segment{{-2, 2}, {4, 2}}));    // 穿过圆心
    assert(Intersects(Segment{{-2, 4}, {4, 4}}, c));    // 与圆相切，先传线段
    assert(Intersects(c, Segment{{0, 2}, {2, 2}}));     // 完全在圆内
    assert(Intersects(c, Segment{{3, 2}, {4, 2}}));     // 只有端点接触圆周
    assert(!Intersects(c, Segment{{4, 2}, {5, 2}}));    // 只有延长线穿过圆
    assert(!Intersects(c, Segment{{-2, 4.1}, {4, 4.1}}));
    assert(Intersects(c, Segment{{1, 2}, {1, 2}}));     // 线段缩成一个点
    assert(!Intersects(Circle{{}, -1}, Segment{{}, {1, 0}}));
    assert(Intersects(c, r) && Intersects(r, c));
    assert(Intersects(r, Circle{{4, 6}, std::sqrt(2.0)}));
    assert(!Intersects(r, Circle{{4, 6}, 1}));
    check_bounds(BoundingRect(c), {-1, 0}, 4, 4);
    check_bounds(BoundingRect(r, BoundingRect(c)), {-1, 0}, 4, 5);
    assert(IsInSector(c, 0, kPi / 2, {2, 3}));
    assert(!IsInSector(c, 0, kPi / 2, {0, 3}));
    assert(IsInSector(c, -kPi, kPi / 2, {0, 2.1}));
    assert(!IsInSector(c, 0, 2 * kPi, {4, 2}));
    assert(Contains(Circle{}, {}) && Contains(Rectangle{}, {}));
    assert(!IsValid(Circle{{}, -1}) && !IsValid(Rectangle{{}, 2, -1}));
    expect_invalid([] { Area(Circle{{}, -1}); });
}

void test_sectors()
{
    // 朝右、上下各 45°。顶点、两条边和圆弧都属于扇形。
    const Sector s{{1, 2}, 4, 0, kPi / 2};
    assert(IsValid(s) && Contains(s, s.center));
    assert(Contains(s, {3, 4}) && Contains(s, {3, 0}) && Contains(s, {5, 2}));
    assert(!Contains(s, {1, 3}) && !Contains(s, {5.01, 2}));
    assert(AlmostEqual(ArcLength(s), 2 * kPi));
    assert(AlmostEqual(Area(s), 4 * kPi));
    assert(AlmostEqual(Perimeter(s), 8 + 2 * kPi));
    const double h = 2 * std::sqrt(2.0);
    check_bounds(BoundingRect(s), {1, 2 - h}, 4, 2 * h);

    // 朝左的扇形跨过 -π 和 π，两侧的点都应被包含。
    const Sector left{{}, 4, -kPi, kPi / 2};
    assert(Contains(left, {-2, 1}) && Contains(left, {-2, -1}));
    assert(!Contains(left, {2, 0}));
    check_bounds(BoundingRect(left), {-4, -h}, 4, 2 * h);
    check_bounds(BoundingRect(Sector{{}, 4, kPi / 2, kPi}), {-4, 0}, 8, 4);
    check_bounds(BoundingRect(Sector{{}, 4, 0, 3 * kPi / 2}), {-h, -4}, 4 + h, 8);

    // 张角为 0 时只覆盖朝向上的一条线段，半径为 0 时只覆盖顶点。
    const Sector line{{1, 2}, 3, 2 * kPi, 0};
    assert(Contains(line, {4, 2}) && !Contains(line, {2, 2.01}));
    assert(Area(line) == 0 && ArcLength(line) == 0 && Perimeter(line) == 6);
    check_bounds(BoundingRect(line), {1, 2}, 3, 0);
    // 顶点离原点较远、采样点又靠近顶点时，坐标舍入容易影响计算出的方向角。
    const Sector diagonal{{1, -2}, 4, kPi / 6, 0};
    assert(Contains(diagonal, Move(diagonal.center, diagonal.direction, 1e-6)));
    assert(!Contains(diagonal, Move(diagonal.center, diagonal.direction, -1)));
    assert(!Contains(diagonal, Move(diagonal.center, diagonal.direction + 0.01, 1)));
    assert(Contains(Sector{}, {}) && !Contains(Sector{}, {1, 0}));
    check_bounds(BoundingRect(Sector{}), {}, 0, 0);

    // 达到整圈后不重复计算面积，也不再把两条半径算进周长。
    for (double opening : {2 * kPi, 3 * kPi})
    {
        const Sector full{{1, 2}, 4, 0, opening};
        assert(Contains(full, {-3, 2}) && !Contains(full, {-3.1, 2}));
        assert(AlmostEqual(Area(full), 16 * kPi));
        assert(AlmostEqual(ArcLength(full), 8 * kPi));
        assert(Perimeter(full) == ArcLength(full));
        check_bounds(BoundingRect(full), {-3, -2}, 8, 8);
    }

    const Sector invalid{{}, 1, 0, -1};
    assert(!IsValid(invalid) && !Contains(invalid, {}));
    assert(!IsValid(Sector{{}, -1, 0, kPi}));
    assert(!IsValid(Sector{{}, 1, std::numeric_limits<double>::infinity(), kPi}));
    expect_invalid([&] { Area(invalid); });
    expect_invalid([&] { ArcLength(invalid); });
    expect_invalid([&] { Perimeter(invalid); });
    expect_invalid([&] { BoundingRect(invalid); });

    std::mt19937 gen(1234);
    expect_invalid([&] { RandomPoint(invalid, gen); });
    check_point(RandomPoint(Sector{}, gen), {});
    assert(Contains(line, RandomPoint(line, gen)));
    for (int i = 0; i < 1000; ++i)
        assert(Contains(diagonal, RandomPoint(diagonal, gen)));
    assert(Contains(s, RandomPoint(s)));
    double sum = 0;
    for (int i = 0; i < 10000; ++i)
    {
        const Point p = RandomPoint(left, gen);
        assert(Contains(left, p));
        sum += DistanceSquared(p, left.center);
    }
    // 均匀取点时，距离平方的平均值应接近半径平方的一半。
    assert(AlmostEqual(sum / 10000, 8, 0.3));
}

void test_triangles_and_polygons()
{
    const Triangle t{{0, 0}, {3, 0}, {0, 4}};
    assert(IsValid(t) && !IsClockwise(t) && Area(t) == 6 && Perimeter(t) == 12);
    assert(Contains(t, {1.5, 2}) && !Contains(t, {2, 3}));
    check_point(Centroid(t), {1, 4.0 / 3});
    check_bounds(BoundingRect(t), {0, 0}, 3, 4);
    const Triangle flat{{0, 0}, {1, 1}, {2, 2}};
    assert(!IsValid(flat) && Area(flat) == 0 && !Contains(flat, {1, 1}));
    expect_invalid([&] { Centroid(flat); });

    // L 形由三个单位正方形组成，右上角缺一个正方形。
    Polygon l{{{0, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 2}, {0, 2}}};
    assert(IsValid(l) && !IsClockwise(l) && !IsConvex(l));
    assert(Area(l) == 3 && Perimeter(l) == 8);
    check_point(Centroid(l), {5.0 / 6, 5.0 / 6});
    assert(Contains(l, {0.5, 1}) && Contains(l, {1, 1}) && Contains(l, {1.5, 1}));
    assert(!Contains(l, {1.5, 1.5}) && !Contains(l, {-1, 1}));
    std::reverse(l.point_vec.begin(), l.point_vec.end());
    l.point_vec.push_back(l.point_vec.front());
    assert(IsValid(l) && IsClockwise(l) && Area(l) == 3 && Perimeter(l) == 8);
    assert(Contains(l, {0.5, 1}) && !Contains(l, {1.5, 1.5}));
    check_point(Centroid(l), {5.0 / 6, 5.0 / 6});
    check_bounds(BoundingRect(l), {}, 2, 2);

    const Polygon bow{{{0, 0}, {2, 2}, {0, 2}, {2, 0}}};
    assert(IsSelfIntersecting(bow) && !IsValid(bow) && !IsConvex(bow));
    assert(IsSelfIntersecting(Polygon{{{0, 0}, {2, 0}, {1, 0}, {0, 1}}}));
    assert(IsConvex(Polygon{{{0, 0}, {1, 0}, {2, 0}, {2, 2}, {0, 2}}}));
    assert(!IsValid(Polygon{}) && !Contains(Polygon{}, {}));
    expect_invalid([] { Centroid(Polygon{}); });
    expect_invalid([] { BoundingRect(Polygon{}); });
    const double offset = 1e12;
    const Polygon large{{{offset, offset}, {offset + 2, offset}, {offset, offset + 3}}};
    assert(Area(large) == 3);
}

void test_circle_polygon_intersection()
{
    const Polygon square{{{0, 0}, {4, 0}, {4, 4}, {0, 4}}};
    assert(Intersects(Circle{{2, 2}, 0.5}, square));   // 圆在多边形内，不接触任何边
    assert(Intersects(square, Circle{{-1, 2}, 6}));    // 圆心在外，圆包含整个多边形
    assert(Intersects(Circle{{2, -1}, 1.5}, square));  // 一条边穿过圆，两个端点都在圆外
    assert(Intersects(square, Circle{{-1, 2}, 1}));    // 与末点连回首点的边相切
    assert(Intersects(Circle{{7, 8}, 5}, square));     // 只接触顶点 (4, 4)
    assert(!Intersects(Circle{{7, 8}, 4.99}, square));
    assert(Intersects(Circle{{0, 2}, 0}, square));
    assert(!Intersects(Circle{{2, 2}, -1}, square));
    assert(!Intersects(Circle{{}, 5}, Polygon{}));
    assert(!Intersects(Circle{{}, 5}, Polygon{{{0, 0}, {1, 1}}}));

    // 顺时针的 L 形，末尾重复首点。圆在右上方缺口里，半径达到 1 才会碰到内侧的边。
    const Polygon l{{{0, 0}, {0, 4}, {1, 4}, {1, 1}, {4, 1}, {4, 0}, {0, 0}}};
    assert(!Intersects(l, Circle{{2, 2}, 0.9}));
    assert(Intersects(Circle{{2, 2}, 1}, l));
}

void test_random_segment_points()
{
    std::mt19937 gen(1234);
    const Segment s{{4, -2}, {-6, 18}};
    assert(Contains(s, RandomPoint(s)));
    double sum = 0;
    for (int i = 0; i < 10000; ++i)
    {
        const Point p = RandomPoint(s, gen);
        assert(Contains(s, p));
        sum += p.x;
    }
    // 均匀取点时，横坐标的平均值应接近线段中点的横坐标。
    assert(AlmostEqual(sum / 10000, MidPoint(s.start, s.end).x, 0.1));

    const Segment vertical{{2, 5}, {2, -3}};
    assert(Contains(vertical, RandomPoint(vertical, gen)));
    check_point(RandomPoint(Segment{{3, 4}, {3, 4}}, gen), {3, 4});
    const Segment wide{{-1e308, 0}, {1e308, 0}};
    const Point p = RandomPoint(wide, gen);
    assert(p.x >= wide.start.x && p.x <= wide.end.x && p.y == 0);
}

void test_random_area_points()
{
    std::mt19937 gen(2468);
    const Triangle t{{0, 0}, {0, 3}, {6, 0}};
    // 右上角缺一块的凹多边形，底边有共线点，末尾重复首点。
    Polygon l{{{0, 0}, {2, 0}, {4, 0}, {4, 1}, {1, 1}, {1, 3}, {0, 3}, {0, 0}}};
    const PolygonSampler sampler(l);
    assert(Contains(t, RandomPoint(t)));
    assert(Contains(l, RandomPoint(l)));
    assert(Contains(l, RandomPoint(sampler)));
    std::reverse(l.point_vec.begin(), l.point_vec.end());
    const PolygonSampler clockwise(l);
    const Polygon convex{{{0, 0}, {4, 1}, {3, 3}, {0, 4}}};
    const PolygonSampler convex_sampler(convex);
    double sum_x = 0, sum_y = 0;
    int upper = 0, right = 0;
    const int samples = 12000;
    for (int i = 0; i < samples; ++i)
    {
        const Point p = RandomPoint(t, gen);
        assert(Contains(t, p));
        sum_x += p.x;
        sum_y += p.y;
        const Point q = RandomPoint(i % 2 ? sampler : clockwise, gen);
        assert(Contains(l, q));
        upper += q.y > 1;
        right += q.x > 1;
        assert(Contains(convex, RandomPoint(convex_sampler, gen)));
    }
    // 均匀取点的平均位置接近重心。L 形上方和右方两块分别占总面积的 2/6 和 3/6。
    assert(AlmostEqual(sum_x / samples, 2, 0.06) && AlmostEqual(sum_y / samples, 1, 0.04));
    assert(AlmostEqual(double(upper) / samples, 1.0 / 3, 0.02));
    assert(AlmostEqual(double(right) / samples, 0.5, 0.02));
    // 采样器保存自己的顶点副本，临时多边形销毁后仍能取点。
    const PolygonSampler snapshot(Polygon{{t.a, t.b, t.c}});
    assert(Contains(t, RandomPoint(snapshot, gen)));
    const Triangle flat{{}, {1, 1}, {2, 2}};
    const Polygon crossed{{{}, {3, 3}, {0, 2}, {2, 0}}};
    expect_invalid([&] { RandomPoint(flat, gen); });
    expect_invalid([&] { RandomPoint(Polygon{}, gen); });
    expect_invalid([&] { RandomPoint(crossed, gen); });
    expect_invalid([&] { RandomBoundaryPoint(flat, gen); });
    expect_invalid([&] { RandomBoundaryPoint(crossed, gen); });
}

void test_random_boundary_points()
{
    std::mt19937 gen(9753);
    const Segment s{{1, 2}, {4, 2}};
    const Rectangle r{{1, 2}, 6, 2};
    const Circle c{{-1, 2}, 5};
    const Sector sector{{}, 3, 0, kPi / 2};
    const Triangle t{{}, {3, 0}, {0, 4}};
    const Polygon poly{{{}, {4, 0}, {4, 1}, {1, 1}, {1, 3}, {0, 3}, {}}};
    int starts = 0, horizontal = 0, arcs = 0, hypotenuse = 0, bottom = 0;
    const int samples = 12000;
    for (int i = 0; i < samples; ++i)
    {
        const Point end = RandomBoundaryPoint(s, gen);
        assert(end.y == 2 && (end.x == 1 || end.x == 4));
        starts += end.x == 1;
        const Point a = RandomBoundaryPoint(r, gen);
        assert(Contains(r, a) && (a.x == 1 || a.x == 7 || a.y == 2 || a.y == 4));
        horizontal += a.y == 2 || a.y == 4;
        assert(AlmostEqual(Distance(c.center, RandomBoundaryPoint(c, gen)), c.radius));
        const Point b = RandomBoundaryPoint(sector, gen);
        const bool arc = AlmostEqual(Distance(sector.center, b), sector.radius);
        assert(Contains(sector, b) && (arc || AlmostEqual(b.x, std::abs(b.y))));
        arcs += arc;
        const Point p = RandomBoundaryPoint(t, gen);
        const bool diagonal = Contains(Segment{t.b, t.c}, p);
        assert(diagonal || Contains(Segment{t.a, t.b}, p) || Contains(Segment{t.c, t.a}, p));
        hypotenuse += diagonal;
        const Point q = RandomBoundaryPoint(poly, gen);
        bool on_edge = false;
        for (std::size_t j = 1; j < poly.point_vec.size(); ++j)
            on_edge |= Contains(Segment{poly.point_vec[j - 1], poly.point_vec[j]}, q);
        assert(on_edge);
        bottom += q.y == 0;
    }
    // 长边被选中的次数应更多。逐个比较采样频率和对应边长占周长的比例。
    assert(AlmostEqual(double(starts) / samples, 0.5, 0.02));
    assert(AlmostEqual(double(horizontal) / samples, 0.75, 0.02));
    assert(AlmostEqual(double(arcs) / samples, ArcLength(sector) / Perimeter(sector), 0.02));
    assert(AlmostEqual(double(hypotenuse) / samples, 5.0 / 12, 0.02));
    assert(AlmostEqual(double(bottom) / samples, 4.0 / 14, 0.02));

    check_point(RandomBoundaryPoint(Segment{{1, 2}, {1, 2}}), {1, 2});
    check_point(RandomBoundaryPoint(Rectangle{}), {});
    check_point(RandomBoundaryPoint(Circle{}), {});
    check_point(RandomBoundaryPoint(Sector{}), {});
    assert(Contains(t, RandomBoundaryPoint(t)));
    assert(Contains(poly, RandomBoundaryPoint(poly)));
    const Sector full{{1, 2}, 3, 0, 2 * kPi};
    assert(AlmostEqual(Distance(full.center, RandomBoundaryPoint(full, gen)), full.radius));
    const Sector line{{1, 2}, 3, 0, 0};
    assert(Contains(line, RandomBoundaryPoint(line, gen)));
    // 靠近顶点时，坐标的小误差会放大成角度误差，直边上的点仍应判为在扇形内。
    const Sector shifted{{1, -2}, 4, -176 * kPi / 180, kPi / 4};
    const double edge = shifted.direction + shifted.opening / 2;
    assert(Contains(shifted, Move(shifted.center, edge, 1e-6)));
    assert(!Contains(shifted, Move(shifted.center, edge + 0.001, 1e-6)));
    for (int i = 0; i < 1000; ++i)
        assert(Contains(shifted, RandomBoundaryPoint(shifted, gen)));
    expect_invalid([&] { RandomBoundaryPoint(Rectangle{{}, -1, 2}, gen); });
    expect_invalid([&] { RandomBoundaryPoint(Circle{{}, -1}, gen); });
    expect_invalid([&] { RandomBoundaryPoint(Sector{{}, 1, 0, -1}, gen); });
}

void test_random_points()
{
    std::mt19937 gen(1234);
    const Circle c{{3, -2}, 5};
    const Rectangle r{{-2, 1}, 4, 5};
    double sum = 0;
    for (int i = 0; i < 10000; ++i)
    {
        const Point p = RandomPoint(c, gen);
        assert(Contains(c, p) && Contains(r, RandomPoint(r, gen)));
        sum += DistanceSquared(p, c.center);
    }
    // 圆内均匀采样时，距离平方的期望是半径平方的一半。
    assert(AlmostEqual(sum / 10000, 12.5, 0.5));
    check_point(RandomPoint(Circle{{2, 3}, 0}, gen), {2, 3});
}
}

int main()
{
    test_points();
    test_segments();
    test_rectangles_and_circles();
    test_sectors();
    test_triangles_and_polygons();
    test_circle_polygon_intersection();
    test_random_segment_points();
    test_random_area_points();
    test_random_boundary_points();
    test_random_points();
}
