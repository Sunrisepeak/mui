module mlibs.geom.api;

import std;

namespace mlibs::geom::detail {

double off_chord(const Probe& from, const Probe& to, const Probe& point) noexcept {
    const double across = to.x - from.x, up = to.y - from.y;
    const double square = across * across + up * up;
    const double from_x = point.x - from.x, from_y = point.y - from.y;
    if (!(square > 0)) return std::sqrt(from_x * from_x + from_y * from_y);
    // Beyond an end of the chord, the distance from that end.
    const double along = (from_x * across + from_y * up) / square;
    if (along < 0) return std::sqrt(from_x * from_x + from_y * from_y);
    if (along > 1) {
        const double to_x = point.x - to.x, to_y = point.y - to.y;
        return std::sqrt(to_x * to_x + to_y * to_y);
    }
    return std::abs(from_x * up - from_y * across) / std::sqrt(square);
}

double along_chord(const Probe& from, const Probe& to, const Probe& point) noexcept {
    const double across = to.x - from.x, up = to.y - from.y;
    const double square = across * across + up * up;
    if (!(square > 0)) return 0.5;
    return ((point.x - from.x) * across + (point.y - from.y) * up) / square;
}

double chord_length(const Probe& from, const Probe& to) noexcept {
    const double across = to.x - from.x, up = to.y - from.y;
    return std::sqrt(across * across + up * up);
}

}  // namespace mlibs::geom::detail
