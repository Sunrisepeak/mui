// SVG path data (a `d` attribute): M L H V C S Q T A Z, absolute and relative, read once for two answers — a path of
// floats (arcs as cubics, with mlibs.math's deterministic functions) and a region by its exact edges (arcs of circles
// stay arcs) — and a region written back as path data with a name for each edge it draws.
module mlibs.geom.api;
import std;
import mlibs.message;
import mlibs.math;

namespace mlibs::geom {

namespace {
struct DataReader {
    std::string_view text;
    std::size_t at = 0;
    void space() {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r' || text[at] == ',')) ++at;
    }
    bool number_next() {
        space();
        return at < text.size() && (std::isdigit(static_cast<unsigned char>(text[at])) || text[at] == '-' || text[at] == '+' || text[at] == '.');
    }
    std::optional<double> number() {
        space();
        const std::size_t begin = at;
        if (at < text.size() && (text[at] == '-' || text[at] == '+')) ++at;
        bool digits = false, dot = false;
        while (at < text.size() && (std::isdigit(static_cast<unsigned char>(text[at])) || (text[at] == '.' && !dot))) {
            if (text[at] == '.') dot = true;
            else digits = true;
            ++at;
        }
        if (!digits) {
            at = begin;
            return std::nullopt;
        }
        if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
            std::size_t exponent = at + 1;
            if (exponent < text.size() && (text[exponent] == '-' || text[exponent] == '+')) ++exponent;
            if (exponent < text.size() && std::isdigit(static_cast<unsigned char>(text[exponent]))) {
                at = exponent;
                while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at]))) ++at;
            }
        }
        double value = 0;
        const std::size_t from = begin + (text[begin] == '+' ? 1 : 0);
        const auto parsed = std::from_chars(text.data() + from, text.data() + at, value);
        if (parsed.ec != std::errc{} || !std::isfinite(value)) {
            at = begin;
            return std::nullopt;
        }
        return value;
    }
    // An arc's flag: 0 or 1, maybe with no separator after it.
    std::optional<bool> flag() {
        space();
        if (at < text.size() && (text[at] == '0' || text[at] == '1')) return text[at++] == '1';
        return std::nullopt;
    }
};
// A path data's commands, in doubles and absolute, given to `sink`: each of its functions answers what is wrong, or nothing.
// H and V are lines, S and T curves with their reflected controls, and a command after a closepath begins with the move it
// implies (SVG 9.3.4).
template <class Sink>
std::expected<void, PathDataError> read_commands(std::string_view text, Sink& sink) {
    DataReader reader{text};
    const auto fail = [&](std::string message) { return std::unexpected(PathDataError{reader.at, std::move(message)}); };
    Vec2d current, start;
    Vec2d last;  // the last control point (smooth curves reflect it)
    char previous = 0, command = 0;
    bool started = false;
    while (true) {
        reader.space();
        if (reader.at >= text.size()) break;
        const char letter = text[reader.at];
        if (std::isalpha(static_cast<unsigned char>(letter))) {
            command = letter;
            ++reader.at;
        } else if (!command || command == 'Z' || command == 'z') {
            return fail(mlibs::message::format("`{}` where a command was due (M L H V C S Q T A Z)", letter));
        }
        if (!started && std::toupper(static_cast<unsigned char>(command)) != 'M') return fail("path data begins with a moveto (M or m)");
        char upper = 0;
        do {
            // Read again each time: a moveto's further pairs are linetos.
            const bool relative = std::islower(static_cast<unsigned char>(command));
            upper = static_cast<char>(std::toupper(static_cast<unsigned char>(command)));
            const Vec2d base = relative ? current : Vec2d{};
            std::string wrong;
            // A segment straight after a closepath begins a new subpath at the closed one's start: the move is made explicit.
            if (previous == 'Z' && upper != 'M' && upper != 'Z') wrong = sink.move(start);
            const auto pair = [&](Vec2d from) -> std::optional<Vec2d> {
                const auto x = reader.number(), y = reader.number();
                if (!x || !y) return std::nullopt;
                return Vec2d{from.x + *x, from.y + *y};
            };
            if (wrong.empty()) switch (upper) {
            case 'M': {
                const auto to = pair(base);
                if (!to) return fail("a moveto takes x y");
                current = start = last = *to;
                wrong = sink.move(current);
                started = true;
                command = relative ? 'l' : 'L';  // pairs after a moveto are linetos
                break;
            }
            case 'L': {
                const auto to = pair(base);
                if (!to) return fail("a lineto takes x y");
                current = last = *to;
                wrong = sink.line(current);
                break;
            }
            case 'H': case 'V': {
                const auto coordinate = reader.number();
                if (!coordinate) return fail(mlibs::message::format("`{}` takes a coordinate", command));
                if (upper == 'H') current.x = base.x + *coordinate;
                else current.y = base.y + *coordinate;
                last = current;
                wrong = sink.line(current);
                break;
            }
            case 'C': case 'S': {
                std::optional<Vec2d> first;
                if (upper == 'C') first = pair(base);
                else first = previous == 'C' || previous == 'S' ? current * 2 - last : current;
                const auto second = pair(base), to = pair(base);
                if (!first || !second || !to) return fail(upper == 'C' ? "a curveto takes x1 y1 x2 y2 x y" : "a smooth curveto takes x2 y2 x y");
                last = *second, current = *to;
                wrong = sink.cubic(*first, *second, current);
                break;
            }
            case 'Q': case 'T': {
                std::optional<Vec2d> control;
                if (upper == 'Q') control = pair(base);
                else control = previous == 'Q' || previous == 'T' ? current * 2 - last : current;
                if (!control) return fail("a quadratic curveto takes x1 y1 x y");
                const auto to = pair(base);
                if (!to) return fail(mlibs::message::format("`{}` takes x y", command));
                last = *control, current = *to;
                wrong = sink.quad(*control, current);
                break;
            }
            case 'A': {
                const auto rx = reader.number(), ry = reader.number(), angle = reader.number();
                const auto large = reader.flag(), sweep = reader.flag();
                const auto to = pair(base);
                if (!rx || !ry || !angle || !large || !sweep || !to) return fail("an arc takes rx ry angle large-arc sweep x y");
                current = *to;
                wrong = sink.arc(std::abs(*rx), std::abs(*ry), *angle, *large, *sweep, current);
                break;
            }
            case 'Z':
                current = last = start;
                wrong = sink.close();
                break;
            default: return fail(mlibs::message::format("`{}` is not a path command (M L H V C S Q T A Z)", command));
            }
            if (!wrong.empty()) return fail(std::move(wrong));
            previous = upper;
        } while (upper != 'Z' && reader.number_next());
    }
    if (!started) return fail("no path: path data begins with a moveto (M or m)");
    return {};
}

// The commands as a path of floats, arcs as cubics, a quarter turn at most each.
struct FloatPath {
    PathData   out;
    PathLimits limits;
    Vec2d      current, start;

    void point(Vec2d at) { out.points.push_back({static_cast<float>(at.x), static_cast<float>(at.y)}); }
    std::string add(PathVerb verb, std::initializer_list<Vec2d> points) {
        out.verbs.push_back(verb);
        for (const Vec2d at : points) point(at);
        if (points.size()) current = *(points.end() - 1);
        return out.verbs.size() > limits.max_verbs || out.points.size() > limits.max_points ? "the path is over its budget" : "";
    }
    std::string move(Vec2d to) { start = to; return add(PathVerb::move, {to}); }
    std::string line(Vec2d to) { return add(PathVerb::line, {to}); }
    std::string quad(Vec2d control, Vec2d to) { return add(PathVerb::quad, {control, to}); }
    std::string cubic(Vec2d first, Vec2d second, Vec2d to) { return add(PathVerb::cubic, {first, second, to}); }
    std::string close() { current = start; return add(PathVerb::close, {}); }
    std::string arc(double rx, double ry, double angle, bool large, bool sweep, Vec2d to) {
        namespace det = mlibs::math::det;
        const double cx = current.x, cy = current.y, x = to.x, y = to.y;
        double rxa = rx, rya = ry;
        if (rxa == 0 || rya == 0 || (x == cx && y == cy)) return line(to);  // a degenerate arc is a line (SVG F.6.6)
        // Endpoint to centre (SVG F.6.5).
        const double phi = angle * det::pi / 180, cos_phi = det::cos(phi), sin_phi = det::sin(phi);
        const double dx = (cx - x) / 2, dy = (cy - y) / 2;
        const double x1 = cos_phi * dx + sin_phi * dy, y1 = -sin_phi * dx + cos_phi * dy;
        const double lambda = x1 * x1 / (rxa * rxa) + y1 * y1 / (rya * rya);
        if (lambda > 1) {
            const double grow = std::sqrt(lambda);
            rxa *= grow;
            rya *= grow;
        }
        const double numerator = rxa * rxa * rya * rya - rxa * rxa * y1 * y1 - rya * rya * x1 * x1;
        const double denominator = rxa * rxa * y1 * y1 + rya * rya * x1 * x1;
        double factor = std::sqrt(std::max(0.0, numerator / denominator));
        if (large == sweep) factor = -factor;
        const double ccx = factor * rxa * y1 / rya, ccy = -factor * rya * x1 / rxa;
        const double mx = cos_phi * ccx - sin_phi * ccy + (cx + x) / 2, my = sin_phi * ccx + cos_phi * ccy + (cy + y) / 2;
        const double begin = det::atan2((y1 - ccy) / rya, (x1 - ccx) / rxa);
        double turn = det::atan2((-y1 - ccy) / rya, (-x1 - ccx) / rxa) - begin;
        if (sweep && turn < 0) turn += 2 * det::pi;
        if (!sweep && turn > 0) turn -= 2 * det::pi;
        const int pieces = std::max(1, static_cast<int>(std::ceil(std::abs(turn) / (det::pi / 2) - 1e-9)));
        const double step = turn / pieces;
        const double handle = 4.0 / 3.0 * det::sin(step / 4) / det::cos(step / 4);
        // The ellipse's point at an angle, and its derivative there.
        const auto on = [&](double t) {
            const double ex = rxa * det::cos(t), ey = rya * det::sin(t), tx = -rxa * det::sin(t), ty = rya * det::cos(t);
            return std::array<double, 4>{mx + cos_phi * ex - sin_phi * ey, my + sin_phi * ex + cos_phi * ey, cos_phi * tx - sin_phi * ty,
                                         sin_phi * tx + cos_phi * ty};
        };
        for (int piece = 0; piece < pieces; ++piece) {
            const auto from = on(begin + step * piece), next = on(begin + step * (piece + 1));
            const bool last = piece + 1 == pieces;
            if (const std::string wrong = cubic({from[0] + handle * from[2], from[1] + handle * from[3]}, {next[0] - handle * next[2], next[1] - handle * next[3]}, last ? to : Vec2d{next[0], next[1]});
                !wrong.empty())
                return wrong;
        }
        return {};
    }
};

// ── a region as text ──

double far_apart(Vec2d one, Vec2d other) noexcept { return std::sqrt((other.x - one.x) * (other.x - one.x) + (other.y - one.y) * (other.y - one.y)); }

// How far round an arc goes, in radians, not signed.
double swept(Vec2d from, const Edge& arc) { return length(Contour{from, {arc}}, 0) / far_apart(from, arc.first); }
// Where an arc is cut to be written, from its start and its middle by exact steps, so that what reads it finds the same
// places. An arc is told by its ends and radius alone, and near half a turn or a whole one they tell its middle badly: a
// whole circle is written from its start across and back; an arc near half a turn a quarter on and the rest; one near a
// whole turn in quarters.
std::vector<Vec2d> cuts_of(Vec2d from, const Edge& arc) {
    if (arc.to == from) return {arc.first * 2 - from};
    const Vec2d out = from - arc.first;
    const Vec2d quarter = arc.first + (arc.clockwise ? Vec2d{out.y, -out.x} : Vec2d{-out.y, out.x});
    const double turns = swept(from, arc) / mlibs::math::det::two_pi;
    // (The bounds are away from the angles drawings have, so that rounding does not tip an arc from one side to the other.)
    if (turns > 0.4108 && turns < 0.5891) return {quarter};
    if (turns > 0.8317) return {quarter, arc.first * 2 - from, arc.first * 2 - quarter};
    return {};
}

// Whether two arcs one after the other are one: of one circle, the same way round, not more than once round together.
bool one_circle(Vec2d from, const Edge& first, const Edge& next) {
    if (first.kind != Edge::Kind::arc || next.kind != Edge::Kind::arc || first.clockwise != next.clockwise) return false;
    const double radius = far_apart(from, first.first), near = 1e-12 * (radius + std::abs(first.first.x) + std::abs(first.first.y));
    if (far_apart(first.first, next.first) > near || std::abs(far_apart(first.to, next.first) - radius) > near) return false;
    return swept(from, first) + swept(first.to, next) <= mlibs::math::det::two_pi + 1e-9;
}
// The contour with its arcs of one circle and one name joined, the last with the first too. `firsts`: for each edge of the
// answer, the first of the given ones it is made of; `joins`: how many.
struct Joined {
    Contour                  contour;
    std::vector<std::size_t> firsts, joins;
};
Joined joined_arcs(const Contour& contour, const auto& same_name) {
    Joined out{{contour.from, {}}, {}, {}};
    std::vector<Edge>& edges = out.contour.edges;
    Vec2d from = contour.from, begun = contour.from;  // where the last edge of the answer begins
    for (std::size_t at = 0; at < contour.edges.size(); ++at) {
        const Edge& edge = contour.edges[at];
        if (!edges.empty() && same_name(edges.back(), edge) && one_circle(begun, edges.back(), edge)) {
            edges.back().to = edge.to;
            ++out.joins.back();
        } else {
            edges.push_back(edge), begun = from;
            out.firsts.push_back(at), out.joins.push_back(1);
        }
        from = edge.to;
    }
    while (edges.size() > 1) {
        const Vec2d last_from = edges[edges.size() - 2].to;
        if (!same_name(edges.back(), edges.front()) || !one_circle(last_from, edges.back(), edges.front())) break;
        Edge whole = edges.back();
        whole.to = edges.front().to;
        edges.pop_back();
        edges.front() = whole;
        out.contour.from = last_from;
        out.firsts.front() = out.firsts.back(), out.joins.front() += out.joins.back();
        out.firsts.pop_back(), out.joins.pop_back();
    }
    return out;
}

// A region's commands as they are written, each drawing one with the part of the edge it draws.
struct Command {
    std::string   text;
    std::uint32_t part = 0;
    bool          draws = true;
};
std::vector<Command> commands_of(const Region& region) {
    std::vector<Command> out;
    for (const Contour& given : region.contours) {
        const Contour contour = joined_arcs(given, [](const Edge& one, const Edge& other) { return one.part == other.part; }).contour;
        out.push_back({std::format("M{} {}", contour.from.x, contour.from.y), 0, false});
        Vec2d from = contour.from;
        for (std::size_t at = 0; at < contour.edges.size(); ++at) {
            const Edge& edge = contour.edges[at];
            const bool closing = at + 1 == contour.edges.size() && edge.kind == Edge::Kind::line && edge.to == contour.from;
            if (closing) {
                out.push_back({"Z", edge.part});
                break;
            }
            switch (edge.kind) {
            case Edge::Kind::line: out.push_back({std::format("L{} {}", edge.to.x, edge.to.y), edge.part}); break;
            case Edge::Kind::quadratic: out.push_back({std::format("Q{} {} {} {}", edge.first.x, edge.first.y, edge.to.x, edge.to.y), edge.part}); break;
            case Edge::Kind::cubic: out.push_back({std::format("C{} {} {} {} {} {}", edge.first.x, edge.first.y, edge.second.x, edge.second.y, edge.to.x, edge.to.y), edge.part}); break;
            case Edge::Kind::arc: {
                const double radius = far_apart(from, edge.first);
                const int sweep = edge.clockwise ? 0 : 1;
                const auto arc = [&](bool large, Vec2d to) { out.push_back({std::format("A{} {} 0 {} {} {} {}", radius, radius, large ? 1 : 0, sweep, to.x, to.y), edge.part}); };
                const std::vector<Vec2d> cuts = cuts_of(from, edge);
                const bool whole = edge.to == from;  // (its halves are written as the longer way round, as SVG's examples are)
                for (const Vec2d cut : cuts) arc(whole, cut);
                arc(cuts.empty() ? swept(from, edge) > mlibs::math::det::pi : whole, edge.to);
                break;
            }
            }
            from = edge.to;
            if (at + 1 == contour.edges.size()) out.push_back({"Z", 0, false});
        }
    }
    return out;
}

// The commands as exact edges. The parts are numbered when the names are known.
struct Exact {
    struct Drawn {
        Edge   edge;
        double radius = 0;  // an arc's, as written
    };
    std::vector<std::pair<Vec2d, std::vector<Drawn>>> contours;
    Vec2d current, start;
    bool  open = false, closed = true;

    std::string left_open() const { return open && !closed && !(current == start) ? "a contour left open: end it with Z" : ""; }
    std::string move(Vec2d to) {
        if (std::string wrong = left_open(); !wrong.empty()) return wrong;
        contours.push_back({to, {}});
        current = start = to;
        open = true, closed = false;
        return {};
    }
    void add(Edge edge, double radius = 0) {
        contours.back().second.push_back({edge, radius});
        current = edge.to;
    }
    std::string line(Vec2d to) {
        if (!(to == current)) add({.kind = Edge::Kind::line, .to = to});
        return {};
    }
    std::string quad(Vec2d control, Vec2d to) {
        if (!(to == current && control == current)) add({.kind = Edge::Kind::quadratic, .to = to, .first = control});
        return {};
    }
    std::string cubic(Vec2d first, Vec2d second, Vec2d to) {
        if (!(to == current && first == current && second == current)) add({.kind = Edge::Kind::cubic, .to = to, .first = first, .second = second});
        return {};
    }
    std::string arc(double rx, double ry, double, bool large, bool sweep, Vec2d to) {
        if (to == current) return {};  // (SVG F.6.2: nothing)
        if (rx == 0 || ry == 0) return line(to);
        if (std::abs(rx - ry) > 1e-12 * std::max(rx, ry)) return "an arc of an ellipse (rx and ry differ) is no circle: draw circular arcs, or curves";
        // The middle from the ends and the radius (SVG F.6.5, a circle's): on the chord's bisector, to the side the flags say.
        const Vec2d chord = to - current, middle = current + chord * 0.5;
        const double half = far_apart(current, to) / 2;
        double radius = rx;
        if (radius < half) radius = half;  // (F.6.6: a radius too small is made the half chord)
        const double coarse = 16 * std::numeric_limits<double>::epsilon() * (radius + std::abs(current.x) + std::abs(current.y));
        const double aside = radius - half <= coarse ? 0 : std::sqrt((radius - half) * (radius + half));
        const Vec2d left{-chord.y / (2 * half), chord.x / (2 * half)};
        const Vec2d centre = middle + left * (sweep != large ? aside : -aside);
        add({.kind = Edge::Kind::arc, .to = to, .first = centre, .clockwise = !sweep}, rx);  // (the radius as written: what writing gives again)
        return {};
    }
    std::string close() {
        if (!(current == start)) add({.kind = Edge::Kind::line, .to = start});
        closed = true;
        current = start;
        return {};
    }
};

// The middle of an arc read. Where it was written in pieces, the first cut gives it by the same exact steps backwards; then
// it is moved within a few of its last places until writing it gives what was read: the same radius and the same cuts.
Vec2d settled(Vec2d from, Edge edge, double radius, std::span<const Vec2d> cuts) {
    const bool whole = edge.to == from, cut = !cuts.empty();
    const Vec2d split = cut ? cuts.front() : Vec2d{};
    std::vector<Vec2d> middles;
    if (cut && whole) middles.push_back((from + split) * 0.5);
    else if (cut && edge.clockwise) middles.push_back(Vec2d{split.x - from.y + split.y + from.x, split.y + from.x - split.x + from.y} * 0.5);
    else if (cut) middles.push_back(Vec2d{split.x + from.y - split.y + from.x, split.x + from.y + split.y - from.x} * 0.5);
    middles.push_back(edge.first);
    const Vec2d best = middles.front();
    const double scale = std::max({radius, std::abs(best.x), std::abs(best.y)});
    const auto last_place = [](double value) { return std::nextafter(value, std::numeric_limits<double>::infinity()) - value; };
    // A middle on an axis, which no steps from a sum's rounding reach: that number nothing, the other from the cut.
    for (std::size_t at = 0, found = middles.size(); at < found; ++at) {
        const Vec2d middle = middles[at];
        const bool on_y = std::abs(middle.x) <= 16 * last_place(scale), on_x = std::abs(middle.y) <= 16 * last_place(scale);
        if (!cut || whole) {
            if (on_y) middles.push_back({0, middle.y});
            if (on_x) middles.push_back({middle.x, 0});
        } else {  // each of the quarter's two equations, ends and middle apart
            if (on_y) middles.insert(middles.end(), {Vec2d{0, edge.clockwise ? from.y - split.x : split.x + from.y}, Vec2d{0, edge.clockwise ? split.y + from.x : split.y - from.x}});
            if (on_x) middles.insert(middles.end(), {Vec2d{edge.clockwise ? split.x - from.y : split.x + from.y, 0}, Vec2d{edge.clockwise ? split.y + from.x : from.x - split.y, 0}});
        }
    }
    for (const Vec2d middle : middles) {
        // By the last places of each number; of what each is subtracted from (`from`), whose places decide what a difference
        // keeps; and of the size of them all (where one is nothing, its own are finer than any sum keeps).
        for (const Vec2d step : {Vec2d{last_place(std::abs(middle.x)), last_place(std::abs(middle.y))},
                                 Vec2d{last_place(std::max({std::abs(middle.x), std::abs(from.x), radius})), last_place(std::max({std::abs(middle.y), std::abs(from.y), radius}))},
                                 Vec2d{last_place(scale), last_place(scale)}})
            for (int ring = 0; ring <= 12; ++ring)
                for (int across = -ring; across <= ring; ++across)
                    for (int up = -ring; up <= ring; up += std::abs(across) == ring ? 1 : std::max(1, 2 * ring)) {
                        edge.first = middle + Vec2d{across * step.x, up * step.y};
                        if (far_apart(from, edge.first) == radius && (!cut || std::ranges::equal(cuts_of(from, edge), cuts))) return edge.first;
                    }
    }
    return best;
}

}  // namespace

std::string text_of(const Region& region) {
    std::string out;
    for (const Command& command : commands_of(region)) {
        if (!out.empty()) out += ' ';
        out += command.text;
    }
    return out;
}

std::vector<std::string> names_of(const Region& region) {
    std::vector<std::string> out;
    for (const Command& command : commands_of(region))
        // (A closing line is drawn by `Z`; a `Z` after an edge that came home draws nothing.)
        if (command.draws) out.push_back(region.parts[command.part]);
    return out;
}

std::expected<Region, std::string> region_of(std::string_view path, std::span<const std::string> names) {
    Exact sink;
    PathDataError failed;
    if (const auto read = read_commands(path, sink); !read) failed = read.error();
    else if (const std::string wrong = sink.left_open(); !wrong.empty()) failed = {path.size(), wrong};
    if (!failed.message.empty()) return std::unexpected(mlibs::message::format("at byte {}: {}", failed.offset, failed.message));

    std::size_t edges = 0;
    for (const auto& [from, drawn] : sink.contours) edges += drawn.size();
    if (!names.empty() && names.size() != edges)
        return std::unexpected(mlibs::message::format("at byte {}: {} names for {} edges: give one for each edge the path draws, or none", path.size(), names.size(), edges));

    Region out;
    std::size_t named = 0;
    for (auto& [start, drawn] : sink.contours) {
        if (drawn.empty()) continue;
        // Each edge's part, for now its place among the names (none: all alike, to be numbered once joined).
        Contour contour{start, {}};
        for (const Exact::Drawn& one : drawn) {
            Edge edge = one.edge;
            if (!names.empty()) {
                const auto known = std::ranges::find(out.parts, names[named++]);
                edge.part = static_cast<std::uint32_t>(known - out.parts.begin());
                if (known == out.parts.end()) out.parts.push_back(names[named - 1]);
            }
            contour.edges.push_back(edge);
        }
        Joined whole = joined_arcs(contour, [](const Edge& one, const Edge& other) { return one.part == other.part; });
        // Each arc's middle settled by what was written of it: its radius, and where it was written in two.
        Vec2d from = whole.contour.from;
        for (std::size_t at = 0; at < whole.contour.edges.size(); ++at) {
            Edge& edge = whole.contour.edges[at];
            if (edge.kind == Edge::Kind::arc) {
                const std::size_t first = whole.firsts[at];
                std::vector<Vec2d> cuts;  // where the pieces read ended, all but the last
                for (std::size_t piece = 0; piece + 1 < whole.joins[at]; ++piece) cuts.push_back(contour.edges[(first + piece) % contour.edges.size()].to);
                edge.first = settled(from, edge, drawn[first].radius, cuts);
            }
            from = edge.to;
        }
        Contour settle = std::move(whole.contour);
        out.contours.push_back(std::move(settle));
    }
    if (names.empty()) {
        for (Contour& contour : out.contours)
            for (Edge& edge : contour.edges) {
                edge.part = static_cast<std::uint32_t>(out.parts.size());
                out.parts.push_back(mlibs::message::format("edge-{}", out.parts.size() + 1));
            }
    }
    if (const auto good = check(out); !good) return std::unexpected(mlibs::message::format("at byte {}: {}", path.size(), good.error()));
    return out;
}

std::expected<PathData, PathDataError> parse_path_data(std::string_view text, PathLimits limits) {
    FloatPath sink{{}, limits, {}, {}};
    if (const auto read = read_commands(text, sink); !read) return std::unexpected(read.error());
    if (const auto checked = inspect_path(sink.out.view(), limits); !checked) return std::unexpected(PathDataError{text.size(), std::string(describe(checked.error().code).name)});
    return std::move(sink.out);
}

}  // namespace mlibs::geom
