// mlibs.geom.nearest — the nearest of a set of points in any number of dimensions (a k-d tree).
//
//     const auto tree = geom::NearestTree::build(features, 4);   // 4 numbers a point, one point
//     after another std::array<geom::Neighbour, 8> found; const std::size_t count =
//     tree->nearest(query, found);     // the 8 nearest, nearest first; allocates nothing const
//     auto close = tree->within(query, 0.25);              // every point at most 0.25 away
//
// Distances are Euclidean; a neighbour carries its point's index in the set and its squared
// distance. Equal distances come in the order of their indices, so a query's answer is the same
// whatever order the tree visited them in, and equals a search of every point (`nearest_by_search`,
// the reference). The tree is built on one thread in an order that depends only on the points: the
// same points give the same tree, node for node, on every machine (`digest`). What drives it is
// nanoflann, through its wrap; hanim's motion matching is its first user.
export module mlibs.geom.nearest;

import std;

export namespace mlibs::geom {

struct Neighbour {
    std::size_t index = 0;  // the point's place in the set
    double distance_squared = 0;
    friend bool operator==(const Neighbour&,
                           const Neighbour&);  // defaulted in the implementation (GCC 16.1)
};

struct NearestOptions {
    std::size_t leaf_size =
        10;  // the most points a leaf holds: smaller builds deeper, answers sooner
};

class NearestTree {
public:
    // A tree over `points`: `dimensions` numbers a point, one point after another (copied).
    // Refused, with why: no dimensions, a count of numbers that is not a whole number of points, a
    // number that is not finite.
    [[nodiscard]] static std::expected<NearestTree, std::string>
    build(std::span<const double> points, std::size_t dimensions, NearestOptions options = {});

    NearestTree(NearestTree&&) noexcept;
    NearestTree& operator=(NearestTree&&) noexcept;
    NearestTree(const NearestTree&) = delete;
    NearestTree& operator=(const NearestTree&) = delete;
    ~NearestTree();

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::size_t dimensions() const noexcept;

    // The `out.size()` nearest points to `query` (`dimensions()` numbers), nearest first, ties by
    // index; how many were found (fewer when the set is smaller). Allocates nothing.
    std::size_t nearest(std::span<const double> query, std::span<Neighbour> out) const;
    // Every point at most `radius` away (the distance, not its square), nearest first, ties by
    // index.
    [[nodiscard]] std::vector<Neighbour> within(std::span<const double> query, double radius) const;

    // The tree as one number: its points, their order in the tree and each node's split. Two trees
    // with the same digest are the same tree.
    [[nodiscard]] std::uint64_t digest() const noexcept;
private:
    struct Impl;
    explicit NearestTree(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

// The reference: the same answer by measuring every point.
std::size_t nearest_by_search(std::span<const double> points, std::size_t dimensions,
                              std::span<const double> query, std::span<Neighbour> out);

}  // namespace mlibs::geom
