// The one unit that names nanoflann (D-83).
module mlibs.geom.nearest;

import std;
import mlibs.hash;
import mcpplibs.mwrap.nanoflann;

namespace mlibs::geom {

namespace {

// The points as nanoflann reads them.
struct Cloud {
    std::vector<double> numbers;
    std::size_t dimensions = 0;
    [[nodiscard]] std::size_t kdtree_get_point_count() const {
        return dimensions == 0 ? 0 : numbers.size() / dimensions;
    }
    [[nodiscard]] double kdtree_get_pt(std::size_t index, std::size_t dimension) const {
        return numbers[index * dimensions + dimension];
    }
    template <class Box>
    bool kdtree_get_bbox(Box&) const {
        return false;
    }
};

using Metric = nanoflann::L2_Simple_Adaptor<double, Cloud, double, std::size_t>;
using Index = nanoflann::KDTreeSingleIndexAdaptor<Metric, Cloud, -1, std::size_t>;

// Before: (distance, index), the order every answer is given in.
bool before(const Neighbour& one, const Neighbour& other) noexcept {
    return one.distance_squared != other.distance_squared
               ? one.distance_squared < other.distance_squared
               : one.index < other.index;
}

// A point at the same distance as the worst kept is offered too (nanoflann offers only nearer
// ones), so a tie at the boundary is decided by index, not by the order the tree is visited in. The
// kept ones stay sorted.
class Nearest {
public:
    using DistanceType = double;
    using IndexType = std::size_t;

    explicit Nearest(std::span<Neighbour> out) noexcept : out_(out) {}

    bool addPoint(double distance, std::size_t index) noexcept {
        const Neighbour found{index, distance};
        if (count_ == out_.size()) {
            if (count_ == 0 || !before(found, out_[count_ - 1]))
                return true;
            --count_;  // the worst gives way
        }
        std::size_t at = count_;
        while (at > 0 && before(found, out_[at - 1])) {
            out_[at] = out_[at - 1];
            --at;
        }
        out_[at] = found;
        ++count_;
        return true;
    }
    [[nodiscard]] double worstDist() const noexcept {
        if (out_.empty())
            return -1;  // nothing is wanted
        if (count_ < out_.size())
            return std::numeric_limits<double>::infinity();
        return std::nextafter(out_[count_ - 1].distance_squared,
                              std::numeric_limits<double>::infinity());
    }
    [[nodiscard]] bool full() const noexcept {
        return count_ == out_.size();
    }
    [[nodiscard]] bool empty() const noexcept {
        return count_ == 0;
    }
    [[nodiscard]] std::size_t size() const noexcept {
        return count_;
    }
    void sort() noexcept {}
private:
    std::span<Neighbour> out_;
    std::size_t count_ = 0;
};

// Every point at most a distance away (nanoflann's radius search takes only nearer ones).
class Within {
public:
    using DistanceType = double;
    using IndexType = std::size_t;

    explicit Within(double limit) noexcept : limit_(limit) {}

    bool addPoint(double distance, std::size_t index) {
        if (distance <= limit_)
            found.push_back({index, distance});
        return true;
    }
    [[nodiscard]] double worstDist() const noexcept {
        return std::nextafter(limit_, std::numeric_limits<double>::infinity());
    }
    [[nodiscard]] bool full() const noexcept {
        return true;
    }
    [[nodiscard]] bool empty() const noexcept {
        return found.empty();
    }
    [[nodiscard]] std::size_t size() const noexcept {
        return found.size();
    }
    void sort() {
        std::ranges::sort(found, before);
    }

    std::vector<Neighbour> found;
private:
    double limit_;
};

double distance_squared(std::span<const double> point, std::span<const double> query) noexcept {
    double sum = 0;  // the order nanoflann's L2_Simple_Adaptor adds in
    for (std::size_t dimension = 0; dimension < query.size(); ++dimension) {
        const double difference = point[dimension] - query[dimension];
        sum += difference * difference;
    }
    return sum;
}

}  // namespace

bool operator==(const Neighbour&, const Neighbour&) = default;

struct NearestTree::Impl {
    Cloud cloud;
    std::optional<Index> index;
};

NearestTree::NearestTree(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
NearestTree::NearestTree(NearestTree&&) noexcept = default;
NearestTree& NearestTree::operator=(NearestTree&&) noexcept = default;
NearestTree::~NearestTree() = default;

std::expected<NearestTree, std::string>
NearestTree::build(std::span<const double> points, std::size_t dimensions, NearestOptions options) {
    if (dimensions == 0)
        return std::unexpected(std::string("a point has at least one dimension"));
    if (points.size() % dimensions != 0)
        return std::unexpected(
            std::format("{} numbers are not a whole number of points of {} dimensions",
                        points.size(), dimensions));
    for (std::size_t at = 0; at < points.size(); ++at)
        if (!std::isfinite(points[at]))
            return std::unexpected(std::format("number {} (point {}, dimension {}) is not finite",
                                               at, at / dimensions, at % dimensions));
    auto impl = std::make_unique<Impl>();
    impl->cloud.numbers.assign(points.begin(), points.end());
    impl->cloud.dimensions = dimensions;
    // One thread: the tree depends only on the points.
    const nanoflann::KDTreeSingleIndexAdaptorParams
        parameters(std::max<std::size_t>(options.leaf_size, 1),
                   nanoflann::KDTreeSingleIndexAdaptorFlags::None, 1);
    impl->index.emplace(static_cast<int>(dimensions), impl->cloud, parameters);
    return NearestTree(std::move(impl));
}

std::size_t NearestTree::size() const noexcept {
    return impl_->cloud.kdtree_get_point_count();
}
std::size_t NearestTree::dimensions() const noexcept {
    return impl_->cloud.dimensions;
}

std::size_t NearestTree::nearest(std::span<const double> query, std::span<Neighbour> out) const {
    if (query.size() != dimensions() || out.empty() || size() == 0)
        return 0;
    Nearest result(out);
    impl_->index->findNeighbors(result, query.data(), nanoflann::SearchParameters(0, false));
    return result.size();
}

std::vector<Neighbour> NearestTree::within(std::span<const double> query, double radius) const {
    if (query.size() != dimensions() || size() == 0 || !(radius >= 0))
        return {};
    Within result(radius * radius);
    impl_->index->findNeighbors(result, query.data(), nanoflann::SearchParameters(0, true));
    return std::move(result.found);
}

std::uint64_t NearestTree::digest() const noexcept {
    hash::Fnv1a hash;
    hash.u64(size()).u64(dimensions());
    for (const double number : impl_->cloud.numbers)
        hash.f64(number);
    const Index& index = *impl_->index;
    for (const std::size_t at : index.vAcc_)
        hash.u64(at);
    for (const auto& node : index.nodes_) {
        hash.u64(node.child2);
        if (node.isLeaf())
            hash.u64(node.node_type.lr.left).u64(node.node_type.lr.right);
        else
            hash.i64(node.node_type.sub.divfeat)
                .f64(node.node_type.sub.divlow)
                .f64(node.node_type.sub.divhigh);
    }
    return hash.value();
}

std::size_t nearest_by_search(std::span<const double> points, std::size_t dimensions,
                              std::span<const double> query, std::span<Neighbour> out) {
    if (dimensions == 0 || query.size() != dimensions || out.empty())
        return 0;
    Nearest result(out);
    for (std::size_t index = 0; index * dimensions + dimensions <= points.size(); ++index)
        result.addPoint(distance_squared(points.subspan(index * dimensions, dimensions), query),
                        index);
    return result.size();
}

}  // namespace mlibs::geom
