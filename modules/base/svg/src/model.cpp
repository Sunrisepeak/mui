// The model's values: names, numbers, lengths and transforms as SVG writes them, a viewBox fitted
// into its viewport, lengths in user units, the shapes' outlines.
module mlibs.svg;

import std;
import mlibs.geom;
import mlibs.math;

namespace mlibs::svg {

namespace {

namespace det = mlibs::math::det;

constexpr std::array<std::pair<Kind, std::string_view>, 30> names{{
    {Kind::svg, "svg"},
    {Kind::g, "g"},
    {Kind::defs, "defs"},
    {Kind::symbol, "symbol"},
    {Kind::use, "use"},
    {Kind::path, "path"},
    {Kind::rect, "rect"},
    {Kind::circle, "circle"},
    {Kind::ellipse, "ellipse"},
    {Kind::line, "line"},
    {Kind::polyline, "polyline"},
    {Kind::polygon, "polygon"},
    {Kind::text, "text"},
    {Kind::tspan, "tspan"},
    {Kind::text_path, "textPath"},
    {Kind::image, "image"},
    {Kind::linear_gradient, "linearGradient"},
    {Kind::radial_gradient, "radialGradient"},
    {Kind::stop, "stop"},
    {Kind::pattern, "pattern"},
    {Kind::clip_path, "clipPath"},
    {Kind::mask, "mask"},
    {Kind::marker, "marker"},
    {Kind::filter, "filter"},
    {Kind::style, "style"},
    {Kind::title, "title"},
    {Kind::desc, "desc"},
    {Kind::metadata, "metadata"},
    {Kind::a, "a"},
    {Kind::switch_, "switch"},
}};

bool space(char letter) {
    return letter == ' ' || letter == '\t' || letter == '\n' || letter == '\r';
}

void skip_space(std::string_view& text) {
    while (!text.empty() && space(text.front()))
        text.remove_prefix(1);
}

void skip_separator(std::string_view& text) {
    skip_space(text);
    if (!text.empty() && text.front() == ',') {
        text.remove_prefix(1);
        skip_space(text);
    }
}

}  // namespace

// A number as SVG writes it: a sign, digits with a point or without, an exponent; consumed from
// `text`. Nothing (and `text` unchanged) when none starts there.
std::optional<double> take_number(std::string_view& text) {
    std::size_t at = 0;
    if (at < text.size() && (text[at] == '+' || text[at] == '-'))
        ++at;
    const std::size_t digits_from = at;
    while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])))
        ++at;
    bool any = at > digits_from;
    if (at < text.size() && text[at] == '.') {
        const std::size_t fraction_from = ++at;
        while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])))
            ++at;
        any = any || at > fraction_from;
    }
    if (!any)
        return std::nullopt;
    if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
        std::size_t exponent = at + 1;
        if (exponent < text.size() && (text[exponent] == '+' || text[exponent] == '-'))
            ++exponent;
        if (exponent < text.size() && std::isdigit(static_cast<unsigned char>(text[exponent]))) {
            while (exponent < text.size() &&
                   std::isdigit(static_cast<unsigned char>(text[exponent])))
                ++exponent;
            at = exponent;
        }
    }
    std::string_view written = text.substr(0, at);
    if (written.front() == '+')
        written.remove_prefix(1);
    double value = 0;
    const auto [end, failed] =
        std::from_chars(written.data(), written.data() + written.size(), value);
    if (failed != std::errc{} || end != written.data() + written.size())
        return std::nullopt;
    text.remove_prefix(at);
    return value;
}

std::string_view name_of(Kind kind) noexcept {
    for (const auto& [known, name] : names)
        if (known == kind)
            return name;
    return "other";
}

Kind kind_of(std::string_view name) noexcept {
    for (const auto& [kind, known] : names)
        if (known == name)
            return kind;
    return Kind::other;
}

std::string Problem::text() const {
    return std::format("{}:{}:{}: {}", file, where.line, where.column, message);
}

std::optional<Length> parse_length(std::string_view text) {
    skip_space(text);
    const auto value = take_number(text);
    if (!value)
        return std::nullopt;
    while (!text.empty() && space(text.back()))
        text.remove_suffix(1);
    constexpr std::array<std::pair<std::string_view, Length::Unit>, 10> units{{
        {"", Length::Unit::none},
        {"px", Length::Unit::px},
        {"pt", Length::Unit::pt},
        {"pc", Length::Unit::pc},
        {"mm", Length::Unit::mm},
        {"cm", Length::Unit::cm},
        {"in", Length::Unit::in},
        {"em", Length::Unit::em},
        {"ex", Length::Unit::ex},
        {"%", Length::Unit::percent},
    }};
    for (const auto& [written, unit] : units)
        if (text == written)
            return Length{*value, unit};
    return std::nullopt;
}

std::optional<geom::AffineD> parse_transform(std::string_view text) {
    geom::AffineD out;
    skip_space(text);
    while (!text.empty()) {
        std::size_t name_end = 0;
        while (name_end < text.size() && std::isalpha(static_cast<unsigned char>(text[name_end])))
            ++name_end;
        const std::string_view name = text.substr(0, name_end);
        text.remove_prefix(name_end);
        skip_space(text);
        if (text.empty() || text.front() != '(')
            return std::nullopt;
        text.remove_prefix(1);
        std::vector<double> values;
        skip_space(text);
        while (!text.empty() && text.front() != ')') {
            const auto value = take_number(text);
            if (!value)
                return std::nullopt;
            values.push_back(*value);
            skip_separator(text);
        }
        if (text.empty())
            return std::nullopt;
        text.remove_prefix(1);  // ')'
        const auto count = values.size();
        geom::AffineD step;
        if (name == "matrix" && count == 6) {
            step = {values[0], values[1], values[2], values[3], values[4], values[5]};
        } else if (name == "translate" && (count == 1 || count == 2)) {
            step = {1, 0, 0, 1, values[0], count == 2 ? values[1] : 0};
        } else if (name == "scale" && (count == 1 || count == 2)) {
            step = {values[0], 0, 0, count == 2 ? values[1] : values[0], 0, 0};
        } else if (name == "rotate" && (count == 1 || count == 3)) {
            const double angle = values[0] * det::pi / 180;
            const double cosine = det::cos(angle), sine = det::sin(angle);
            step = {cosine, sine, -sine, cosine, 0, 0};
            if (count == 3) {
                const geom::AffineD there{1, 0, 0, 1, values[1], values[2]},
                    back{1, 0, 0, 1, -values[1], -values[2]};
                step = there * step * back;
            }
        } else if ((name == "skewX" || name == "skewY") && count == 1) {
            const double angle = values[0] * det::pi / 180;
            const double tangent = det::sin(angle) / det::cos(angle);
            step = name == "skewX" ? geom::AffineD{1, 0, tangent, 1, 0, 0}
                                   : geom::AffineD{1, tangent, 0, 1, 0, 0};
        } else {
            return std::nullopt;
        }
        out = out * step;
        skip_separator(text);
    }
    return out;
}

std::optional<AspectRatio> parse_aspect_ratio(std::string_view text) {
    using Align = AspectRatio::Align;
    constexpr std::array<std::pair<std::string_view, Align>, 10> aligns{{
        {"none", Align::none},
        {"xMinYMin", Align::x_min_y_min},
        {"xMidYMin", Align::x_mid_y_min},
        {"xMaxYMin", Align::x_max_y_min},
        {"xMinYMid", Align::x_min_y_mid},
        {"xMidYMid", Align::x_mid_y_mid},
        {"xMaxYMid", Align::x_max_y_mid},
        {"xMinYMax", Align::x_min_y_max},
        {"xMidYMax", Align::x_mid_y_max},
        {"xMaxYMax", Align::x_max_y_max},
    }};
    skip_space(text);
    while (!text.empty() && space(text.back()))
        text.remove_suffix(1);
    const std::size_t gap = text.find(' ');
    const std::string_view align = text.substr(0, gap);
    std::string_view rest =
        gap == std::string_view::npos ? std::string_view{} : text.substr(gap + 1);
    skip_space(rest);
    AspectRatio out;
    const auto found = std::ranges::find(aligns, align, &std::pair<std::string_view, Align>::first);
    if (found == aligns.end() || (!rest.empty() && rest != "meet" && rest != "slice"))
        return std::nullopt;
    out.align = found->second;
    out.slice = rest == "slice";
    return out;
}

geom::AffineD fit(const ViewBox& box, double width, double height, const AspectRatio& ratio) {
    if (box.width <= 0 || box.height <= 0)
        return {};
    double scale_x = width / box.width, scale_y = height / box.height;
    if (ratio.align != AspectRatio::Align::none) {
        const double scale = ratio.slice ? std::max(scale_x, scale_y) : std::min(scale_x, scale_y);
        scale_x = scale_y = scale;
    }
    double shift_x = -box.x * scale_x, shift_y = -box.y * scale_y;
    const double spare_x = width - box.width * scale_x, spare_y = height - box.height * scale_y;
    using Align = AspectRatio::Align;
    switch (ratio.align) {
        case Align::x_mid_y_min:
        case Align::x_mid_y_mid:
        case Align::x_mid_y_max:
            shift_x += spare_x / 2;
            break;
        case Align::x_max_y_min:
        case Align::x_max_y_mid:
        case Align::x_max_y_max:
            shift_x += spare_x;
            break;
        default:
            break;
    }
    switch (ratio.align) {
        case Align::x_min_y_mid:
        case Align::x_mid_y_mid:
        case Align::x_max_y_mid:
            shift_y += spare_y / 2;
            break;
        case Align::x_min_y_max:
        case Align::x_mid_y_max:
        case Align::x_max_y_max:
            shift_y += spare_y;
            break;
        default:
            break;
    }
    return {scale_x, 0, 0, scale_y, shift_x, shift_y};
}

std::optional<std::string_view> Element::attribute(std::string_view wanted) const {
    // The name as asked first: SVG 2's `href` wins over `xlink:href` when both are written.
    for (const auto& [name, value] : attributes)
        if (name == wanted)
            return value;
    for (const auto& [name, value] : attributes)
        if (name.starts_with("xlink:") && std::string_view(name).substr(6) == wanted)
            return value;
    return std::nullopt;
}

std::size_t Document::find(std::string_view id) const {
    const auto found = ids.find(id);
    return found == ids.end() ? none : found->second;
}

namespace {

// The nearest viewport of element `at`: an ancestor <svg>'s (or its own when it is one and is
// asked for its children), as width and height in that element's user units.
std::pair<double, double> size_of(const Document& document, std::size_t at);

// A nested <svg>'s viewBox, when it has one that is whole.
std::optional<ViewBox> view_box_of(const Element& element) {
    const auto box = element.attribute("viewBox");
    if (!box)
        return std::nullopt;
    std::string_view text = *box;
    std::array<double, 4> values{};
    for (double& value : values) {
        skip_separator(text);
        const auto read = take_number(text);
        if (!read)
            return std::nullopt;
        value = *read;
    }
    if (values[2] <= 0 || values[3] <= 0)
        return std::nullopt;
    return ViewBox{values[0], values[1], values[2], values[3]};
}

// The width and height of the viewport `at` is in: its nearest <svg>'s viewBox, or its size.
std::pair<double, double> viewport_of(const Document& document, std::size_t at) {
    for (std::size_t up = document.elements[at].parent; up != none;
         up = document.elements[up].parent) {
        const Element& element = document.elements[up];
        if (element.kind != Kind::svg)
            continue;
        if (up == 0)
            return document.view_box
                       ? std::pair{document.view_box->width, document.view_box->height}
                       : std::pair{document.width, document.height};
        if (const auto box = view_box_of(element))
            return {box->width, box->height};
        return size_of(document, up);
    }
    return document.view_box ? std::pair{document.view_box->width, document.view_box->height}
                             : std::pair{document.width, document.height};
}

// A nested <svg>'s size: as written, or all of the viewport it is in.
std::pair<double, double> size_of(const Document& document, std::size_t at) {
    const auto [view_width, view_height] = viewport_of(document, at);
    return {document.length_of(at, "width", 'x', view_width),
            document.length_of(at, "height", 'y', view_height)};
}

}  // namespace

double Document::user_units(const Length& length, std::size_t at, char axis) const {
    // em and ex: the element's computed font size (16 before the cascade has run).
    const double font_size = at < styles.size() ? styles[at].font_size : 16;
    switch (length.unit) {
        case Length::Unit::none:
        case Length::Unit::px:
            return length.value;
        case Length::Unit::pt:
            return length.value * 4 / 3;
        case Length::Unit::pc:
            return length.value * 16;
        case Length::Unit::mm:
            return length.value * 96 / 25.4;
        case Length::Unit::cm:
            return length.value * 96 / 2.54;
        case Length::Unit::in:
            return length.value * 96;
        case Length::Unit::em:
            return length.value * font_size;
        case Length::Unit::ex:
            return length.value * font_size / 2;
        case Length::Unit::percent:
            {
                if (at == 0 && elements.size() > 0 && (axis == 'x' || axis == 'y'))
                    return length.value / 100 * (axis == 'x' ? width : height);
                const auto [view_width, view_height] = viewport_of(*this, at);
                const double base =
                    axis == 'x' ? view_width
                    : axis == 'y'
                        ? view_height
                        : det::sqrt((view_width * view_width + view_height * view_height) / 2);
                return length.value / 100 * base;
            }
    }
    return length.value;
}

double Document::length_of(std::size_t at, std::string_view name, char axis,
                           double otherwise) const {
    const auto written = elements[at].attribute(name);
    if (!written)
        return otherwise;
    const auto length = parse_length(*written);
    return length ? user_units(*length, at, axis) : otherwise;
}

geom::AffineD Document::to_root(std::size_t at) const {
    std::vector<std::size_t> chain;
    for (std::size_t up = at; up != none; up = elements[up].parent)
        chain.push_back(up);
    // The root's transform is its viewport's (outside its viewBox).
    geom::AffineD out = elements.front().transform;
    if (view_box)
        out = out * fit(*view_box, width, height, aspect_ratio);
    for (auto step = chain.rbegin(); step != chain.rend(); ++step) {
        const std::size_t index = *step;
        const Element& element = elements[index];
        if (index == 0)
            continue;
        out = out * element.transform;
        if (element.kind == Kind::svg) {
            // A nested viewport: its position, then its viewBox fitted into its size.
            const double x = length_of(index, "x", 'x'), y = length_of(index, "y", 'y');
            out = out * geom::AffineD{1, 0, 0, 1, x, y};
            if (const auto box = view_box_of(element)) {
                const auto [view_width, view_height] = size_of(*this, index);
                const auto ratio = parse_aspect_ratio(
                    element.attribute("preserveAspectRatio").value_or("xMidYMid meet"));
                out = out * fit(*box, view_width, view_height, ratio.value_or(AspectRatio{}));
            }
        }
    }
    return out;
}

namespace {

// A quarter of an ellipse from (start) to (end) around (centre) as one cubic: the control points
// at the usual 4/3·(√2 − 1) of each radius along the tangents.
constexpr double kappa = 0.55228474983079356;

struct Builder {
    geom::PathData path;
    void move(double x, double y) {
        path.verbs.push_back(geom::PathVerb::move);
        path.points.push_back({static_cast<float>(x), static_cast<float>(y)});
    }
    void line(double x, double y) {
        path.verbs.push_back(geom::PathVerb::line);
        path.points.push_back({static_cast<float>(x), static_cast<float>(y)});
    }
    void cubic(double x1, double y1, double x2, double y2, double x, double y) {
        path.verbs.push_back(geom::PathVerb::cubic);
        path.points.push_back({static_cast<float>(x1), static_cast<float>(y1)});
        path.points.push_back({static_cast<float>(x2), static_cast<float>(y2)});
        path.points.push_back({static_cast<float>(x), static_cast<float>(y)});
    }
    void close() {
        path.verbs.push_back(geom::PathVerb::close);
    }

    // The ellipse around (cx, cy), clockwise from its right end, as SVG draws a circle.
    void ellipse(double cx, double cy, double rx, double ry) {
        const double kx = rx * kappa, ky = ry * kappa;
        move(cx + rx, cy);
        cubic(cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
        cubic(cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
        cubic(cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
        cubic(cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
        close();
    }
};

std::vector<double> numbers(std::string_view text) {
    std::vector<double> out;
    skip_space(text);
    while (!text.empty()) {
        const auto value = take_number(text);
        if (!value)
            break;
        out.push_back(*value);
        skip_separator(text);
    }
    return out;
}

}  // namespace

std::optional<geom::PathData> Document::outline(std::size_t at) const {
    const Element& element = elements[at];
    Builder build;
    switch (element.kind) {
        case Kind::path:
            {
                const auto data = element.attribute("d");
                if (!data)
                    return std::nullopt;
                auto path = geom::parse_path_data(*data);
                // Drawn up to where the data breaks (SVG's error handling): the longest beginning
                // that ends at a separator or a command and reads whole, so a repeated command
                // keeps its complete segments.
                for (std::size_t cut = path ? 0 : path.error().offset; !path && cut > 0;) {
                    --cut;
                    const char letter = (*data)[cut];
                    if (letter == ' ' || letter == ',' || letter == '\t' || letter == '\n' ||
                        letter == '\r' ||
                        (std::isalpha(static_cast<unsigned char>(letter)) && letter != 'e' &&
                         letter != 'E'))
                        path = geom::parse_path_data(data->substr(0, cut));
                }
                if (!path)
                    return std::nullopt;
                // Only moves: no segment to draw.
                if (std::ranges::all_of(path->verbs, [](geom::PathVerb verb) {
                        return verb == geom::PathVerb::move;
                    }))
                    return std::nullopt;
                return std::move(*path);
            }
        case Kind::rect:
            {
                const double x = length_of(at, "x", 'x'), y = length_of(at, "y", 'y');
                const double w = length_of(at, "width", 'x'), h = length_of(at, "height", 'y');
                if (w <= 0 || h <= 0)
                    return std::nullopt;
                const bool has_rx = element.attribute("rx").has_value(),
                           has_ry = element.attribute("ry").has_value();
                double rx = length_of(at, "rx", 'x', -1), ry = length_of(at, "ry", 'y', -1);
                // An absent or negative radius takes the other one's (SVG 2, `auto`).
                if (!has_rx || rx < 0)
                    rx = has_ry && ry >= 0 ? ry : 0;
                if (!has_ry || ry < 0)
                    ry = rx;
                rx = std::min(rx, w / 2);
                ry = std::min(ry, h / 2);
                if (rx <= 0 || ry <= 0) {
                    build.move(x, y);
                    build.line(x + w, y);
                    build.line(x + w, y + h);
                    build.line(x, y + h);
                    build.close();
                    return std::move(build.path);
                }
                const double kx = rx * kappa, ky = ry * kappa;
                build.move(x + rx, y);
                build.line(x + w - rx, y);
                build.cubic(x + w - rx + kx, y, x + w, y + ry - ky, x + w, y + ry);
                build.line(x + w, y + h - ry);
                build.cubic(x + w, y + h - ry + ky, x + w - rx + kx, y + h, x + w - rx, y + h);
                build.line(x + rx, y + h);
                build.cubic(x + rx - kx, y + h, x, y + h - ry + ky, x, y + h - ry);
                build.line(x, y + ry);
                build.cubic(x, y + ry - ky, x + rx - kx, y, x + rx, y);
                build.close();
                return std::move(build.path);
            }
        case Kind::circle:
            {
                const double r = length_of(at, "r", 'd');
                if (r <= 0)
                    return std::nullopt;
                build.ellipse(length_of(at, "cx", 'x'), length_of(at, "cy", 'y'), r, r);
                return std::move(build.path);
            }
        case Kind::ellipse:
            {
                double rx = length_of(at, "rx", 'x', -1), ry = length_of(at, "ry", 'y', -1);
                if (rx < 0)
                    rx = ry;  // SVG 2: an absent radius is the other
                if (ry < 0)
                    ry = rx;
                if (rx <= 0 || ry <= 0)
                    return std::nullopt;
                build.ellipse(length_of(at, "cx", 'x'), length_of(at, "cy", 'y'), rx, ry);
                return std::move(build.path);
            }
        case Kind::line:
            {
                build.move(length_of(at, "x1", 'x'), length_of(at, "y1", 'y'));
                build.line(length_of(at, "x2", 'x'), length_of(at, "y2", 'y'));
                return std::move(build.path);
            }
        case Kind::polyline:
        case Kind::polygon:
            {
                const auto values = numbers(element.attribute("points").value_or(""));
                if (values.size() < 4)
                    return std::nullopt;
                build.move(values[0], values[1]);
                for (std::size_t index = 2; index + 1 < values.size(); index += 2)
                    build.line(values[index], values[index + 1]);
                if (element.kind == Kind::polygon)
                    build.close();
                return std::move(build.path);
            }
        default:
            return std::nullopt;
    }
}

namespace {

// The length of an outline: lines exactly, curves by 1024 chords each (within a millionth of
// their length).
struct Along {
    double x = 0, y = 0;
};

double outline_length(const geom::PathData& path) {
    double total = 0;
    std::size_t point = 0;
    geom::Point current, start;
    for (const auto verb : path.verbs) {
        switch (verb) {
            case geom::PathVerb::move:
                current = start = path.points[point++];
                break;
            case geom::PathVerb::line:
                total += geom::distance_between(current, path.points[point]);
                current = path.points[point++];
                break;
            case geom::PathVerb::quad:
                {
                    const auto from = current, control = path.points[point],
                               to = path.points[point + 1];
                    total += geom::ArcTable::measure(1024, [&](double when) {
                                 const double rest = 1 - when;
                                 return Along{rest * rest * from.x + 2 * rest * when * control.x +
                                                  when * when * to.x,
                                              rest * rest * from.y + 2 * rest * when * control.y +
                                                  when * when * to.y};
                             }).length();
                    current = to;
                    point += 2;
                    break;
                }
            case geom::PathVerb::cubic:
                {
                    const auto from = current, first = path.points[point],
                               second = path.points[point + 1], to = path.points[point + 2];
                    total +=
                        geom::ArcTable::measure(1024, [&](double when) {
                            const double rest = 1 - when;
                            const double w0 = rest * rest * rest, w1 = 3 * rest * rest * when,
                                         w2 = 3 * rest * when * when, w3 = when * when * when;
                            return Along{w0 * from.x + w1 * first.x + w2 * second.x + w3 * to.x,
                                         w0 * from.y + w1 * first.y + w2 * second.y + w3 * to.y};
                        }).length();
                    current = to;
                    point += 3;
                    break;
                }
            case geom::PathVerb::close:
                total += geom::distance_between(current, start);
                current = start;
                break;
        }
    }
    return total;
}

}  // namespace

Dashes Document::dashes(std::size_t at) const {
    const Style& drawn = styles[at];
    Dashes out{drawn.stroke_dasharray, drawn.stroke_dashoffset};
    if (out.lengths.empty())
        return {};
    std::string_view written = elements[at].attribute("pathLength").value_or("");
    const auto author = take_number(written);
    if (!author || !written.empty() || *author < 0)
        return out;  // none, or not a length not below zero: the dashes as they are
    const auto path = outline(at);
    if (!path)
        return out;
    if (*author == 0) {
        // A scale of infinity: 0 stays 0, everything else endless.
        constexpr double endless = std::numeric_limits<double>::infinity();
        for (double& length : out.lengths)
            length = length == 0 ? 0 : endless;
        out.offset = out.offset == 0 ? 0 : endless;
        if (out.lengths.front() == endless)
            return {};
        return out;
    }
    const double scale = outline_length(*path) / *author;
    for (double& length : out.lengths)
        length *= scale;
    out.offset *= scale;
    return out;
}

}  // namespace mlibs::svg
