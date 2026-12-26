// mlibs.geom.api:turned — a region turned about the y axis, and the round things that are one: a capsule, a cone.
export module mlibs.geom.api:turned;

import std;
import :form;
import :region;

export namespace mlibs::geom {

// The region turned about the y axis, all of it on x ≥ 0 (one across the axis: nothing): the solid its matter sweeps, its
// surfaces its edges', each a part of the edge's name; what lies on the axis sweeps nothing. Closed; as near as a view asks.
[[nodiscard]] std::shared_ptr<const Shape> turned(const Region& region);
// Turned from a profile: a capsule of `radius` about the stretch of the axis from −half_height to half_height (0: a ball),
// parts "lower-cap", "side", "upper-cap"; a cone of `radius` at its foot, `height` high about the middle of the axis,
// parts "base", "side".
[[nodiscard]] std::shared_ptr<const Shape> capsule(double radius, double half_height);
[[nodiscard]] std::shared_ptr<const Shape> cone(double radius, double height);

}  // namespace mlibs::geom
