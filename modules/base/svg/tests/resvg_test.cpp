// mlibs.svg against resvg's test suite: the static cases of 35 of its directories (shapes, the
// structure that places them, painting, paint servers; tests/data/resvg, with usvg 0.51.0's output
// for each). usvg resolves a document into the shapes it draws; the same reader reads both, and the
// shapes drawn must agree one by one: their order and ids, fill and stroke (colour to 8 bits, or
// the gradient's stops and spread), opacities, the stroke's width, caps, joins and dashes, and the
// exact bounding box in the root viewport.
import std;
import mcpplibs.mtest;
import mlibs.geom;
import mlibs.svg;

using namespace mcpplibs::mtest;
namespace svg = mlibs::svg;
namespace geom = mlibs::geom;

namespace {

std::filesystem::path data_dir() {
    return std::filesystem::path(std::source_location::current().file_name()).parent_path() /
           "data" / "resvg";
}

struct Case {
    std::string name;  // directory.case
    std::string source;
    std::optional<std::string> reference;  // usvg's output; none where usvg refuses the file
};

// Each data file: records, each after a line "%%% <name>.svg" or "%%% <name>.usvg.svg".
std::vector<Case> cases() {
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(data_dir()))
        if (entry.path().extension() == ".txt")
            files.push_back(entry.path());
    std::ranges::sort(files);
    std::vector<Case> out;
    for (const auto& file : files) {
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        const std::string directory = file.stem().string();
        std::string* into = nullptr;
        for (std::size_t at = 0; at < text.size();) {
            std::size_t end = text.find('\n', at);
            if (end == std::string::npos)
                end = text.size();
            const std::string_view line(text.data() + at, end - at);
            if (line.starts_with("%%% ")) {
                const std::string_view name = line.substr(4);
                if (name.ends_with(".usvg.svg")) {
                    out.back().reference.emplace();
                    into = &*out.back().reference;
                } else {
                    out.push_back(
                        {directory + "." + std::string(name.substr(0, name.size() - 4)), {}, {}});
                    into = &out.back().source;
                }
            } else if (into) {
                into->append(line);
                into->push_back('\n');
            }
            at = end + 1;
        }
    }
    return out;
}

geom::AffineD inverse(const geom::AffineD& m) {
    const double determinant = m.a * m.d - m.b * m.c;
    if (determinant == 0)
        return {0, 0, 0, 0, 0, 0};
    return {m.d / determinant,
            -m.b / determinant,
            -m.c / determinant,
            m.a / determinant,
            (m.c * m.f - m.d * m.e) / determinant,
            (m.b * m.e - m.a * m.f) / determinant};
}

// A paint as drawn: none, a colour, or a gradient's stops and spread (a pattern by its kind).
struct Drawn {
    enum class Kind : std::uint8_t { none, color, linear, radial, pattern } kind = Kind::none;
    geom::Color color;
    float opacity = 1;
    svg::Gradient::Spread spread = svg::Gradient::Spread::pad;
    std::vector<svg::Stop> stops;
};

struct Shape {
    std::string id;
    Drawn fill, stroke;
    float opacity = 1;  // the element's and every ancestor's (each <use> on the way included)
    geom::FillRule fill_rule = geom::FillRule::nonzero;
    double stroke_width = 0;
    svg::LineCap cap = svg::LineCap::butt;
    svg::LineJoin join = svg::LineJoin::miter;
    double miter_limit = 4;
    std::vector<double> dashes;
    double dash_offset = 0;
    geom::Rect box;  // in the root viewport
};

// What a renderer draws for a paint: a colour's alpha joins the opacity; a gradient with no stops
// draws its fallback or nothing, with one stop (or a radial one with no radius) a colour; a server
// in objectBoundingBox units on a shape whose box has no width or height draws its fallback or
// nothing; of stops at the same offset only the first and the last count.
Drawn drawn_paint(const svg::Document& document, const svg::Paint& paint, float opacity,
                  const std::optional<geom::Rect>& own_box) {
    Drawn out;
    out.opacity = opacity;
    const auto fallback = [&] {
        if (paint.fallback && paint.color.a > 0) {
            out.kind = Drawn::Kind::color;
            out.color = paint.color;
            out.opacity *= paint.color.a;
        }
    };
    const bool flat = !own_box || own_box->width <= 0 || own_box->height <= 0;
    switch (paint.kind) {
        case svg::Paint::Kind::color:
            out.kind = Drawn::Kind::color;
            out.color = paint.color;
            out.opacity *= paint.color.a;
            break;
        case svg::Paint::Kind::server:
            if (auto gradient = document.gradient(paint.server)) {
                if (gradient->stops.empty()) {
                    fallback();
                    break;
                }
                if (gradient->units == svg::Units::object_bounding_box && flat) {
                    fallback();
                    break;
                }
                if (gradient->stops.size() == 1 || (gradient->radial && gradient->r <= 0)) {
                    const svg::Stop& last = gradient->stops.back();
                    out.kind = Drawn::Kind::color;
                    out.color = last.color;
                    out.opacity *= last.opacity * last.color.a;
                    break;
                }
                out.kind = gradient->radial ? Drawn::Kind::radial : Drawn::Kind::linear;
                out.spread = gradient->spread;
                for (std::size_t index = 0; index < gradient->stops.size(); ++index) {
                    const auto& stops = gradient->stops;
                    const bool inside = index > 0 && index + 1 < stops.size() &&
                                        stops[index - 1].offset == stops[index].offset &&
                                        stops[index + 1].offset == stops[index].offset;
                    if (inside)
                        continue;
                    svg::Stop stop = stops[index];
                    stop.opacity *= stop.color.a;
                    out.stops.push_back(stop);
                }
            } else if (const auto pattern = document.pattern(paint.server)) {
                if (pattern->units == svg::Units::object_bounding_box && flat)
                    fallback();
                else
                    out.kind = Drawn::Kind::pattern;
            } else {
                fallback();
            }
            break;
        default:
            break;
    }
    return out;
}

bool is_shape(svg::Kind kind) {
    using enum svg::Kind;
    return kind == path || kind == rect || kind == circle || kind == ellipse || kind == line ||
           kind == polyline || kind == polygon;
}

// The shapes a document draws, in order: through groups, nested viewports and <use>, past what
// only other elements refer to (definitions, symbols, servers, clip paths, masks, markers). An
// element a <use> draws takes its style from the <use> (Document::style_in), and its context-fill
// and context-stroke are the <use>'s fill and stroke.
struct Walker {
    const svg::Document& document;
    std::vector<Shape> shapes;
    std::vector<std::size_t> instancing;  // the <use> elements being expanded
    std::vector<svg::Style> contexts;     // their styles, context paints resolved

    // `parent_space`: the parent's user space to the root viewport's; `inherited`: in an
    // instance, the instance parent's style.
    void walk(std::size_t at, const geom::AffineD& parent_space, float opacity,
              const svg::Style* inherited) {
        const svg::Element& element = document.elements[at];
        const svg::Style style = inherited ? document.style_in(at, *inherited) : document.style(at);
        if (!style.display)
            return;
        // This element's own step: what to_root adds below its parent.
        const geom::AffineD own =
            element.parent == svg::none
                ? document.to_root(at)
                : inverse(document.to_root(element.parent)) * document.to_root(at);
        if (own.a * own.d - own.b * own.c == 0)
            return;  // a transform that cannot be inverted: nothing of it drawn
        const geom::AffineD space = parent_space * own;
        opacity *= style.opacity;
        const svg::Style* passed = inherited ? &style : nullptr;
        switch (element.kind) {
            case svg::Kind::svg:
            case svg::Kind::g:
            case svg::Kind::a:
                for (const std::size_t child : element.children)
                    walk(child, space, opacity, passed);
                break;
            case svg::Kind::use:
                if (const auto placed = document.use(at);
                    placed && !std::ranges::contains(instancing, at)) {
                    instancing.push_back(at);
                    svg::Style context = style;
                    context.fill = resolved(style.fill);
                    context.stroke = resolved(style.stroke);
                    contexts.push_back(context);
                    const svg::Element& target = document.elements[placed->target];
                    // The target's own step (or a symbol's children's) below the use's
                    // placement: its translation, and a symbol's viewBox fitted.
                    const geom::AffineD base = space * placed->transform;
                    if (target.kind == svg::Kind::symbol || target.kind == svg::Kind::svg) {
                        // Its viewport is the placement; its children drawn in it.
                        const svg::Style held = document.style_in(placed->target, style);
                        for (const std::size_t child : target.children)
                            walk(child, base, opacity * held.opacity, &held);
                    } else {
                        walk(placed->target, base, opacity, &style);
                    }
                    contexts.pop_back();
                    instancing.pop_back();
                }
                break;
            default:
                if (is_shape(element.kind))
                    shape(at, style, space, opacity);
                break;
        }
    }

    // A context paint: the innermost <use>'s; none outside one.
    svg::Paint resolved(const svg::Paint& paint) const {
        if (paint.kind == svg::Paint::Kind::context_fill)
            return contexts.empty() ? svg::Paint{} : contexts.back().fill;
        if (paint.kind == svg::Paint::Kind::context_stroke)
            return contexts.empty() ? svg::Paint{} : contexts.back().stroke;
        return paint;
    }

    void shape(std::size_t at, const svg::Style& style, const geom::AffineD& space, float opacity) {
        if (!style.visible)
            return;
        const auto own_box = document.bounding_box(at);
        Shape out;
        out.id = std::string(document.elements[at].id);
        out.fill = drawn_paint(document, resolved(style.fill), style.fill_opacity, own_box);
        out.stroke = style.stroke_width > 0 ? drawn_paint(document, resolved(style.stroke),
                                                          style.stroke_opacity, own_box)
                                            : Drawn{};
        if (out.fill.kind == Drawn::Kind::none && out.stroke.kind == Drawn::Kind::none)
            return;
        const auto box = document.bounding_box(at, space);
        if (!box)
            return;
        out.box = *box;
        out.opacity = opacity;
        out.fill_rule = style.fill_rule;
        if (out.stroke.kind != Drawn::Kind::none) {
            out.stroke_width = style.stroke_width;
            out.cap = style.stroke_linecap;
            // SVG 2's arcs join, where a renderer has none, falls back to miter (as usvg's does).
            out.join = style.stroke_linejoin == svg::LineJoin::arcs ? svg::LineJoin::miter
                                                                    : style.stroke_linejoin;
            out.miter_limit = style.stroke_miterlimit;
            const auto dashes = document.dashes(at);
            out.dashes = dashes.lengths;
            out.dash_offset = dashes.offset;
        }
        shapes.push_back(std::move(out));
    }
};

std::vector<Shape> shapes_of(const svg::Document& document) {
    Walker walker{document, {}, {}, {}};
    // The root's background-color under its viewport.
    if (const geom::Color under = document.style(0).background; under.a > 0) {
        Shape background;
        background.fill = {Drawn::Kind::color, under, under.a, {}, {}};
        background.box = {0, 0, static_cast<float>(document.width),
                          static_cast<float>(document.height)};
        walker.shapes.push_back(std::move(background));
    }
    walker.walk(0, {}, 1, nullptr);
    return std::move(walker.shapes);
}

bool close_to(double got, double want, double within) {
    return std::abs(got - want) <= within;
}

// usvg writes numbers as 32-bit floats and colours as 8-bit hex, a colour's alpha in 8 bits too
// (an opacity from one within one step of 255).
constexpr double length_within = 1e-3, fraction_within = 1e-5, alpha_within = 1.0 / 255;

bool same_colour(const geom::Color& got, const geom::Color& want) {
    const auto byte = [](float channel) {
        return std::lround(std::clamp(channel, 0.f, 1.f) * 255);
    };
    return byte(got.r) == byte(want.r) && byte(got.g) == byte(want.g) &&
           byte(got.b) == byte(want.b);
}

std::string compare_paint(std::string_view which, const Drawn& got, const Drawn& want) {
    if (got.kind != want.kind)
        return std::format("{} is of kind {}, usvg's {}", which, std::to_underlying(got.kind),
                           std::to_underlying(want.kind));
    if (!close_to(got.opacity, want.opacity, alpha_within))
        return std::format("{} opacity {}, usvg's {}", which, got.opacity, want.opacity);
    if (got.kind == Drawn::Kind::color && !same_colour(got.color, want.color))
        return std::format("{} colour {} {} {}, usvg's {} {} {}", which, got.color.r, got.color.g,
                           got.color.b, want.color.r, want.color.g, want.color.b);
    if (got.kind == Drawn::Kind::linear || got.kind == Drawn::Kind::radial) {
        if (got.spread != want.spread)
            return std::format("{} spread differs", which);
        if (got.stops.size() != want.stops.size())
            return std::format("{} has {} stops, usvg's {}", which, got.stops.size(),
                               want.stops.size());
        for (std::size_t index = 0; index < got.stops.size(); ++index) {
            const auto& mine = got.stops[index];
            const auto& theirs = want.stops[index];
            if (!close_to(mine.offset, theirs.offset, fraction_within) ||
                !same_colour(mine.color, theirs.color) ||
                !close_to(mine.opacity, theirs.opacity, alpha_within))
                return std::format("{} stop {}: {} ({} {} {}) {}, usvg's {} ({} {} {}) {}", which,
                                   index, mine.offset, mine.color.r, mine.color.g, mine.color.b,
                                   mine.opacity, theirs.offset, theirs.color.r, theirs.color.g,
                                   theirs.color.b, theirs.opacity);
        }
    }
    return {};
}

std::string compare(const Shape& got, const Shape& want) {
    if (!got.id.empty() && !want.id.empty() && got.id != want.id)
        return std::format("id {}, usvg's {}", got.id, want.id);
    if (auto fill = compare_paint("fill", got.fill, want.fill); !fill.empty())
        return fill;
    if (auto stroke = compare_paint("stroke", got.stroke, want.stroke); !stroke.empty())
        return stroke;
    if (!close_to(got.opacity, want.opacity, fraction_within))
        return std::format("opacity {}, usvg's {}", got.opacity, want.opacity);
    if (got.fill.kind != Drawn::Kind::none && got.fill_rule != want.fill_rule)
        return "fill-rule differs";
    if (got.stroke.kind != Drawn::Kind::none) {
        if (!close_to(got.stroke_width, want.stroke_width, length_within))
            return std::format("stroke-width {}, usvg's {}", got.stroke_width, want.stroke_width);
        if (got.cap != want.cap || got.join != want.join)
            return "caps or joins differ";
        if (got.join == svg::LineJoin::miter &&
            !close_to(got.miter_limit, want.miter_limit, length_within))
            return std::format("miter limit {}, usvg's {}", got.miter_limit, want.miter_limit);
        // An endless length (a pathLength of 0): usvg writes the outline's length and one more.
        const double extent = std::max(want.box.width, want.box.height);
        if (got.dashes.size() != want.dashes.size() ||
            !std::ranges::equal(got.dashes, want.dashes,
                                [&](double mine, double theirs) {
                                    return std::isinf(mine) ? theirs > extent
                                                            : close_to(mine, theirs, length_within);
                                }) ||
            !close_to(got.dash_offset, want.dash_offset, length_within))
            return std::format("dashes {} offset {}, usvg's {} offset {}", got.dashes,
                               got.dash_offset, want.dashes, want.dash_offset);
    }
    const auto& mine = got.box;
    const auto& theirs = want.box;
    const double within =
        length_within * std::max({1.0, std::abs(double(theirs.x)), std::abs(double(theirs.y)),
                                  double(theirs.width), double(theirs.height)});
    if (!close_to(mine.x, theirs.x, within) || !close_to(mine.y, theirs.y, within) ||
        !close_to(mine.width, theirs.width, within) ||
        !close_to(mine.height, theirs.height, within))
        return std::format("box {} {} {} {}, usvg's {} {} {} {}", mine.x, mine.y, mine.width,
                           mine.height, theirs.x, theirs.y, theirs.width, theirs.height);
    return {};
}

// Where usvg departs from the specifications, the reader keeps to them. Each must still differ: a
// case that no longer does is taken off.
constexpr std::array<std::pair<std::string_view, std::string_view>, 3> departures{{
    {"painting.fill.rgba-0-127-0-50percent",
     "CSS Color 4 takes a percentage alpha in rgba()'s legacy syntax (green at half); usvg refuses "
     "the colour (black)"},
    {"painting.stroke-miterlimit.invalid-value",
     "a stroke-miterlimit below 1 is not valid, so the declaration is left out (4); usvg clamps it "
     "to 1"},
    {"painting.stroke-width.negative",
     "a negative stroke-width is not valid, so the declaration is left out (1); usvg draws no "
     "stroke"},
}};

}  // namespace

static UTest suite{
    "svg.resvg", [] {
        "the shapes drawn, one by one as usvg draws them: paint, opacity, stroke and exact box"_test =
            [] {
                const auto all = cases();
                std::size_t compared = 0, shapes = 0, refused = 0;
                std::vector<std::string> differences;
                std::vector<std::string_view> departed;
                for (const auto& each : all) {
                    const auto source = svg::read(each.source, each.name);
                    if (!each.reference) {
                        ++refused;  // usvg refuses it: read or not, nothing to compare
                        continue;
                    }
                    const auto reference = svg::read(*each.reference, each.name + ".usvg");
                    std::vector<std::string> here;
                    if (!reference) {
                        here.push_back(each.name + ": usvg's output not read");
                    } else if (!source) {
                        here.push_back(each.name + ": not read");
                    } else {
                        ++compared;
                        const auto mine = shapes_of(*source);
                        const auto theirs = shapes_of(*reference);
                        if (mine.size() != theirs.size()) {
                            std::string ids;
                            for (const auto& shape : mine)
                                ids += " " + (shape.id.empty() ? "-" : shape.id);
                            ids += " | usvg:";
                            for (const auto& shape : theirs)
                                ids += " " + (shape.id.empty() ? "-" : shape.id);
                            here.push_back(std::format("{}: {} shapes, usvg's {}:{}", each.name,
                                                       mine.size(), theirs.size(), ids));
                        } else {
                            for (std::size_t index = 0; index < mine.size(); ++index) {
                                ++shapes;
                                if (const auto said = compare(mine[index], theirs[index]);
                                    !said.empty())
                                    here.push_back(
                                        std::format("{} #{} ({}): {}", each.name, index,
                                                    mine[index].id.empty() ? "-" : mine[index].id,
                                                    said));
                            }
                        }
                    }
                    const auto listed =
                        std::ranges::find(departures, std::string_view(each.name),
                                          &std::pair<std::string_view, std::string_view>::first);
                    if (listed != departures.end() && !here.empty()) {
                        departed.push_back(listed->first);
                        std::println("  departs: {} ({})", here.front(), listed->second);
                    } else {
                        differences.insert(differences.end(), here.begin(), here.end());
                    }
                }
                for (const auto& line : differences)
                    std::println("  {}", line);
                std::
                    println("  {} cases ({} usvg refuses), {} compared, {} shapes; {} differences, "
                            "{} where usvg departs from the specifications",
                            all.size(), refused, compared, shapes, differences.size(),
                            departed.size());
                expect(all.size() > 600 && shapes > 1200);
                expect(eq(differences.size(), std::size_t{0}));
                expect(eq(departed.size(), departures.size())) << "each departure still departs";
            };
    }};
