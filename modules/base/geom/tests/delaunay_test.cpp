// mlibs.geom's scattered points joined (`:delaunay`): the triangles cover what the points hold with no overlap and no
// circle of one holds another point, a place's shares add to 1 and give the place back and change without a jump, a
// point's own place is that point alone, outside is the nearest place on the edge, points of one line, and refusals.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using mlibs::geom::Delaunay;
using mlibs::math::Vec2;

namespace {

double doubled_area(Vec2 one, Vec2 two, Vec2 three) { return (static_cast<double>(two.x) - one.x) * (static_cast<double>(three.y) - one.y) - (static_cast<double>(two.y) - one.y) * (static_cast<double>(three.x) - one.x); }
Vec2 centre(const Delaunay& joined, const Delaunay::Place& place) {
    double x = 0, y = 0;
    for (std::size_t each = 0; each < place.count; ++each) x += joined.points()[place.points[each]].x * place.shares[each], y += joined.points()[place.points[each]].y * place.shares[each];
    return {static_cast<float>(x), static_cast<float>(y)};
}
// The points of a fixed sequence, in a square 2 on a side about the origin.
std::vector<Vec2> scattered(std::size_t count, std::uint32_t seed) {
    std::vector<Vec2> out;
    std::uint64_t state = seed;
    const auto next = [&] { return static_cast<float>((state = state * 6364136223846793005ull + 1442695040888963407ull) >> 40) / 8388608.0f - 1.0f; };
    for (std::size_t each = 0; each < count; ++each) {
        const float x = next();
        out.push_back({x, next()});
    }
    return out;
}
std::vector<Vec2> grid(int across, int along, float step) {
    std::vector<Vec2> out;
    for (int y = 0; y < along; ++y)
        for (int x = 0; x < across; ++x) out.push_back({static_cast<float>(x) * step, static_cast<float>(y) * step});
    return out;
}
// The area the edge goes round.
double held(const Delaunay& joined) {
    double sum = 0;
    for (const auto& piece : joined.edge()) sum += doubled_area({0, 0}, joined.points()[piece[0]], joined.points()[piece[1]]);
    return sum;
}

}  // namespace

UTest cases{"mlibs.geom.delaunay", [] {
    "triangles that cover what the points hold, no point inside another's circle: scattered, on a grid (four to a circle), on a ring"_test = [] {
        std::vector<Vec2> ring{{0, 0}};
        for (int each = 0; each < 8; ++each) ring.push_back({static_cast<float>(std::cos(each * 0.7853981633974483)), static_cast<float>(std::sin(each * 0.7853981633974483))});
        for (const auto& points : {scattered(12, 7), scattered(60, 11), grid(5, 4, 0.1f), grid(2, 2, 1), ring}) {
            const auto joined = Delaunay::of(points);
            expect(fatal(joined.has_value()));
            double covered = 0;
            for (const auto& triangle : joined->triangles()) {
                const std::array<Vec2, 3> at{points[triangle[0]], points[triangle[1]], points[triangle[2]]};
                const double area = doubled_area(at[0], at[1], at[2]);
                covered += area;
                expect(area > 0) << "counter-clockwise";
                // The circle through its corners.
                const double bx = static_cast<double>(at[1].x) - at[0].x, by = static_cast<double>(at[1].y) - at[0].y, cx = static_cast<double>(at[2].x) - at[0].x, cy = static_cast<double>(at[2].y) - at[0].y;
                const double b = bx * bx + by * by, c = cx * cx + cy * cy, x = (cy * b - by * c) / (2 * area), y = (bx * c - cx * b) / (2 * area), radius = std::hypot(x, y);
                for (const Vec2 point : points) expect(std::hypot(point.x - at[0].x - x, point.y - at[0].y - y) > radius * (1 - 1e-5));
            }
            expect(std::abs(covered - held(*joined)) < 1e-6 * held(*joined)) << covered << "of" << held(*joined);
        }
    };

    "a place's shares add to 1 and give the place back; walked over, they change by no more than the walk; outside, the nearest of the edge"_test = [] {
        for (const auto& points : {scattered(12, 7), grid(3, 3, 1)}) {
            const auto joined = Delaunay::of(points);
            expect(fatal(joined.has_value()));
            // The least height of a triangle bounds how fast a share may change.
            double least = 1e9;
            for (const auto& triangle : joined->triangles())
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const Vec2 one = points[triangle[corner]], two = points[triangle[(corner + 1) % 3]];
                    least = std::min(least, doubled_area(one, two, points[triangle[(corner + 2) % 3]]) / std::hypot(two.x - one.x, two.y - one.y));
                }
            const float from = -1.5f, step = 0.01f;
            std::vector<double> before(points.size());
            double furthest = 0;
            for (int row = 0; row < 60; ++row)
                for (int column = 0; column < 500; ++column) {
                    const Vec2 at{from + step * static_cast<float>(column), from + 0.0831f * static_cast<float>(row)};
                    const auto place = joined->place(at);
                    double sum = 0;
                    std::vector<double> now(points.size());
                    for (std::size_t each = 0; each < place.count; ++each) sum += place.shares[each], now[place.points[each]] = place.shares[each], expect(place.shares[each] > 0);
                    expect(place.count >= 1 && std::abs(sum - 1) < 1e-12);
                    const Vec2 back = centre(*joined, place);
                    double to_edge = 1e9;
                    bool inside = true;
                    for (const auto& piece : joined->edge()) {
                        const Vec2 one = points[piece[0]], two = points[piece[1]];
                        inside = inside && doubled_area(one, two, at) >= 0;
                        const double x = static_cast<double>(two.x) - one.x, y = static_cast<double>(two.y) - one.y;
                        const double along = std::clamp(((at.x - one.x) * x + (at.y - one.y) * y) / (x * x + y * y), 0.0, 1.0);
                        to_edge = std::min(to_edge, std::hypot(one.x + along * x - at.x, one.y + along * y - at.y));
                    }
                    const double off = std::hypot(back.x - at.x, back.y - at.y);
                    expect(inside ? off < 1e-5 : std::abs(off - to_edge) < 1e-5) << "at" << at.x << at.y << "off by" << off;
                    if (column > 0)
                        for (std::size_t each = 0; each < points.size(); ++each) furthest = std::max(furthest, std::abs(now[each] - before[each]));
                    before = std::move(now);
                }
            expect(furthest <= 1.01 * static_cast<double>(step) / least) << furthest << "a step of" << step << "over a height of" << least;
            for (std::uint32_t each = 0; each < points.size(); ++each) {
                const auto place = joined->place(points[each]);
                expect(place.count == 1 && place.points[0] == each && place.shares[0] == 1.0) << "a point's own place is it alone";
            }
        }
    };

    "points of one line are joined one after another, whichever way it goes and whatever order they are said in"_test = [] {
        const std::array<Vec2, 4> points{{{4, 0}, {0, 0}, {1.4f, 0}, {9, 0}}};
        const auto joined = Delaunay::of(points);
        expect(fatal(joined.has_value() && joined->triangles().empty() && joined->edge().size() == 3u));
        const auto between = joined->place({2.7f, 5});
        expect(between.count == 2 && between.points[0] == 2u && between.points[1] == 0u && std::abs(between.shares[1] - 0.5) < 1e-6);
        expect(joined->place({-3, 0}).points[0] == 1u && joined->place({-3, 0}).count == 1u && joined->place({20, 0}).points[0] == 3u);
        const auto upright = Delaunay::of(std::array<Vec2, 2>{{{2, 5}, {2, 1}}});
        expect(upright.has_value() && std::abs(upright->place({2, 4}).shares[1] - 0.75) < 1e-9);
        const auto alone = Delaunay::of(std::array<Vec2, 1>{{{2, 5}}});
        expect(alone.has_value() && alone->place({0, 0}).count == 1 && alone->place({0, 0}).shares[0] == 1.0);
    };

    "refused, by number: nothing, a point that is not one, two at one place"_test = [] {
        expect(!Delaunay::of({}).has_value());
        const auto nowhere = Delaunay::of(std::array<Vec2, 2>{{{0, 0}, {std::numeric_limits<float>::quiet_NaN(), 0}}});
        expect(!nowhere.has_value() && nowhere.error().contains("point 1"));
        const auto twice = Delaunay::of(std::array<Vec2, 3>{{{1, 1}, {0, 0}, {1, 1}}});
        expect(!twice.has_value() && twice.error().contains("points 0 and 2")) << (twice ? "" : twice.error());
    };
}};
