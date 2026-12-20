module mlibs.geom.api;

import std;

namespace mlibs::geom {

std::optional<ArcTable> ArcTable::of(std::vector<double> lengths) {
    ArcTable out;
    out.lengths_ = std::move(lengths);
    if (!out.valid()) return std::nullopt;
    return out;
}

double ArcTable::parameter(double distance) const noexcept {
    const std::size_t count = steps();
    if (count == 0) return 0.0;
    const double target = std::clamp(distance, 0.0, length());
    const auto found = std::ranges::upper_bound(lengths_, target);
    const auto index = std::clamp<std::size_t>(static_cast<std::size_t>(found - lengths_.begin()), 1, count);
    const double before = lengths_[index - 1], after = lengths_[index];
    const double share = after > before ? (target - before) / (after - before) : 0.0;
    return (static_cast<double>(index - 1) + std::clamp(share, 0.0, 1.0)) / static_cast<double>(count);
}

bool ArcTable::valid() const noexcept {
    if (lengths_.empty()) return true;
    if (lengths_.front() != 0.0) return false;
    double previous = 0;
    for (const double length : lengths_) {
        if (!std::isfinite(length) || length < previous) return false;
        previous = length;
    }
    return true;
}

}  // namespace mlibs::geom
