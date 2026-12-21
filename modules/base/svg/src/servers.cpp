// What elements refer to: paint servers (gradients and patterns, their `href` chains resolved),
// clip paths, masks, the targets of <use>, images and their data URLs; the exact bounding box that
// objectBoundingBox units are fractions of; and the references that lead nowhere, said.
module mlibs.svg;

import std;
import mlibs.geom;
import mlibs.base64;

namespace mlibs::svg {

namespace {

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' ||
                             text.front() == '\r'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\n' ||
                             text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

// The element an `href="#id"` names, or `none`.
std::size_t target_of(const Document& document, std::size_t at) {
    const auto href = document.elements[at].attribute("href");
    if (!href)
        return none;
    const std::string_view text = trimmed(*href);
    return text.starts_with('#') ? document.find(text.substr(1)) : none;
}

bool is_gradient(Kind kind) {
    return kind == Kind::linear_gradient || kind == Kind::radial_gradient;
}

// The chain `at`, the element its `href` names, and so on while each is of a kind `keep` takes,
// with no element twice.
template <class Keep>
std::vector<std::size_t> chain_of(const Document& document, std::size_t at, Keep keep) {
    std::vector<std::size_t> out;
    for (std::size_t step = at; step != none && keep(document.elements[step].kind) &&
                                std::ranges::find(out, step) == out.end();
         step = target_of(document, step))
        out.push_back(step);
    return out;
}

// Whether a server's attribute holds a value of its kind: one that does not is not specified, so the
// next element of the chain gives it (SVG 1.1's error handling; a transform list has no `none`).
bool valid_value(std::string_view name, std::string_view value) {
    if (name.ends_with("Transform"))
        return parse_transform(value).has_value();
    if (name.ends_with("Units"))
        return trimmed(value) == "userSpaceOnUse" || trimmed(value) == "objectBoundingBox";
    if (name == "spreadMethod")
        return trimmed(value) == "pad" || trimmed(value) == "reflect" || trimmed(value) == "repeat";
    static constexpr std::array<std::string_view, 14> coordinates{
        "x1", "y1", "x2", "y2", "cx", "cy", "r", "fx", "fy", "fr", "x", "y", "width", "height"};
    if (std::ranges::contains(coordinates, name))
        return parse_length(value).has_value();
    return true;
}

// The first element of the chain that has the attribute with a value of its kind, and its value.
std::optional<std::pair<std::size_t, std::string_view>>
first_with(const Document& document, const std::vector<std::size_t>& chain, std::string_view name,
           std::optional<Kind> only = std::nullopt) {
    for (const std::size_t at : chain) {
        if (only && document.elements[at].kind != *only)
            continue;
        if (const auto value = document.elements[at].attribute(name); value && valid_value(name, *value))
            return std::pair{at, *value};
    }
    return std::nullopt;
}

Units units_from(std::optional<std::pair<std::size_t, std::string_view>> written, Units otherwise) {
    if (!written)
        return otherwise;
    if (trimmed(written->second) == "userSpaceOnUse")
        return Units::user_space_on_use;
    if (trimmed(written->second) == "objectBoundingBox")
        return Units::object_bounding_box;
    return otherwise;
}

// A coordinate in `units`: a fraction of the box (a number, or a percentage over 100), or a
// length in the user space of the element that holds it.
double coordinate(const Document& document,
                  std::optional<std::pair<std::size_t, std::string_view>> written, Units units,
                  char axis, double otherwise) {
    if (!written)
        return otherwise;
    const auto length = parse_length(written->second);
    if (!length)
        return otherwise;
    if (units == Units::object_bounding_box)
        return length->unit == Length::Unit::percent ? length->value / 100 : length->value;
    return document.user_units(*length, written->first, axis);
}

std::optional<ViewBox> view_box_of(std::string_view text) {
    std::array<double, 4> values{};
    for (double& value : values) {
        while (!text.empty() &&
               (text.front() == ' ' || text.front() == ',' || text.front() == '\t' ||
                text.front() == '\n' || text.front() == '\r'))
            text.remove_prefix(1);
        const auto read = take_number(text);
        if (!read)
            return std::nullopt;
        value = *read;
    }
    if (values[2] <= 0 || values[3] <= 0)
        return std::nullopt;
    return ViewBox{values[0], values[1], values[2], values[3]};
}

// The real roots in (0, 1) of square·t² + linear·t + constant.
void roots_in_unit(double square, double linear, double constant, std::vector<double>& out) {
    constexpr double tiny = 1e-12;
    if (std::abs(square) < tiny) {
        if (std::abs(linear) > tiny) {
            const double root = -constant / linear;
            if (root > 0 && root < 1)
                out.push_back(root);
        }
        return;
    }
    const double discriminant = linear * linear - 4 * square * constant;
    if (discriminant < 0)
        return;
    const double spread = std::sqrt(discriminant);
    for (const double root : {(-linear + spread) / (2 * square), (-linear - spread) / (2 * square)})
        if (root > 0 && root < 1)
            out.push_back(root);
}

}  // namespace

std::optional<geom::Rect> Document::bounding_box(std::size_t at, const geom::AffineD& space) const {
    const auto path = outline(at);
    if (!path || path->points.empty())
        return std::nullopt;
    // An affine map keeps a Bézier a Bézier: the extrema are found on the mapped control points.
    std::vector<std::array<double, 2>> points;
    points.reserve(path->points.size());
    for (const auto& point : path->points)
        points.push_back(space.apply(point.x, point.y));
    double left = std::numeric_limits<double>::infinity(), top = left, right = -left,
           bottom = -left;
    const auto take = [&](double x, double y) {
        left = std::min(left, x), right = std::max(right, x);
        top = std::min(top, y), bottom = std::max(bottom, y);
    };
    std::size_t point = 0;
    std::array<double, 2> current{};
    std::vector<double> times;
    for (const auto verb : path->verbs) {
        switch (verb) {
            case geom::PathVerb::move:
            case geom::PathVerb::line:
                current = points[point++];
                take(current[0], current[1]);
                break;
            case geom::PathVerb::quad:
                {
                    const auto control = points[point], to = points[point + 1];
                    point += 2;
                    times.clear();
                    // d/dt of (1−t)²·P0 + 2t(1−t)·P1 + t²·P2: linear in t.
                    for (const int axis : {0, 1})
                        roots_in_unit(0, 2 * (to[axis] - 2 * control[axis] + current[axis]),
                                      2 * (control[axis] - current[axis]), times);
                    for (const double when : times) {
                        const double rest = 1 - when;
                        const double w0 = rest * rest, w1 = 2 * when * rest, w2 = when * when;
                        take(w0 * current[0] + w1 * control[0] + w2 * to[0],
                             w0 * current[1] + w1 * control[1] + w2 * to[1]);
                    }
                    current = to;
                    take(current[0], current[1]);
                    break;
                }
            case geom::PathVerb::cubic:
                {
                    const auto first = points[point], second = points[point + 1],
                               to = points[point + 2];
                    point += 3;
                    times.clear();
                    for (const int axis : {0, 1}) {
                        const double p0 = current[axis], p1 = first[axis], p2 = second[axis],
                                     p3 = to[axis];
                        // The derivative's coefficients over 3: a·t² + b·t + c.
                        roots_in_unit(-p0 + 3 * p1 - 3 * p2 + p3, 2 * (p0 - 2 * p1 + p2), p1 - p0,
                                      times);
                    }
                    for (const double when : times) {
                        const double rest = 1 - when;
                        const double w0 = rest * rest * rest, w1 = 3 * rest * rest * when,
                                     w2 = 3 * rest * when * when, w3 = when * when * when;
                        take(w0 * current[0] + w1 * first[0] + w2 * second[0] + w3 * to[0],
                             w0 * current[1] + w1 * first[1] + w2 * second[1] + w3 * to[1]);
                    }
                    current = to;
                    take(current[0], current[1]);
                    break;
                }
            case geom::PathVerb::close:
                break;
        }
    }
    return geom::Rect::ltrb(static_cast<float>(left), static_cast<float>(top),
                            static_cast<float>(right), static_cast<float>(bottom));
}

std::optional<Gradient> Document::gradient(std::string_view id) const {
    const std::size_t at = find(id);
    if (at == none || !is_gradient(elements[at].kind))
        return std::nullopt;
    const auto chain = chain_of(*this, at, is_gradient);
    Gradient out;
    out.element = at;
    out.radial = elements[at].kind == Kind::radial_gradient;
    out.units = units_from(first_with(*this, chain, "gradientUnits"), Units::object_bounding_box);
    if (const auto written = first_with(*this, chain, "gradientTransform"))
        out.transform = parse_transform(written->second).value_or(geom::AffineD{});
    if (const auto written = first_with(*this, chain, "spreadMethod")) {
        const auto value = trimmed(written->second);
        out.spread = value == "reflect"  ? Gradient::Spread::reflect
                     : value == "repeat" ? Gradient::Spread::repeat
                                         : Gradient::Spread::pad;
    }
    const auto value = [&](std::string_view name, char axis, double fraction) {
        // Geometry comes only from gradients of the same kind; userSpaceOnUse defaults are
        // fractions of the viewport.
        const double otherwise =
            out.units == Units::object_bounding_box
                ? fraction
                : user_units({fraction * 100, Length::Unit::percent}, at, axis);
        return coordinate(*this, first_with(*this, chain, name, elements[at].kind), out.units, axis,
                          otherwise);
    };
    if (!out.radial) {
        out.x1 = value("x1", 'x', 0), out.y1 = value("y1", 'y', 0);
        out.x2 = value("x2", 'x', 1), out.y2 = value("y2", 'y', 0);
    } else {
        out.cx = value("cx", 'x', 0.5), out.cy = value("cy", 'y', 0.5),
        out.r = value("r", 'd', 0.5);
        out.fx =
            first_with(*this, chain, "fx", Kind::radial_gradient) ? value("fx", 'x', 0.5) : out.cx;
        out.fy =
            first_with(*this, chain, "fy", Kind::radial_gradient) ? value("fy", 'y', 0.5) : out.cy;
        out.fr = value("fr", 'd', 0);
    }
    for (const std::size_t holder : chain) {
        bool any = false;
        double last = 0;
        for (const std::size_t child : elements[holder].children) {
            if (elements[child].kind != Kind::stop)
                continue;
            any = true;
            double offset = 0;
            // A number or a percentage; anything else (a length with a unit) is 0.
            if (const auto written = elements[child].attribute("offset"))
                if (const auto length = parse_length(*written);
                    length &&
                    (length->unit == Length::Unit::percent || length->unit == Length::Unit::none))
                    offset =
                        length->unit == Length::Unit::percent ? length->value / 100 : length->value;
            offset = std::max(std::clamp(offset, 0.0, 1.0), last);
            last = offset;
            out.stops.push_back({offset, styles[child].stop_color, styles[child].stop_opacity});
        }
        if (any)
            break;
    }
    return out;
}

std::optional<Pattern> Document::pattern(std::string_view id) const {
    const std::size_t at = find(id);
    if (at == none || elements[at].kind != Kind::pattern)
        return std::nullopt;
    const auto chain = chain_of(*this, at, [](Kind kind) { return kind == Kind::pattern; });
    Pattern out;
    out.element = at;
    out.units = units_from(first_with(*this, chain, "patternUnits"), Units::object_bounding_box);
    out.content_units =
        units_from(first_with(*this, chain, "patternContentUnits"), Units::user_space_on_use);
    if (const auto written = first_with(*this, chain, "patternTransform"))
        out.transform = parse_transform(written->second).value_or(geom::AffineD{});
    out.x = coordinate(*this, first_with(*this, chain, "x"), out.units, 'x', 0);
    out.y = coordinate(*this, first_with(*this, chain, "y"), out.units, 'y', 0);
    out.width = coordinate(*this, first_with(*this, chain, "width"), out.units, 'x', 0);
    out.height = coordinate(*this, first_with(*this, chain, "height"), out.units, 'y', 0);
    if (const auto written = first_with(*this, chain, "viewBox"))
        out.view_box = view_box_of(written->second);
    if (const auto written = first_with(*this, chain, "preserveAspectRatio")) {
        const auto parsed = parse_aspect_ratio(written->second);
        out.aspect_ratio = parsed.value_or(AspectRatio{});
    }
    for (const std::size_t holder : chain)
        if (!elements[holder].children.empty()) {
            out.content = holder;
            break;
        }
    return out;
}

std::optional<Clip> Document::clip(std::string_view id) const {
    const std::size_t at = find(id);
    if (at == none || elements[at].kind != Kind::clip_path)
        return std::nullopt;
    Clip out;
    out.element = at;
    out.units =
        units_from(elements[at].attribute("clipPathUnits").transform([&](std::string_view value) {
            return std::pair{at, value};
        }),
                   Units::user_space_on_use);
    out.transform = elements[at].transform;
    for (const std::size_t child : elements[at].children) {
        const Kind kind = elements[child].kind;
        if (kind == Kind::path || kind == Kind::rect || kind == Kind::circle ||
            kind == Kind::ellipse || kind == Kind::line || kind == Kind::polyline ||
            kind == Kind::polygon || kind == Kind::text || kind == Kind::use)
            out.shapes.push_back(child);
    }
    return out;
}

std::optional<Mask> Document::mask(std::string_view id) const {
    const std::size_t at = find(id);
    if (at == none || elements[at].kind != Kind::mask)
        return std::nullopt;
    Mask out;
    out.element = at;
    const auto own =
        [&](std::string_view name) -> std::optional<std::pair<std::size_t, std::string_view>> {
        if (const auto value = elements[at].attribute(name))
            return std::pair{at, *value};
        return std::nullopt;
    };
    out.units = units_from(own("maskUnits"), Units::object_bounding_box);
    out.content_units = units_from(own("maskContentUnits"), Units::user_space_on_use);
    const auto fallback = [&](double fraction, char axis) {
        return out.units == Units::object_bounding_box
                   ? fraction
                   : user_units({fraction * 100, Length::Unit::percent}, at, axis);
    };
    out.x = coordinate(*this, own("x"), out.units, 'x', fallback(-0.1, 'x'));
    out.y = coordinate(*this, own("y"), out.units, 'y', fallback(-0.1, 'y'));
    out.width = coordinate(*this, own("width"), out.units, 'x', fallback(1.2, 'x'));
    out.height = coordinate(*this, own("height"), out.units, 'y', fallback(1.2, 'y'));
    const auto type = elements[at].attribute("mask-type");
    out.luminance = !type || trimmed(*type) != "alpha";
    return out;
}

std::optional<Use> Document::use(std::size_t at) const {
    if (elements[at].kind != Kind::use)
        return std::nullopt;
    const std::size_t target = target_of(*this, at);
    if (target == none)
        return std::nullopt;
    for (std::size_t up = at; up != none; up = elements[up].parent)
        if (up == target)
            return std::nullopt;  // itself or an ancestor: a cycle
    Use out;
    out.target = target;
    const double x = length_of(at, "x", 'x'), y = length_of(at, "y", 'y');
    out.transform = geom::AffineD{1, 0, 0, 1, x, y};
    const Element& drawn = elements[target];
    if (drawn.kind == Kind::symbol || drawn.kind == Kind::svg) {
        // The viewport: the <use>'s size when it gives one, else the target's, else 100%.
        const auto size = [&](std::string_view name, char axis) {
            if (elements[at].attribute(name))
                return length_of(at, name, axis);
            if (drawn.attribute(name))
                return length_of(target, name, axis);
            return user_units({100, Length::Unit::percent}, at, axis);
        };
        const double width = size("width", 'x'), height = size("height", 'y');
        // SVG 2: a symbol's x and y place it, as a nested <svg>'s do.
        out.transform =
            out.transform *
            geom::AffineD{1, 0, 0, 1, length_of(target, "x", 'x'), length_of(target, "y", 'y')};
        if (const auto box = drawn.attribute("viewBox"))
            if (const auto parsed = view_box_of(*box)) {
                AspectRatio ratio;
                if (const auto written = drawn.attribute("preserveAspectRatio"))
                    ratio = parse_aspect_ratio(*written).value_or(AspectRatio{});
                out.transform = out.transform * fit(*parsed, width, height, ratio);
            }
    }
    return out;
}

std::optional<Image> Document::image(std::size_t at) const {
    if (elements[at].kind != Kind::image)
        return std::nullopt;
    Image out;
    out.href = std::string(trimmed(elements[at].attribute("href").value_or("")));
    out.x = length_of(at, "x", 'x'), out.y = length_of(at, "y", 'y');
    out.width = length_of(at, "width", 'x'), out.height = length_of(at, "height", 'y');
    if (const auto written = elements[at].attribute("preserveAspectRatio"))
        out.aspect_ratio = parse_aspect_ratio(*written).value_or(AspectRatio{});
    std::string_view href = out.href;
    if (href.starts_with("data:")) {
        const std::size_t comma = href.find(',');
        if (comma == std::string_view::npos)
            return out;
        std::string_view head = href.substr(5, comma - 5);
        const std::string_view body = href.substr(comma + 1);
        const bool base64 = head.ends_with(";base64");
        if (base64)
            head.remove_suffix(7);
        out.media_type = std::string(head.substr(0, head.find(';')));
        if (base64) {
            // Whitespace is allowed inside a data URL's base64 (it wraps in a document).
            std::string packed;
            for (const char letter : body)
                if (letter != ' ' && letter != '\n' && letter != '\r' && letter != '\t')
                    packed += letter;
            if (auto bytes = mlibs::base64::decode(packed))
                out.data = std::move(*bytes);
        } else {
            out.data.assign(body.begin(), body.end());
        }
    }
    return out;
}

void check_references(Document& document) {
    const auto problem = [&](std::size_t at, std::string message) {
        document.problems.push_back(
            {document.file, document.elements[at].where,
             std::format("<{}>: {}", document.elements[at].name, std::move(message))});
    };
    for (std::size_t at = 0; at < document.elements.size(); ++at) {
        const Element& element = document.elements[at];
        const Style& style = document.styles[at];
        for (const auto& [name, paint] :
             {std::pair{"fill", &style.fill}, std::pair{"stroke", &style.stroke}}) {
            if (paint->kind != Paint::Kind::server)
                continue;
            const std::size_t server = document.find(paint->server);
            const bool is_server =
                server != none && (is_gradient(document.elements[server].kind) ||
                                   document.elements[server].kind == Kind::pattern);
            // Only an element that draws says it: a group's value is its children's to use.
            const bool draws = element.kind == Kind::path || element.kind == Kind::rect ||
                               element.kind == Kind::circle || element.kind == Kind::ellipse ||
                               element.kind == Kind::line || element.kind == Kind::polyline ||
                               element.kind == Kind::polygon || element.kind == Kind::text;
            if (!is_server && draws && element.attribute(name))
                problem(at, std::format("{} refers to #{}, {}: {}", name, paint->server,
                                        server == none ? "which is not there"
                                                       : "which is not a paint server",
                                        paint->fallback ? "its fallback colour is used"
                                                        : "none is drawn"));
        }
        const auto refers = [&](std::string_view name, const std::string& id, Kind wanted) {
            if (id.empty() || !element.attribute(name))
                return;
            const std::size_t found = document.find(id);
            if (found == none || document.elements[found].kind != wanted)
                problem(at, std::format("{} refers to #{}, {}", name, id,
                                        found == none
                                            ? "which is not there"
                                            : std::format("which is not a <{}>", name_of(wanted))));
        };
        refers("clip-path", style.clip_path, Kind::clip_path);
        refers("mask", style.mask, Kind::mask);
        if (element.kind == Kind::use) {
            const std::size_t target = target_of(document, at);
            if (target == none)
                problem(at, std::format("href=\"{}\" refers to nothing here: nothing is drawn",
                                        element.attribute("href").value_or("")));
            else if (!document.use(at))
                problem(at,
                        std::format("href=\"{}\" refers to itself or an ancestor: nothing is drawn",
                                    element.attribute("href").value_or("")));
        }
        if (is_gradient(element.kind) || element.kind == Kind::pattern)
            if (const auto href = element.attribute("href")) {
                const std::size_t target = target_of(document, at);
                const bool same_family =
                    target != none &&
                    (is_gradient(element.kind) ? is_gradient(document.elements[target].kind)
                                               : document.elements[target].kind == Kind::pattern);
                if (!same_family)
                    problem(at,
                            std::format("href=\"{}\" refers to no {}: its own attributes alone",
                                        *href, is_gradient(element.kind) ? "gradient" : "pattern"));
            }
    }
}

}  // namespace mlibs::svg
