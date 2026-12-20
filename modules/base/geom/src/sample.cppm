// mlibs.geom:sample — a curve of the plane as a polyline within a stated error: a function's graph, a parametric
// curve. Even steps waste points where the curve is straight and miss what turns between two of them; here each
// chord is split where the curve leaves it by more than the tolerance, so points gather where it bends and a
// feature narrower than a step is found by the probes inside each chord. Where the curve is not finite (a pole,
// a gap in the domain; a stretch not finite at both ends and at its probes is passed over whole) or jumps (its
// chord's middle still at one of its ends at the deepest split), the polyline breaks: a graph of
// tan x is pieces, not lines across its asymptotes. Double precision, a fixed order: the same points everywhere.
export module mlibs.geom.api:sample;

import std;

export namespace mlibs::geom {

struct CurvePoint {
    double x = 0, y = 0;
    double parameter = 0;  // the curve's parameter there (a function's x)
};
struct SampleOptions {
    double        tolerance = 0.25;     // the largest distance of the curve from a chord, in the curve's units
    std::size_t   most_points = 65536;  // a budget: the sampling stops there and says so
    std::uint32_t deepest = 24;         // halvings of the first steps at most
    std::uint32_t first_steps = 32;     // even steps to begin with: what a feature narrower than the domain needs
};
struct SampledCurve {
    std::vector<CurvePoint>  points;
    std::vector<std::size_t> pieces;  // each piece's first point; a piece ends where the next begins
    double worst = 0;                 // the largest distance of the curve from its chord found at the probes
    bool   within = true;             // every chord within the tolerance at its probes (false: the budget ran out)
    std::size_t breaks = 0;           // where the curve was not finite or jumped
};

namespace detail {
struct Probe {
    double x = 0, y = 0;
    bool   finite = false;
};
template <class Curve>
Probe probe(const Curve& at, double parameter) {
    const auto point = at(parameter);
    const double x = static_cast<double>(point.x), y = static_cast<double>(point.y);
    return {x, y, std::isfinite(x) && std::isfinite(y)};
}
// The distance of `point` from the chord `from` → `to` (from the nearer end where the chord has no length).
[[nodiscard]] double off_chord(const Probe& from, const Probe& to, const Probe& point) noexcept;
// How far along the chord `point` is (its projection, 0 at `from`, 1 at `to`), and the chord's length.
[[nodiscard]] double along_chord(const Probe& from, const Probe& to, const Probe& point) noexcept;
[[nodiscard]] double chord_length(const Probe& from, const Probe& to) noexcept;
}  // namespace detail

// `at(parameter)` (any point with x and y) for parameters `from` … `to`.
template <class Curve>
[[nodiscard]] SampledCurve sample_curve(double from, double to, const Curve& at, SampleOptions options = {}) {
    SampledCurve out;
    struct Span {
        double        start, end;
        detail::Probe first, last;
        std::uint32_t depth;
    };
    const auto steps = std::max<std::uint32_t>(options.first_steps, 1);
    const auto parameter_of = [&](std::uint32_t step) { return step == steps ? to : from + (to - from) * static_cast<double>(step) / steps; };
    bool open = false;  // a piece is being drawn
    const auto emit = [&](double parameter, const detail::Probe& point) {
        if (!open) out.pieces.push_back(out.points.size()), open = true;
        out.points.push_back({point.x, point.y, parameter});
    };
    const auto cut = [&] {
        if (open) ++out.breaks;
        open = false;
    };
    std::vector<Span> pending;  // depth first, left to right: the points come out in order
    detail::Probe previous = detail::probe(at, from);
    if (previous.finite) emit(from, previous);
    for (std::uint32_t step = 0; step < steps; ++step) {
        const double start = parameter_of(step), end = parameter_of(step + 1);
        const detail::Probe last = detail::probe(at, end);
        pending.push_back({start, end, previous, last, 0});
        previous = last;
        while (!pending.empty()) {
            const Span span = pending.back();
            pending.pop_back();
            if (out.points.size() >= options.most_points) {
                out.within = false;
                pending.clear();
                break;
            }
            const double middle = span.start + (span.end - span.start) * 0.5;
            const detail::Probe centre = detail::probe(at, middle);
            const bool ends = span.first.finite && span.last.finite;
            if (!span.first.finite && !span.last.finite && !centre.finite &&
                !detail::probe(at, span.start + (span.end - span.start) * 0.25).finite &&
                !detail::probe(at, span.start + (span.end - span.start) * 0.75).finite) {
                cut();  // a gap: not finite at its ends and at every probe
                continue;
            }
            double away = 0;
            if (ends && centre.finite) {
                // Probes at a quarter, the middle and three quarters (and at 0.38, off the symmetric ones).
                away = detail::off_chord(span.first, span.last, centre);
                for (const double share : {0.25, 0.38196601125010515, 0.75}) {
                    const detail::Probe inside = detail::probe(at, span.start + (span.end - span.start) * share);
                    away = inside.finite ? std::max(away, detail::off_chord(span.first, span.last, inside)) : std::numeric_limits<double>::infinity();
                }
            }
            // A jump: the chord is crossed in no time — its middle sits at one end of it (a continuous curve's
            // middle, once the chord is nearly straight, is well inside it); shorter than the tolerance, no one sees it.
            const bool jumps = ends && centre.finite && detail::chord_length(span.first, span.last) > options.tolerance &&
                               [&] { const double share = detail::along_chord(span.first, span.last, centre); return share < 0.02 || share > 0.98; }();
            const bool fine = ends && centre.finite && away <= options.tolerance && !jumps;
            if (fine) {
                out.worst = std::max(out.worst, away);
                emit(span.end, span.last);
                continue;
            }
            if (span.depth >= options.deepest || !(middle > span.start && middle < span.end)) {
                // As deep as it goes: a jump or a gap; the next point begins a new piece.
                cut();
                if (span.last.finite) emit(span.end, span.last);
                continue;
            }
            pending.push_back({middle, span.end, centre, span.last, span.depth + 1});
            pending.push_back({span.start, middle, span.first, centre, span.depth + 1});
        }
        if (!out.within) break;
    }
    return out;
}

// A function's graph: (x, f(x)) for x in `from` … `to`.
template <class Function>
[[nodiscard]] SampledCurve sample_function(double from, double to, const Function& function, SampleOptions options = {}) {
    struct Point {
        double x, y;
    };
    return sample_curve(from, to, [&](double x) { return Point{x, static_cast<double>(function(x))}; }, options);
}

}  // namespace mlibs::geom
