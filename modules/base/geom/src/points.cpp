module mlibs.geom.api;

import std;

namespace mlibs::geom {

namespace {

constexpr std::size_t run = 8, runs = 8;  // points to a box, boxes to a larger one

// A sum of squares, given up once it is past `worst`: adding what is not negative never lessens it,
// so what is given up is further than `worst` in the arithmetic the whole sum is made in.
template <typename Difference>
double summed(std::size_t dimensions, double worst, Difference difference) noexcept {
    double sum = 0;
    for (std::size_t dimension = 0; dimension < dimensions; ++dimension) {
        const double by = difference(dimension);
        sum += by * by;
        if ((dimension & 3) == 3 && sum > worst)
            return sum;
    }
    return sum;
}

// How far `query` is from a box at the least: in each dimension no more than from any point in it.
double from_box(const double* box, std::span<const double> query, double worst) noexcept {
    const std::size_t dimensions = query.size();
    return summed(dimensions, worst, [&](std::size_t dimension) {
        const double low = box[dimension] - query[dimension],
                     high = query[dimension] - box[dimensions + dimension];
        return std::max({low, high, 0.0});
    });
}

// A box about every `each` of `inner`: points, or boxes already made (a least and a greatest).
std::vector<double> boxes_of(std::span<const double> inner, std::size_t dimensions,
                             std::size_t each, bool points) {
    const std::size_t stride = points ? dimensions : 2 * dimensions;
    const std::size_t count = inner.size() / stride;
    std::vector<double> out;
    out.reserve((count + each - 1) / each * 2 * dimensions);
    for (std::size_t first = 0; first < count; first += each)
        for (const bool greatest : {false, true})
            for (std::size_t dimension = 0; dimension < dimensions; ++dimension) {
                const std::size_t at = dimension + (greatest && !points ? dimensions : 0);
                double value = inner[first * stride + at];
                for (std::size_t one = first + 1; one < std::min(count, first + each); ++one) {
                    const double other = inner[one * stride + at];
                    value = greatest ? std::max(value, other) : std::min(value, other);
                }
                out.push_back(value);
            }
    return out;
}

}  // namespace

bool operator==(const Neighbour&, const Neighbour&) = default;

void Kept::offer(double distance_squared, std::size_t index) noexcept {
    const Neighbour found{index, distance_squared};
    const auto before = [](const Neighbour& one, const Neighbour& other) {
        return one.distance_squared != other.distance_squared
                   ? one.distance_squared < other.distance_squared
                   : one.index < other.index;
    };
    if (full()) {
        if (count_ == 0 || !before(found, out_[count_ - 1]))
            return;
        --count_;  // the worst gives way
    }
    std::size_t at = count_;
    while (at > 0 && before(found, out_[at - 1])) {
        out_[at] = out_[at - 1];
        --at;
    }
    out_[at] = found;
    ++count_;
}

double Kept::beyond() const noexcept {
    if (out_.empty())
        return -1;
    constexpr double endless = std::numeric_limits<double>::infinity();
    return full() ? std::nextafter(out_[count_ - 1].distance_squared, endless) : endless;
}

std::expected<void, std::string> points_check(std::span<const double> points,
                                              std::size_t dimensions) {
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
    return {};
}

std::expected<NearestRuns, std::string> NearestRuns::build(std::span<const double> points,
                                                           std::size_t dimensions) {
    if (auto fits = points_check(points, dimensions); !fits)
        return std::unexpected(std::move(fits.error()));
    NearestRuns out;
    out.numbers_.assign(points.begin(), points.end());
    out.dimensions_ = dimensions;
    out.runs_ = boxes_of(points, dimensions, run, true);
    out.larger_ = boxes_of(out.runs_, dimensions, runs, false);
    return out;
}

std::size_t NearestRuns::nearest(std::span<const double> query, std::span<Neighbour> out,
                                 std::size_t near) const {
    const std::size_t count = size();
    if (query.size() != dimensions_ || out.empty() || count == 0)
        return 0;
    Kept result(out);
    const auto looked = [&](std::size_t box) {
        for (std::size_t index = box * run; index < std::min(count, (box + 1) * run); ++index) {
            const double* point = numbers_.data() + index * dimensions_;
            const double worst = result.beyond();
            const double away = summed(dimensions_, worst, [&](std::size_t dimension) {
                return point[dimension] - query[dimension];
            });
            if (away < worst)
                result.offer(away, index);
        }
    };
    const std::size_t boxes = runs_.size() / (2 * dimensions_), outer_boxes = larger_.size() / (2 * dimensions_);
    const auto outer_away = [&](std::size_t outer, double worst) {
        return from_box(larger_.data() + outer * 2 * dimensions_, query, worst);
    };
    const std::size_t first = std::min(near, count - 1) / run;
    const auto opened = [&](std::size_t outer) {
        for (std::size_t box = outer * runs; box < std::min(boxes, (outer + 1) * runs); ++box) {
            if (box == first)
                continue;
            const double worst = result.beyond();
            if (from_box(runs_.data() + box * 2 * dimensions_, query, worst) < worst)
                looked(box);
        }
    };
    looked(first);
    // The nearest of the larger boxes next: what is found in it passes most of the others over.
    std::size_t nearest = 0;
    double least = std::numeric_limits<double>::infinity();
    for (std::size_t outer = 0; outer < outer_boxes; ++outer)
        if (const double away = outer_away(outer, least); away < least)
            least = away, nearest = outer;
    opened(nearest);
    for (std::size_t outer = 0; outer < outer_boxes; ++outer) {
        const double worst = result.beyond();
        if (outer != nearest && outer_away(outer, worst) < worst)
            opened(outer);
    }
    return result.size();
}

std::size_t nearest_by_search(std::span<const double> points, std::size_t dimensions,
                              std::span<const double> query, std::span<Neighbour> out) {
    if (dimensions == 0 || query.size() != dimensions || out.empty())
        return 0;
    Kept result(out);
    for (std::size_t index = 0; index * dimensions + dimensions <= points.size(); ++index) {
        const double* point = points.data() + index * dimensions;
        result.offer(summed(dimensions, std::numeric_limits<double>::infinity(),
                            [&](std::size_t dimension) { return point[dimension] - query[dimension]; }),
                     index);
    }
    return result.size();
}

}  // namespace mlibs::geom
