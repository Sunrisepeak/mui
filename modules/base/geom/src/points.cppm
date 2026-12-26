// mlibs.geom:points — points in any number of dimensions, and the nearest of them. Distances are Euclidean;
// equal ones come in the order of the points' indices, so every search of the same points answers alike: by runs
// (`NearestRuns`, for points along a way), by a tree (the feature `nearest`, `mlibs.geom.nearest`), or by
// measuring every one (`nearest_by_search`, the reference).
//
//     const auto runs = geom::NearestRuns::build(moments, 27);      // 27 numbers a moment, one after another
//     std::array<geom::Neighbour, 1> found;
//     runs->nearest(asked, found, playing);                         // looked at first about the one that plays
export module mlibs.geom.api:points;

import std;

export namespace mlibs::geom {

struct Neighbour {
    std::size_t index = 0;  // the point's place in the set
    double distance_squared = 0;
    friend bool operator==(const Neighbour&,
                           const Neighbour&);  // defaulted in the implementation (GCC 16.1)
};

// The nearest found so far, nearest first, in the caller's room: what a search keeps. One at the same
// distance as the worst kept is offered too, so a tie at the boundary is decided by index and not by
// the order of the search.
class Kept {
public:
    explicit Kept(std::span<Neighbour> out) noexcept : out_(out) {}
    void offer(double distance_squared, std::size_t index) noexcept;
    // What is at this distance or further would not be kept: nothing nearer is needed (infinite until
    // the room is full, −1 where there is none).
    [[nodiscard]] double beyond() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept {
        return count_;
    }
    [[nodiscard]] bool full() const noexcept {
        return count_ == out_.size();
    }
private:
    std::span<Neighbour> out_;
    std::size_t count_ = 0;
};

// Whether numbers are points: what every search refuses, with why.
[[nodiscard]] std::expected<void, std::string> points_check(std::span<const double> points,
                                                            std::size_t dimensions);

// The nearest of points whose order is a way through them — the moments of a clip, a track of places:
// each run of 8 has its box and each eight of those a larger one, and a box no nearer than the worst
// kept is passed over whole. Beside a tree (`mlibs.geom.nearest`), on 10,684 points of 27 numbers: a
// usual search a little longer, the longest ones half as long.
class NearestRuns {
public:
    // `dimensions` numbers a point, one point after another (copied). Refused, with why: no
    // dimensions, a count of numbers that is not a whole number of points, a number that is not
    // finite.
    [[nodiscard]] static std::expected<NearestRuns, std::string>
    build(std::span<const double> points, std::size_t dimensions);

    [[nodiscard]] std::size_t size() const noexcept {
        return dimensions_ == 0 ? 0 : numbers_.size() / dimensions_;
    }
    [[nodiscard]] std::size_t dimensions() const noexcept {
        return dimensions_;
    }
    [[nodiscard]] std::span<const double> point(std::size_t index) const noexcept {
        return std::span(numbers_).subspan(index * dimensions_, dimensions_);
    }
    // The `out.size()` nearest points to `query` (`dimensions()` numbers), nearest first, ties by
    // index; how many were found (fewer when the set is smaller). `near`: a point thought to be near,
    // whose run is looked at first; the answer is the same without it. Allocates nothing.
    std::size_t nearest(std::span<const double> query, std::span<Neighbour> out,
                        std::size_t near = 0) const;
private:
    std::vector<double> numbers_;
    std::vector<double> runs_, larger_;  // a box after another: its least, then its greatest
    std::size_t dimensions_ = 0;
};

// The reference: the same answer by measuring every point.
std::size_t nearest_by_search(std::span<const double> points, std::size_t dimensions,
                              std::span<const double> query, std::span<Neighbour> out);

}  // namespace mlibs::geom
