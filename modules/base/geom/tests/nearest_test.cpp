// mlibs.geom.nearest: the tree's answers equal a search of every point, ties by index; the same
// points give the same tree on every build.
import std;
import mlibs.geom.nearest;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;

namespace {

// Points from a seed (mlibs.math's splitmix64, the same everywhere). `grid` rounds them to a coarse
// grid, so many distances tie.
std::vector<double> points_from(std::uint64_t seed, std::size_t count, std::size_t dimensions,
                                bool grid) {
    std::vector<double> out(count * dimensions);
    mlibs::math::SplitMix64 stream{seed};
    for (double& number : out) {
        const double unit = mlibs::math::unit53(stream.next());
        number = grid ? std::floor(unit * 8) : unit * 10 - 5;
    }
    return out;
}

}  // namespace

UTest nearest_equals_search{"the nearest equal a search of every point, ties by index", [] {
                                std::size_t queries = 0;
                                for (const std::size_t dimensions : {1, 2, 3, 7, 16}) {
                                    for (const bool grid : {false, true}) {
                                        const auto points = points_from(dimensions * 31 + grid,
                                                                        2000, dimensions, grid);
                                        const auto tree =
                                            geom::NearestTree::build(points, dimensions,
                                                                     {.leaf_size = 4});
                                        expect(tree.has_value()) << (tree ? "" : tree.error());
                                        if (!tree)
                                            continue;
                                        expect(tree->size() == 2000 &&
                                               tree->dimensions() == dimensions);
                                        const auto asked =
                                            points_from(dimensions * 97 + 5, 50, dimensions, grid);
                                        for (std::size_t at = 0; at < 50; ++at) {
                                            const std::span<const double> query(asked.data() +
                                                                                    at * dimensions,
                                                                                dimensions);
                                            for (const std::size_t count : {1, 5, 32}) {
                                                std::vector<geom::Neighbour> by_tree(count),
                                                    by_search(count);
                                                const auto found = tree->nearest(query, by_tree);
                                                const auto searched =
                                                    geom::nearest_by_search(points, dimensions,
                                                                            query, by_search);
                                                expect(found == count && found == searched &&
                                                       by_tree == by_search)
                                                    << std::format("{} dimensions{}, query {}, {} "
                                                                   "nearest",
                                                                   dimensions,
                                                                   grid ? " on a grid" : "", at,
                                                                   count);
                                                ++queries;
                                            }
                                            const double radius =
                                                grid ? 2.0 : 0.25 * static_cast<double>(dimensions);
                                            const auto close = tree->within(query, radius);
                                            std::vector<geom::Neighbour> all(2000);
                                            geom::nearest_by_search(points, dimensions, query, all);
                                            std::vector<geom::Neighbour> expected;
                                            for (const auto& neighbour : all)
                                                if (neighbour.distance_squared <= radius * radius)
                                                    expected.push_back(neighbour);
                                            expect(close == expected)
                                                << std::format("{} dimensions, query {}: every "
                                                               "point within {}",
                                                               dimensions, at, radius);
                                        }
                                    }
                                }
                                expect(queries == 1500) << "1,500 nearest queries";
                            }};

UTest runs_equal_search{
    "runs of points along a way: the nearest equal a search of every point and the tree's, whatever is "
    "looked at first", [] {
        for (const std::size_t dimensions : {1, 3, 8, 27}) {
            for (const bool grid : {false, true}) {
                // A way through the space: each point a step on from the one before.
                auto points = points_from(dimensions * 13 + grid, 3001, dimensions, false);
                for (std::size_t at = 0; at < points.size(); ++at) {
                    const double before = at < dimensions ? 0 : points[at - dimensions];
                    points[at] = before * 0.98 + points[at] * 0.1;
                }
                if (grid)
                    for (double& number : points)
                        number = std::floor(number * 2);
                const auto made = geom::NearestRuns::build(points, dimensions);
                const auto tree = geom::NearestTree::build(points, dimensions);
                expect(fatal(made.has_value() && tree.has_value()));
                expect(made->size() == 3001 && made->dimensions() == dimensions);
                const auto asked = points_from(dimensions * 7 + 3, 40, dimensions, false);
                for (std::size_t at = 0; at < 40; ++at) {
                    std::vector<double> query(asked.begin() + static_cast<std::ptrdiff_t>(at * dimensions),
                                              asked.begin() + static_cast<std::ptrdiff_t>((at + 1) * dimensions));
                    const auto by = made->point(at * 70);
                    for (std::size_t dimension = 0; dimension < dimensions; ++dimension)
                        query[dimension] = grid ? by[dimension] : by[dimension] + query[dimension] * 0.05;
                    for (const std::size_t count : {1, 6}) {
                        std::vector<geom::Neighbour> by_runs(count), by_search(count), by_tree(count);
                        geom::nearest_by_search(points, dimensions, query, by_search);
                        tree->nearest(query, by_tree);
                        for (const std::size_t near : {std::size_t{0}, at * 70, std::size_t{3000}, std::size_t{9000}})
                            expect(made->nearest(query, by_runs, near) == count && by_runs == by_search && by_tree == by_search)
                                << std::format("{} dimensions{}, query {}, {} nearest from {}", dimensions,
                                               grid ? " on a grid" : "", at, count, near);
                    }
                }
            }
        }
        const std::vector<double> bad{0, std::numeric_limits<double>::infinity()};
        expect(!geom::NearestRuns::build(bad, 2) && !geom::NearestRuns::build(bad, 0));
        std::array<geom::Neighbour, 3> out{};
        const auto one = geom::NearestRuns::build(std::array{1.0, 2.0}, 2);
        expect(fatal(one.has_value()));
        expect(one->nearest(std::array{0.0, 0.0}, out) == 1 && out[0].distance_squared == 5.0);
        expect(one->nearest(std::array{0.0}, out) == 0) << "a query of the wrong size finds nothing";
    }};

UTest nearest_edges{"a small set, a query of the wrong size, and what is refused", [] {
                        const std::vector<double> three{0, 0, 1, 0, 0, 1};
                        const auto tree = geom::NearestTree::build(three, 2);
                        expect(tree.has_value());
                        if (!tree)
                            return;
                        std::array<geom::Neighbour, 5> out{};
                        const std::array<double, 2> origin{0, 0};
                        expect(tree->nearest(origin, out) == 3 && out[0].index == 0 &&
                               out[1].index == 1 && out[2].index == 2)
                            << "fewer points than asked for: all of them, the tie between 1 and 2 "
                               "by index";
                        const std::array<double, 3> wrong{0, 0, 0};
                        expect(tree->nearest(wrong, out) == 0 && tree->within(wrong, 1).empty())
                            << "a query of the wrong size finds nothing";
                        expect(tree->within(origin, 1).size() == 3) << "the radius is inclusive";
                        expect(!geom::NearestTree::build(three, 0) &&
                               !geom::NearestTree::build(three, 4))
                            << "no dimensions; not a whole number of points";
                        const std::vector<double> bad{0, std::numeric_limits<double>::quiet_NaN()};
                        const auto refused = geom::NearestTree::build(bad, 2);
                        expect(!refused && refused.error().find("not finite") != std::string::npos)
                            << "a number that is not finite, said where";
                        const auto empty = geom::NearestTree::build(std::span<const double>{}, 3);
                        expect(empty && empty->size() == 0 &&
                               empty->nearest(std::array<double, 3>{}, out) == 0)
                            << "an empty set";
                    }};

UTest nearest_deterministic{"the same points give the same tree, node for node", [] {
                                const auto points = points_from(7, 5000, 6, false);
                                const auto one = geom::NearestTree::build(points, 6);
                                const auto other = geom::NearestTree::build(points, 6);
                                expect(one && other && one->digest() == other->digest())
                                    << "two builds, one digest";
                                // Pinned: the tree on this build is the tree on every build (Linux,
                                // macOS, Windows, the Web).
                                expect(one && one->digest() == 0xe5bd527146578b38ull)
                                    << std::format("the tree pinned: {:016x}",
                                                   one ? one->digest() : 0);
                                auto moved = points;
                                moved[0] += 1e-9;
                                const auto changed = geom::NearestTree::build(moved, 6);
                                expect(changed && changed->digest() != one->digest())
                                    << "a point moved changes it";
                            }};
