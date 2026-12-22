// mlibs.shape:steps — one list of steps to a region or a plate, and what is measured on it.
export module mlibs.shape:steps;

import std;
import mlibs.geom;
import mlibs.math;
import :sketch;

export namespace mlibs::shape {

// What one step draws, and how it is combined with what the steps before made (the first: with nothing).
struct Step {
    std::variant<Sketch, mlibs::geom::Region> drawn;
    mlibs::geom::Combine                      how = mlibs::geom::Combine::unite;
    std::string                               name;  // put before its sketch's parts' names: "holes.circle-4"
};
struct Steps {
    std::vector<Step>      steps;
    std::vector<Parameter> parameters;  // for every sketch; a sketch's own of one name gives way to these
    Value                  thickness;   // 0: flat
    // A dimension changed: the parameter here, made if there is none.
    void set(std::string_view parameter, double value);
};

// What the steps make: flat at thickness 0, a plate else. Its faces are "top", "bottom" and each part of the region, the
// wall along its edges; a part is called by the sketch element it was drawn with, so it is the same face when a dimension
// changes.
struct Evaluated {
    mlibs::geom::Region region;
    double              thickness = 0;
    std::vector<Solved> sketches;  // one for each step that is a sketch, in order: its places, what can still move
    [[nodiscard]] std::shared_ptr<const mlibs::geom::Shape> shape() const { return mlibs::geom::shape_of(region, thickness); }
};
// The sketches solved (from `from`'s answers where given), their regions combined in order. Refused: the reason, with the
// step, and the constraints of a sketch that cannot all hold.
[[nodiscard]] std::expected<Evaluated, Unsolved> evaluate(const Steps& steps, const Evaluated* from = nullptr);

// ── measures, on the exact edges ──
[[nodiscard]] double             area(const Evaluated& part);      // of its face
[[nodiscard]] double             volume(const Evaluated& part);
[[nodiscard]] mlibs::math::Vec3d centroid(const Evaluated& part);  // the face's in x and y, half the thickness in z
// A round part's radius and the middle of its circle ("hole-1"). Refused: no such part, or not all of it on one circle.
[[nodiscard]] std::expected<double, std::string> radius(const Evaluated& part, std::string_view face);
[[nodiscard]] std::expected<Vec2d, std::string>  middle(const Evaluated& part, std::string_view face);
// The shortest way between two faces, and its ends in the plane: between walls, along their edges; "top" to "bottom", the
// thickness; a wall to a face it bounds, nothing.
[[nodiscard]] std::expected<mlibs::geom::Between, std::string> distance(const Evaluated& part, std::string_view one, std::string_view other);

}  // namespace mlibs::shape
