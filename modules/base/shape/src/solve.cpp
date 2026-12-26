// mlibs.shape's solver (`:sketch`): each constraint as equations in the points' places and the circles' radii, their slopes
// exact (numbers that carry their derivatives), solved part by part (what no constraint joins is solved alone) by damped
// steps of least length (Levenberg and Marquardt), then moved, keeping them met, toward the places drawn. A set that cannot
// all hold is found by leaving constraints out one at a time and keeping those without which the rest hold.
module mlibs.shape;

import std;
import mlibs.geom;
import mlibs.math;
import mlibs.message;

namespace mlibs::shape {

namespace text = mlibs::message;

namespace {

namespace det = mlibs::math::det;

// A number and its derivatives by up to eight unknowns.
struct Slope {
    double                value = 0;
    std::array<double, 8> by{};
};
Slope operator+(const Slope& left, const Slope& right) noexcept {
    Slope out{left.value + right.value, {}};
    for (std::size_t at = 0; at < 8; ++at) out.by[at] = left.by[at] + right.by[at];
    return out;
}
Slope operator-(const Slope& left, const Slope& right) noexcept {
    Slope out{left.value - right.value, {}};
    for (std::size_t at = 0; at < 8; ++at) out.by[at] = left.by[at] - right.by[at];
    return out;
}
Slope operator*(const Slope& left, const Slope& right) noexcept {
    Slope out{left.value * right.value, {}};
    for (std::size_t at = 0; at < 8; ++at) out.by[at] = left.by[at] * right.value + left.value * right.by[at];
    return out;
}
Slope operator/(const Slope& left, const Slope& right) noexcept {
    const double divisor = std::abs(right.value) > 1e-300 ? right.value : 1e-300;
    Slope out{left.value / divisor, {}};
    for (std::size_t at = 0; at < 8; ++at) out.by[at] = (left.by[at] - out.value * right.by[at]) / divisor;
    return out;
}
// The square root, its slope held where the root is nothing (two places at one).
Slope root(const Slope& square) noexcept {
    Slope out{std::sqrt(std::max(square.value, 0.0)), {}};
    if (out.value > 0)
        for (std::size_t at = 0; at < 8; ++at) out.by[at] = square.by[at] / (2 * out.value);
    else
        for (std::size_t at = 0; at < 8; ++at) out.by[at] = square.by[at] != 0 ? 1.0 : 0.0;
    return out;
}
struct Place {
    Slope x, y;
};
Place operator-(const Place& left, const Place& right) noexcept { return {left.x - right.x, left.y - right.y}; }
Slope dot(const Place& left, const Place& right) noexcept { return left.x * right.x + left.y * right.y; }
Slope cross(const Place& left, const Place& right) noexcept { return left.x * right.y - left.y * right.x; }
Slope long_of(const Place& left) noexcept { return root(dot(left, left)); }

enum class Form : std::uint8_t {
    across, up,          // x, y of one point less another's
    on_line, on_circle,  // a point on a line, on a circle
    parallel, as_long, as_large,
    touching_line, touching_circles,
    apart, from_line, radius, angle,
    round,  // an arc's end as far from its middle as its start
    held,   // an unknown where it was drawn
};

// Where a circle's or an arc's radius comes from: its own unknown, or its middle and start.
struct Equation {
    Form                        form;
    std::array<std::uint32_t, 8> unknown{};  // which unknowns its eight places are
    std::uint8_t                count = 0;
    bool                        first_circle = false, second_circle = false;
    double                      side = 1;    // which side, or whether outside (+1) or within (0) for circles
    double                      target = 0;  // a dimension's value
    std::size_t                 constraint = std::numeric_limits<std::size_t>::max();  // none: an arc's own
};

Slope value_of(const Equation& equation, std::span<const double> x, double size) noexcept {
    std::array<Slope, 8> u{};
    for (std::uint8_t at = 0; at < equation.count; ++at) u[at] = {x[equation.unknown[at]], {}}, u[at].by[at] = 1;
    const auto place = [&](std::size_t at) { return Place{u[at], u[at + 1]}; };
    const auto constant = [](double number) { return Slope{number, {}}; };
    // A circle's radius is one unknown; an arc's, how far its start is from its middle (four). After it, `after`.
    const auto radius = [&](bool circle, std::size_t at, std::size_t& after) {
        after = at + (circle ? 1 : 4);
        return circle ? u[at] : long_of(place(at + 2) - place(at));
    };
    switch (equation.form) {
    case Form::across: return u[0] - u[2];
    case Form::up: return u[1] - u[3];
    case Form::on_line: {
        const Place way = place(4) - place(2);
        return cross(way, place(0) - place(2)) / long_of(way);
    }
    // The point, the middle, then the circle's radius or the arc's start.
    case Form::on_circle: return long_of(place(0) - place(2)) - (equation.first_circle ? u[4] : long_of(place(4) - place(2)));
    case Form::parallel: {
        const Place way = place(2) - place(0);
        return cross(way, place(6) - place(4)) / long_of(way);
    }
    case Form::as_long: return long_of(place(2) - place(0)) - long_of(place(6) - place(4));
    case Form::as_large: {
        std::size_t next = 0, last = 0;
        const Slope first = radius(equation.first_circle, 0, next), second = radius(equation.second_circle, next, last);
        return first - second;
    }
    case Form::touching_line: {
        const Place way = place(2) - place(0);
        const Slope off = cross(way, place(4) - place(0)) / long_of(way);
        return constant(equation.side) * off - (equation.first_circle ? u[6] : long_of(place(6) - place(4)));
    }
    case Form::touching_circles: {
        // middle, radius (circle: 1 unknown; arc: start, 2), twice.
        const Slope first = equation.first_circle ? u[2] : long_of(place(2) - place(0));
        const std::size_t next = equation.first_circle ? 3 : 4;
        const Slope second = equation.second_circle ? u[next + 2] : long_of(place(next + 2) - place(next));
        const Slope far = long_of(place(next) - place(0));
        if (equation.side == 0) return far - (first + second);
        return far - constant(equation.side) * (first - second);
    }
    case Form::apart: return long_of(place(2) - place(0)) - constant(equation.target);
    case Form::from_line: {
        const Place way = place(4) - place(2);
        return constant(equation.side) * cross(way, place(0) - place(2)) / long_of(way) - constant(equation.target);
    }
    case Form::radius: {
        const Slope held = equation.first_circle ? u[0] : long_of(place(2) - place(0));
        return held - constant(equation.target);
    }
    case Form::angle: {
        const Place first = place(2) - place(0), second = place(6) - place(4);
        const Slope sine = cross(first, second), cosine = dot(first, second);
        double off = det::atan2(sine.value, cosine.value) - equation.target;
        while (off > det::pi) off -= det::two_pi;
        while (off <= -det::pi) off += det::two_pi;
        const double square = std::max(sine.value * sine.value + cosine.value * cosine.value, 1e-300);
        Slope out{off * size, {}};
        for (std::size_t at = 0; at < 8; ++at) out.by[at] = (cosine.value * sine.by[at] - sine.value * cosine.by[at]) / square * size;
        return out;
    }
    case Form::round: return long_of(place(4) - place(0)) - long_of(place(2) - place(0));
    case Form::held: return u[0] - constant(equation.target);
    }
    return {};
}

// Unknowns of one joined part and the equations on them; the unknowns numbered within it.
struct System {
    std::vector<Equation> equations;
    std::vector<double>   x, drawn;  // where to start, and what to stay near
    double                size = 1;

    struct Row {
        std::vector<std::pair<std::size_t, double>> at;  // (unknown, slope), each unknown once
        double                                      value = 0;
    };
    // The equations at a place, with their slopes.
    [[nodiscard]] std::vector<Row> rows(std::span<const double> at) const {
        std::vector<Row> out(equations.size());
        for (std::size_t which = 0; which < equations.size(); ++which) {
            const Equation& equation = equations[which];
            const Slope slope = value_of(equation, at, size);
            Row& row = out[which];
            for (std::uint8_t local = 0; local < equation.count; ++local) {
                if (slope.by[local] == 0) continue;
                const auto found = std::ranges::find(row.at, equation.unknown[local], &std::pair<std::size_t, double>::first);
                if (found == row.at.end()) row.at.emplace_back(equation.unknown[local], slope.by[local]);
                else found->second += slope.by[local];
            }
            row.value = slope.value;
        }
        return out;
    }
    [[nodiscard]] double worst(std::span<const double> at) const noexcept {
        double out = 0;
        for (const Equation& equation : equations) out = std::max(out, std::abs(value_of(equation, at, size).value));
        return out;
    }
    [[nodiscard]] double sum_of_squares(std::span<const double> at) const noexcept {
        double out = 0;
        for (const Equation& equation : equations) {
            const double value = value_of(equation, at, size).value;
            out += value * value;
        }
        return out;
    }
    // The step of least length that meets the equations' straight lines, `toward` first taken: δ = d − Jᵀ(JJᵀ + λ)⁻¹(f + J d).
    [[nodiscard]] std::vector<double> step(const std::vector<Row>& rows_at, std::span<const double> toward, double damping) const {
        const std::size_t count = rows_at.size(), unknowns = x.size();
        std::vector<double> matrix(count * count, 0.0), right(count, 0.0);
        std::vector<std::vector<std::pair<std::size_t, double>>> columns(unknowns);
        for (std::size_t row = 0; row < count; ++row) {
            right[row] = rows_at[row].value;
            for (const auto& [unknown, value] : rows_at[row].at) {
                columns[unknown].emplace_back(row, value);
                if (!toward.empty()) right[row] += value * toward[unknown];
            }
        }
        for (const auto& column : columns)
            for (const auto& [one, first] : column)
                for (const auto& [other, second] : column) matrix[one * count + other] += first * second;
        for (std::size_t row = 0; row < count; ++row) matrix[row * count + row] += damping;
        // Cholesky, in place; a pivot that is nothing (two equations that say one thing) takes its row out.
        for (std::size_t column = 0; column < count; ++column) {
            double pivot = matrix[column * count + column];
            for (std::size_t before = 0; before < column; ++before) pivot -= matrix[column * count + before] * matrix[column * count + before];
            const bool nothing = !(pivot > 1e-13);
            const double diagonal = nothing ? 1 : std::sqrt(pivot);
            matrix[column * count + column] = diagonal;
            for (std::size_t row = column + 1; row < count; ++row) {
                double value = matrix[row * count + column];
                if (value != 0 || column) {
                    for (std::size_t before = 0; before < column; ++before) value -= matrix[row * count + before] * matrix[column * count + before];
                }
                matrix[row * count + column] = nothing ? 0 : value / diagonal;
            }
            if (nothing) right[column] = 0;
        }
        for (std::size_t row = 0; row < count; ++row) {
            for (std::size_t before = 0; before < row; ++before) right[row] -= matrix[row * count + before] * right[before];
            right[row] /= matrix[row * count + row];
        }
        for (std::size_t row = count; row-- > 0;) {
            for (std::size_t after = row + 1; after < count; ++after) right[row] -= matrix[after * count + row] * right[after];
            right[row] /= matrix[row * count + row];
        }
        std::vector<double> out(unknowns, 0.0);
        if (!toward.empty()) std::ranges::copy(toward, out.begin());
        for (std::size_t row = 0; row < count; ++row)
            for (const auto& [unknown, value] : rows_at[row].at) out[unknown] -= value * right[row];
        return out;
    }
    // From `at`, to where the equations hold: damped steps, the damping eased as they help. Whether they hold.
    bool meet(std::vector<double>& at, int rounds) const {
        double damping = 1e-6, squares = sum_of_squares(at);
        for (int round = 0; round < rounds; ++round) {
            if (worst(at) <= 1e-13 * size) return true;
            const std::vector<double> move = step(rows(at), {}, damping);
            std::vector<double> next = at;
            for (std::size_t unknown = 0; unknown < next.size(); ++unknown) next[unknown] += move[unknown];
            const double after = sum_of_squares(next);
            if (after < squares) {
                at = std::move(next), squares = after, damping = std::max(damping * 0.1, 1e-10);
            } else {
                damping *= 16;
                if (damping > 1e8) break;
            }
        }
        return worst(at) <= 1e-10 * size;
    }
    // Whether `at` is as good as anything near it: the slope of the sum of squares gone, the equations still not met.
    [[nodiscard]] bool settled(std::span<const double> at) const {
        std::vector<double> slope(at.size(), 0.0);
        double most = 0;
        for (const Equation& equation : equations) {
            const Slope found = value_of(equation, at, size);
            most = std::max(most, std::abs(found.value));
            for (std::uint8_t local = 0; local < equation.count; ++local) slope[equation.unknown[local]] += found.value * found.by[local];
        }
        double steepest = 0;
        for (const double each : slope) steepest = std::max(steepest, std::abs(each));
        return steepest <= 1e-5 * most;
    }
    // Which side of a line, or outside or within a circle, as the places `at` have it.
    void take_sides(std::span<const double> at) {
        for (Equation& equation : equations) {
            const auto value = [&](std::size_t local) { return at[equation.unknown[local]]; };
            const auto side = [&](std::size_t line, std::size_t point) {
                return (value(line + 2) - value(line)) * (value(point + 1) - value(line + 1)) - (value(line + 3) - value(line + 1)) * (value(point) - value(line)) < 0 ? -1.0 : 1.0;
            };
            if (equation.form == Form::touching_line) equation.side = side(0, 4);
            else if (equation.form == Form::from_line) equation.side = side(2, 0);
            else if (equation.form == Form::touching_circles) equation.side = equation.side == 0 ? 1.0 : 0.0;  // the other way
        }
    }
    // Whether the radii are radii: a circle's own unknown above 0.
    std::vector<std::size_t> radii;
    [[nodiscard]] bool sound(std::span<const double> at) const noexcept {
        return std::ranges::all_of(radii, [&](std::size_t unknown) { return at[unknown] > 0; });
    }
    // What came of the attempts: held, or not, and whether every one of them settled short.
    struct Outcome {
        bool solved = false, stuck = true;
    };
    // Solves from `x`; where that does not get there, from further places about the drawn ones, at set distances, some with
    // the other sides. The first that holds is kept, moved toward the drawn places.
    Outcome attempt(const Effort& effort, double reference) {
        const std::vector<double> given = x;
        const std::vector<Equation> sides = equations;
        Outcome out;
        for (std::size_t round = 0; round <= effort.restarts; ++round) {
            x = given;
            equations = sides;
            if (round) {
                constexpr std::array<double, 4> spreads{1e-3, 0.03, 0.25, 1.0};
                const double spread = spreads[(round - 1) % spreads.size()] * reference;
                for (std::size_t unknown = 0; unknown < x.size(); ++unknown)
                    x[unknown] = drawn[unknown] + (mlibs::math::unit53(mlibs::math::mix64(round * mlibs::math::golden + unknown)) - 0.5) * 2 * spread;
                if (round > spreads.size()) take_sides(x);
            }
            if (solve(effort.steps)) {
                out.solved = true;
                return out;
            }
            out.stuck = out.stuck && settled(x) && sound(x);
        }
        x = given;
        equations = sides;
        return out;
    }
    // Solves from `x`, then toward `drawn` among what holds.
    bool solve(std::size_t steps) {
        if (!meet(x, static_cast<int>(steps)) || !sound(x)) return false;
        const auto far = [&](const std::vector<double>& at) {
            double out = 0;
            for (std::size_t unknown = 0; unknown < at.size(); ++unknown) out += (at[unknown] - drawn[unknown]) * (at[unknown] - drawn[unknown]);
            return out;
        };
        for (int round = 0; round < 24; ++round) {
            std::vector<double> toward(x.size());
            for (std::size_t unknown = 0; unknown < x.size(); ++unknown) toward[unknown] = drawn[unknown] - x[unknown];
            const std::vector<double> move = step(rows(x), toward, 1e-12);
            double length = 0;
            for (const double each : move) length = std::max(length, std::abs(each));
            if (length <= 1e-12 * size) break;
            std::vector<double> next = x;
            for (std::size_t unknown = 0; unknown < x.size(); ++unknown) next[unknown] += move[unknown];
            if (!meet(next, 24) || !sound(next) || !(far(next) < far(x) - 1e-24 * size * size)) break;
            x = std::move(next);
        }
        return true;
    }
    // Which unknowns can still move: elimination, a row at a time; a row's largest slope is its pivot. Returns the number of
    // ways left.
    std::size_t movable(std::vector<bool>& can) const {
        const std::size_t unknowns = x.size();
        const std::vector<Row> found = rows(x);
        std::vector<std::vector<double>> reduced;
        std::vector<std::size_t> pivots;
        for (const Row& row : found) {
            std::vector<double> dense(unknowns, 0.0);
            double square = 0;
            for (const auto& [unknown, value] : row.at) square += value * value;
            for (const auto& [unknown, value] : row.at) dense[unknown] = value / std::sqrt(square);
            for (std::size_t at = 0; at < reduced.size(); ++at)
                if (const double factor = dense[pivots[at]]; factor != 0)
                    for (std::size_t column = 0; column < unknowns; ++column) dense[column] -= factor * reduced[at][column];
            std::size_t best = 0;
            for (std::size_t column = 1; column < unknowns; ++column)
                if (std::abs(dense[column]) > std::abs(dense[best])) best = column;
            if (unknowns == 0 || !(std::abs(dense[best]) > 1e-8)) continue;  // says nothing the others do not
            const double scale = 1 / dense[best];
            for (double& value : dense) value *= scale;
            for (std::vector<double>& other : reduced)
                if (const double factor = other[best]; factor != 0)
                    for (std::size_t column = 0; column < unknowns; ++column) other[column] -= factor * dense[column];
            reduced.push_back(std::move(dense)), pivots.push_back(best);
        }
        std::vector<bool> held(unknowns, false);
        for (const std::size_t pivot : pivots) held[pivot] = true;
        can.assign(unknowns, false);
        for (std::size_t unknown = 0; unknown < unknowns; ++unknown) can[unknown] = !held[unknown];
        for (std::size_t at = 0; at < reduced.size(); ++at)
            for (std::size_t column = 0; column < unknowns; ++column)
                if (!held[column] && std::abs(reduced[at][column]) > 1e-8) can[pivots[at]] = true;
        return unknowns - pivots.size();
    }
};

// The sketch's unknowns and equations, or what is wrong with it.
struct Unknowns {
    std::vector<double>   drawn, start;
    std::vector<Id>       owner;  // the element each unknown is of
    std::vector<bool>     radius; // whether each is a circle's radius
    std::vector<Equation> equations;
    std::map<Id, std::uint32_t> first;  // a point's x (its y next), a circle's radius
    double                size = 1;
};

std::expected<Unknowns, Unsolved> unknowns_of(const Sketch& sketch, const Sketch* from) {
    const auto refused = [](Id id, std::string reason) { return std::unexpected(Unsolved{std::move(reason), {id}}); };
    Unknowns out;
    std::set<Id> ids;
    for (const Element& element : sketch.elements)
        if (element.id == 0 || !ids.insert(element.id).second) return refused(element.id, text::format("element {}: each element and constraint has a number of its own above 0", element.id));
    for (const Constraint& constraint : sketch.constraints)
        if (constraint.id == 0 || !ids.insert(constraint.id).second) return refused(constraint.id, text::format("constraint {}: each element and constraint has a number of its own above 0", constraint.id));
    Vec2d low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()}, high{-low.x, -low.y};
    double widest = 0;
    for (const Element& element : sketch.elements) {
        if (element.kind == Kind::point) {
            if (!std::isfinite(element.at.x) || !std::isfinite(element.at.y)) return refused(element.id, text::format("point {}: a place that is not a number", element.id));
            low = {std::min(low.x, element.at.x), std::min(low.y, element.at.y)}, high = {std::max(high.x, element.at.x), std::max(high.y, element.at.y)};
            out.first[element.id] = static_cast<std::uint32_t>(out.drawn.size());
            const Element* before = from ? from->element(element.id) : nullptr;
            const Vec2d start = before && before->kind == Kind::point ? before->at : element.at;
            out.drawn.insert(out.drawn.end(), {element.at.x, element.at.y});
            out.start.insert(out.start.end(), {start.x, start.y});
            out.owner.insert(out.owner.end(), {element.id, element.id});
            out.radius.insert(out.radius.end(), {false, false});
        } else if (element.kind == Kind::circle) {
            if (!(element.radius > 0) || !std::isfinite(element.radius)) return refused(element.id, text::format("circle {}: a radius above 0", element.id));
            widest = std::max(widest, element.radius);
            out.first[element.id] = static_cast<std::uint32_t>(out.drawn.size());
            const Element* before = from ? from->element(element.id) : nullptr;
            out.drawn.push_back(element.radius);
            out.start.push_back(before && before->kind == Kind::circle ? before->radius : element.radius);
            out.owner.push_back(element.id);
            out.radius.push_back(true);
        }
    }
    out.size = std::max({high.x - low.x, high.y - low.y, widest});
    if (!(out.size > 0) || !std::isfinite(out.size)) out.size = 1;

    const auto is = [&](Id id, Kind kind) {
        const Element* element = sketch.element(id);
        return element && element->kind == kind;
    };
    for (const Element& element : sketch.elements) {
        const std::size_t ends = element.kind == Kind::line ? 2 : element.kind == Kind::arc ? 3 : element.kind == Kind::circle ? 1 : 0;
        for (std::size_t at = 0; at < ends; ++at)
            if (!is(element.of[at], Kind::point)) return refused(element.id, text::format("element {}: it names {} which is not a point", element.id, element.of[at]));
        if (element.kind == Kind::line && element.of[0] == element.of[1]) return refused(element.id, text::format("line {}: from a point to itself", element.id));
        if (element.kind == Kind::arc && (element.of[1] == element.of[2] || element.of[0] == element.of[1])) return refused(element.id, text::format("arc {}: a middle, a start and an end, three points (a whole circle is a circle)", element.id));
    }

    // Unknowns as equations take them.
    const auto xy = [&](Id point) { return std::array<std::uint32_t, 2>{out.first.at(point), out.first.at(point) + 1}; };
    const auto add = [](Equation& equation, std::initializer_list<std::uint32_t> unknowns) {
        for (const std::uint32_t each : unknowns) equation.unknown[equation.count++] = each;
    };
    const auto point = [&](Equation& equation, Id id) {
        const auto [x, y] = xy(id);
        add(equation, {x, y});
    };
    const auto line = [&](Equation& equation, const Element& element) { point(equation, element.of[0]), point(equation, element.of[1]); };
    // A circle's or an arc's middle, then its radius: its own unknown, or the start.
    const auto bow = [&](Equation& equation, const Element& element) {
        point(equation, element.of[0]);
        if (element.kind == Kind::circle) add(equation, {out.first.at(element.id)});
        else point(equation, element.of[1]);
    };
    const auto drawn_at = [&](Id id) { return sketch.element(id)->at; };
    const auto side_of = [&](const Element& line_of, Vec2d place) {
        const Vec2d begin = drawn_at(line_of.of[0]), end = drawn_at(line_of.of[1]);
        return (end.x - begin.x) * (place.y - begin.y) - (end.y - begin.y) * (place.x - begin.x) < 0 ? -1.0 : 1.0;
    };
    const auto radius_drawn = [&](const Element& element) {
        if (element.kind == Kind::circle) return element.radius;
        const Vec2d middle = drawn_at(element.of[0]), start = drawn_at(element.of[1]);
        return std::sqrt((start.x - middle.x) * (start.x - middle.x) + (start.y - middle.y) * (start.y - middle.y));
    };
    for (const Element& element : sketch.elements) {
        if (element.kind != Kind::arc) continue;
        Equation equation{.form = Form::round};
        point(equation, element.of[0]), point(equation, element.of[1]), point(equation, element.of[2]);
        out.equations.push_back(equation);
    }
    for (std::size_t which = 0; which < sketch.constraints.size(); ++which) {
        const Constraint& constraint = sketch.constraints[which];
        const Element *first = sketch.element(constraint.of[0]), *second = constraint.of[1] ? sketch.element(constraint.of[1]) : nullptr;
        const std::string_view called = name_of(constraint.relation);
        const auto wrong = [&](std::string_view takes) { return refused(constraint.id, text::format("constraint {} ({}): it takes {}", constraint.id, called, takes)); };
        if (!first || (constraint.of[1] && !second)) return refused(constraint.id, text::format("constraint {} ({}): it names an element that is not there", constraint.id, called));
        double target = constraint.value.number;
        if (!constraint.value.parameter.empty()) {
            const auto found = std::ranges::find(sketch.parameters, constraint.value.parameter, &Parameter::name);
            if (found == sketch.parameters.end()) return refused(constraint.id, text::format("constraint {} ({}): there is no parameter \"{}\": set it", constraint.id, called, constraint.value.parameter));
            target = found->value;
        }
        if (!std::isfinite(target)) return refused(constraint.id, text::format("constraint {} ({}): a value that is not a number", constraint.id, called));
        const auto is_line = [](const Element* element) { return element && element->kind == Kind::line; };
        const auto is_point = [](const Element* element) { return element && element->kind == Kind::point; };
        const auto is_bow = [](const Element* element) { return element && (element->kind == Kind::circle || element->kind == Kind::arc); };
        Equation equation{.form = Form::across, .constraint = which};
        const auto keep = [&] { out.equations.push_back(equation); };
        switch (constraint.relation) {
        case Relation::coincident:
            if (is_point(second) && !is_point(first)) std::swap(first, second);
            if (is_point(first) && is_point(second)) {
                point(equation, first->id), point(equation, second->id);
                keep();
                equation.form = Form::up, keep();
            } else if (is_point(first) && is_line(second)) {
                equation.form = Form::on_line, point(equation, first->id), line(equation, *second), keep();
            } else if (is_point(first) && is_bow(second)) {
                equation.form = Form::on_circle, equation.first_circle = second->kind == Kind::circle;
                point(equation, first->id), bow(equation, *second), keep();
            } else {
                return wrong("two points, or a point and a line or circle");
            }
            break;
        case Relation::horizontal:
        case Relation::vertical:
            equation.form = constraint.relation == Relation::horizontal ? Form::up : Form::across;
            if (is_line(first) && !second) line(equation, *first);
            else if (is_point(first) && is_point(second)) point(equation, first->id), point(equation, second->id);
            else return wrong("a line, or two points");
            keep();
            break;
        case Relation::parallel:
            if (!is_line(first) || !is_line(second)) return wrong("two lines");
            equation.form = Form::parallel, line(equation, *first), line(equation, *second), keep();
            break;
        case Relation::equal:
            if (is_line(first) && is_line(second)) {
                equation.form = Form::as_long, line(equation, *first), line(equation, *second), keep();
            } else if (is_bow(first) && is_bow(second)) {
                equation.form = Form::as_large;
                equation.first_circle = first->kind == Kind::circle, equation.second_circle = second->kind == Kind::circle;
                // Each radius: a circle's own, or an arc's middle and start.
                for (const Element* element : {first, second}) {
                    if (element->kind == Kind::circle) add(equation, {out.first.at(element->id)});
                    else point(equation, element->of[0]), point(equation, element->of[1]);
                }
                keep();
            } else {
                return wrong("two lines, or two circles or arcs");
            }
            break;
        case Relation::tangent:
            if (is_bow(first) && is_line(second)) std::swap(first, second);
            if (is_line(first) && is_bow(second)) {
                equation.form = Form::touching_line, equation.first_circle = second->kind == Kind::circle;
                equation.side = side_of(*first, drawn_at(second->of[0]));
                line(equation, *first), bow(equation, *second), keep();
            } else if (is_bow(first) && is_bow(second)) {
                equation.form = Form::touching_circles;
                equation.first_circle = first->kind == Kind::circle, equation.second_circle = second->kind == Kind::circle;
                const Vec2d first_middle = drawn_at(first->of[0]), second_middle = drawn_at(second->of[0]);
                const double far = std::sqrt((second_middle.x - first_middle.x) * (second_middle.x - first_middle.x) + (second_middle.y - first_middle.y) * (second_middle.y - first_middle.y)), first_radius = radius_drawn(*first), second_radius = radius_drawn(*second);
                // Outside one another, or one within the other: whichever was drawn nearer.
                equation.side = std::abs(far - (first_radius + second_radius)) <= std::abs(far - std::abs(first_radius - second_radius)) ? 0.0 : (first_radius >= second_radius ? 1.0 : -1.0);
                bow(equation, *first), bow(equation, *second), keep();
            } else {
                return wrong("a line and a circle or arc, or two circles or arcs");
            }
            break;
        case Relation::distance:
            if (target < 0) return refused(constraint.id, text::format("constraint {} (distance): {} is below 0", constraint.id, target));
            equation.target = target;
            if (is_line(first) && is_point(second)) std::swap(first, second);
            if (is_point(first) && is_point(second)) {
                equation.form = Form::apart, point(equation, first->id), point(equation, second->id), keep();
            } else if (is_point(first) && is_line(second)) {
                equation.form = Form::from_line, equation.side = side_of(*second, first->at);
                point(equation, first->id), line(equation, *second), keep();
            } else {
                return wrong("two points, or a point and a line");
            }
            break;
        case Relation::radius:
            if (!is_bow(first) || second) return wrong("a circle or an arc");
            if (!(target > 0)) return refused(constraint.id, text::format("constraint {} (radius): {} is not above 0", constraint.id, target));
            equation.form = Form::radius, equation.target = target, equation.first_circle = first->kind == Kind::circle;
            if (first->kind == Kind::circle) add(equation, {out.first.at(first->id)});
            else point(equation, first->of[0]), point(equation, first->of[1]);
            keep();
            break;
        case Relation::fixed: {
            if (!(is_point(first) || is_line(first)) || second) return wrong("a point or a line");
            std::vector<Id> points{first->id};
            if (first->kind == Kind::line) points = {first->of[0], first->of[1]};
            for (const Id id : points)
                for (std::uint32_t axis = 0; axis < 2; ++axis) {
                    equation = {.form = Form::held, .target = axis ? drawn_at(id).y : drawn_at(id).x, .constraint = which};
                    add(equation, {out.first.at(id) + axis});
                    keep();
                }
            break;
        }
        case Relation::angle:
            if (!is_line(first) || !is_line(second)) return wrong("two lines");
            equation.form = Form::angle, equation.target = target * det::pi / 180;
            line(equation, *first), line(equation, *second), keep();
            break;
        }
    }
    return out;
}

// The equations and unknowns that are joined, as systems of their own, unknowns renumbered.
struct Joined {
    System                     system;
    std::vector<std::uint32_t> unknown;  // the whole's numbers of its unknowns
};
std::vector<Joined> joined_parts(const Unknowns& all, std::span<const Equation> equations) {
    std::vector<std::uint32_t> parent(all.drawn.size());
    std::iota(parent.begin(), parent.end(), 0u);
    const auto find = [&](std::uint32_t at) {
        while (parent[at] != at) at = parent[at] = parent[parent[at]];
        return at;
    };
    for (const Equation& equation : equations)
        for (std::uint8_t at = 1; at < equation.count; ++at) parent[find(equation.unknown[at])] = find(equation.unknown[0]);
    std::map<std::uint32_t, std::size_t> which;
    std::vector<Joined> out;
    std::vector<std::uint32_t> local(all.drawn.size(), 0);
    for (std::uint32_t unknown = 0; unknown < all.drawn.size(); ++unknown) {
        const auto [found, added] = which.try_emplace(find(unknown), out.size());
        if (added) out.emplace_back(), out.back().system.size = all.size;
        Joined& part = out[found->second];
        local[unknown] = static_cast<std::uint32_t>(part.unknown.size());
        part.unknown.push_back(unknown);
        part.system.x.push_back(all.start[unknown]), part.system.drawn.push_back(all.drawn[unknown]);
        if (all.radius[unknown]) part.system.radii.push_back(local[unknown]);
    }
    for (const Equation& equation : equations) {
        if (!equation.count) continue;
        Equation mine = equation;
        for (std::uint8_t at = 0; at < mine.count; ++at) mine.unknown[at] = local[equation.unknown[at]];
        out[which.at(find(equation.unknown[0]))].system.equations.push_back(mine);
    }
    return out;
}

// The smallest set of the constraints of a part that will not hold: half of them left out, then quarters, down to one at a
// time, each for good where the rest still will not hold (from any of a few starts) — so a few among hundreds are found in
// some tens of tries, most of them on small systems.
std::vector<Id> contradiction(const Sketch& sketch, const System& system, Effort effort) {
    std::set<std::size_t> all;
    for (const Equation& equation : system.equations)
        if (equation.constraint != std::numeric_limits<std::size_t>::max()) all.insert(equation.constraint);
    std::vector<std::size_t> in(all.begin(), all.end());
    effort.restarts = std::min<std::size_t>(effort.restarts, 4);
    const auto fails = [&](std::span<const std::size_t> some) {
        System trial = system;
        std::erase_if(trial.equations, [&](const Equation& equation) { return equation.constraint != std::numeric_limits<std::size_t>::max() && !std::ranges::binary_search(some, equation.constraint); });
        return !trial.attempt(effort, trial.size).solved;
    };
    for (std::size_t many = std::bit_ceil(std::max<std::size_t>(in.size(), 2)) / 2; many > 0; many /= 2)
        for (std::size_t from = 0; from < in.size();) {
            std::vector<std::size_t> without = in;
            without.erase(without.begin() + static_cast<std::ptrdiff_t>(from), without.begin() + static_cast<std::ptrdiff_t>(std::min(from + many, in.size())));
            if (fails(without)) in = std::move(without);
            else from += many;
        }
    std::vector<Id> out;
    for (const std::size_t each : in) out.push_back(sketch.constraints[each].id);
    std::ranges::sort(out);
    return out;
}

// Why a part was not solved and no contradiction was shown: the element whose equation is furthest off where drawn.
std::string not_reached(const Sketch& sketch, const System& system) {
    double most = -1;
    const Equation* worst = nullptr;
    for (const Equation& equation : system.equations)
        if (const double off = std::abs(value_of(equation, system.drawn, system.size).value); off > most) most = off, worst = &equation;
    std::string at = "an element of it";
    if (worst && worst->constraint != std::numeric_limits<std::size_t>::max()) {
        const Constraint& constraint = sketch.constraints[worst->constraint];
        const Element* element = sketch.element(constraint.of[0]);
        at = text::format("element {}{} (constraint {}, {}) is furthest off", constraint.of[0], element && !element->name.empty() ? " \"" + element->name + "\"" : std::string{}, constraint.id, name_of(constraint.relation));
    }
    return "the constraints were not met from where the sketch was drawn, though no contradiction among them is shown: " + at +
           "; draw it nearer to what its dimensions say (or drag it there) and solve again";
}

}  // namespace

std::expected<Solved, Unsolved> solve(const Sketch& sketch, const Sketch* from, Effort effort) {
    auto unknowns = unknowns_of(sketch, from);
    if (!unknowns) return std::unexpected(unknowns.error());
    Solved out{sketch, 0, {}};
    std::set<Id> movable;
    std::vector<double> answer = unknowns->start;
    for (Joined& part : joined_parts(*unknowns, unknowns->equations)) {
        const System::Outcome outcome = part.system.attempt(effort, unknowns->size);
        if (!outcome.solved) {
            // Contradicting only where every start settled short, and there were starts enough to say so.
            if (!outcome.stuck || effort.restarts < 4) return std::unexpected(Unsolved{not_reached(sketch, part.system), {}});
            Unsolved failed{{}, contradiction(sketch, part.system, effort)};
            if (failed.contradicting.empty()) return std::unexpected(Unsolved{not_reached(sketch, part.system), {}});
            std::string ids;
            for (const Id id : failed.contradicting) {
                const auto found = std::ranges::find(sketch.constraints, id, &Constraint::id);
                ids += text::format("{}{} ({})", ids.empty() ? "" : ", ", id, name_of(found->relation));
            }
            failed.reason = "these constraints cannot all hold: " + ids + "; change one of their values, or remove one";
            return std::unexpected(std::move(failed));
        }
        std::vector<bool> can;
        out.freedom += part.system.movable(can);
        for (std::size_t local = 0; local < part.unknown.size(); ++local) {
            answer[part.unknown[local]] = part.system.x[local];
            if (can[local]) movable.insert(unknowns->owner[part.unknown[local]]);
        }
    }
    for (Element& element : out.sketch.elements) {
        const auto found = unknowns->first.find(element.id);
        if (found == unknowns->first.end()) continue;
        if (element.kind == Kind::point) element.at = {answer[found->second], answer[found->second + 1]};
        else element.radius = answer[found->second];
    }
    out.movable.assign(movable.begin(), movable.end());
    return out;
}

}  // namespace mlibs::shape
