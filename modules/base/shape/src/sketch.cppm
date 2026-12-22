// mlibs.shape:sketch — points, lines, arcs and circles held to one another by constraints, solved.
export module mlibs.shape:sketch;

import std;
import mlibs.geom;
import mlibs.math;

export namespace mlibs::shape {

using mlibs::math::Vec2d;

// A sketch's number for an element or a constraint: given once, never again; 0: none.
using Id = std::uint32_t;

enum class Kind : std::uint8_t { point, line, arc, circle };

struct Element {
    Id                id = 0;
    Kind              kind = Kind::point;
    std::array<Id, 3> of{};              // a line's two ends; an arc's middle, start and end; a circle's middle
    Vec2d             at;                // a point's place, as drawn
    double            radius = 0;        // a circle's, as drawn
    bool              clockwise = false; // an arc: which way round from its start to its end
    std::string       name;              // what its wall is called; none: "line-3", "arc-4", "circle-5"
    friend bool operator==(const Element& one, const Element& other) noexcept {
        return one.id == other.id && one.kind == other.kind && one.of == other.of && one.at == other.at && one.radius == other.radius && one.clockwise == other.clockwise && one.name == other.name;
    }
};

enum class Relation : std::uint8_t {
    coincident,  // two points; a point on a line or a circle
    horizontal,  // a line, or two points
    vertical,
    parallel,    // two lines
    equal,       // two lines as long; two circles or arcs as large
    tangent,     // a line and a circle or arc; two circles or arcs
    distance,    // two points, or a point from a line: a value
    radius,      // a circle or arc: a value
    angle,       // from one line to another, counter-clockwise, in degrees: a value
    fixed,       // a point, or both ends of a line, held where drawn
};
[[nodiscard]] std::string_view name_of(Relation relation) noexcept;

// A dimension's number, or the name of the parameter that holds it.
struct Value {
    double      number = 0;
    std::string parameter;
    Value() = default;
    Value(double number_given) : number(number_given) {}
    // (An array, not a pointer: a plain 0 is a number, never a null name.)
    template <std::size_t Length>
    Value(const char (&parameter_given)[Length]) : parameter(parameter_given) {}
    Value(std::string parameter_given) : parameter(std::move(parameter_given)) {}
    friend bool operator==(const Value& one, const Value& other) noexcept { return one.number == other.number && one.parameter == other.parameter; }
};

struct Constraint {
    Id                id = 0;
    Relation          relation = Relation::coincident;
    std::array<Id, 2> of{};  // the second 0 where one element is all
    Value             value;
    friend bool operator==(const Constraint& one, const Constraint& other) noexcept { return one.id == other.id && one.relation == other.relation && one.of == other.of && one.value == other.value; }
};

struct Parameter {
    std::string name;
    double      value = 0;
    friend bool operator==(const Parameter& one, const Parameter& other) noexcept { return one.name == other.name && one.value == other.value; }
};

struct Sketch {
    std::vector<Element>    elements;
    std::vector<Constraint> constraints;
    std::vector<Parameter>  parameters;

    // Each gives the new one's number.
    Id point(Vec2d at, std::string name = {});
    Id line(Id from, Id to, std::string name = {});
    Id arc(Id middle, Id from, Id to, bool clockwise = false, std::string name = {});
    Id circle(Id middle, double radius, std::string name = {});
    Id constrain(Relation relation, Id first, Id second = 0);                 // coincident, level, upright, parallel, equal, tangent
    Id dimension(Relation relation, Value value, Id first, Id second = 0);    // distance, radius, angle: a number or a parameter's name
    void set(std::string_view parameter, double value);  // the parameter made if there is none
    [[nodiscard]] const Element* element(Id id) const noexcept;
    [[nodiscard]] Element*       element(Id id) noexcept;
    [[nodiscard]] Id             next() const noexcept;  // the number the next one gets

    friend bool operator==(const Sketch& one, const Sketch& other) noexcept { return one.elements == other.elements && one.constraints == other.constraints && one.parameters == other.parameters; }
};

// The constraints met, the places nearest what was drawn.
struct Solved {
    Sketch          sketch;       // the sketch with its places (and circles' radii) as solved
    std::size_t     freedom = 0;  // how many ways it can still move (0: fully held)
    std::vector<Id> movable;      // the points that can, and the circles that can grow
};
// Not solved: why and what to do; where constraints cannot all hold, a smallest set of them, each needed for that. Empty:
// no such set was shown — the solve did not get there from where the sketch was drawn, or it is wrong in another way.
struct Unsolved {
    std::string     reason;
    std::vector<Id> contradicting;
};
// How hard a solve tries: the steps it takes from one start, and the further starts, about the drawn places at set distances,
// where the first does not get there. Constraints are called contradicting only where every start settles short of them and
// there were four further starts at least.
struct Effort {
    std::size_t steps = 80;
    std::size_t restarts = 12;
};

// Solves the sketch's constraints: from `from`'s places where given (the last answer, as something is dragged), else from
// the sketch's own, and among all that meet them the one nearest the places drawn. The same input, the same bits
// (+ − × ÷ √ and det::). Met to 10⁻¹⁰ of the sketch's size.
[[nodiscard]] std::expected<Solved, Unsolved> solve(const Sketch& sketch, const Sketch* from = nullptr, Effort effort = {});

// The region its lines, arcs and circles go round: chains closed through shared points (coincident ones too), each circle
// its own contour; where contours cross, what they go round an odd number of times. Each edge is of the part its element
// names (`step` given: "step.name"). Refused, with what to do: a chain left open, a point where three edges meet.
[[nodiscard]] std::expected<mlibs::geom::Region, std::string> region_of(const Sketch& sketch, std::string_view step = {});

}  // namespace mlibs::shape
