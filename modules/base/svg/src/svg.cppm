// mlibs.svg — static SVG as data. `read` turns a document's text into a model: its elements in
// order (each with its attributes as written, every one kept, and its own transform), the root's
// viewport and viewBox, lengths resolved to user units, the shapes' outlines as path data; and
// every problem at its line and column, as a value the caller shows or ignores. A document that
// is not XML, or whose root is not <svg>, is refused; an element with a value it cannot take is
// kept and its problem said (SVG draws what it can: a path up to where its data breaks).
//
//     auto document = mlibs::svg::read(text, "logo.svg");
//     if (!document) return document.error().front().text();  // logo.svg:3:14: …
//     for (std::size_t at = 0; at < document->elements.size(); ++at)
//         if (auto outline = document->outline(at)) …;  // in the element's own user space
export module mlibs.svg;

import std;
import mlibs.geom;

export namespace mlibs::svg {

enum class Kind : std::uint8_t {
    svg,
    g,
    defs,
    symbol,
    use,
    path,
    rect,
    circle,
    ellipse,
    line,
    polyline,
    polygon,
    text,
    tspan,
    text_path,
    image,
    linear_gradient,
    radial_gradient,
    stop,
    pattern,
    clip_path,
    mask,
    marker,
    filter,
    style,
    title,
    desc,
    metadata,
    a,
    switch_,
    other,  // other: kept, not drawn
};

// The element's name as SVG spells it ("linearGradient", "clipPath"…); "other" for one SVG does
// not define.
[[nodiscard]] std::string_view name_of(Kind kind) noexcept;

// Where in the text: lines and columns from 1, a column counting bytes.
struct Where {
    std::size_t line = 0, column = 0;
};

struct Problem {
    std::string file;
    Where where;
    std::string message;
    // file:line:column: message
    [[nodiscard]] std::string text() const;
};

struct Length {
    enum class Unit : std::uint8_t { none, px, pt, pc, mm, cm, in, em, ex, percent };
    double value = 0;
    Unit unit = Unit::none;
};

// A length as written: a number, then a unit or none; nothing for text that is not one.
[[nodiscard]] std::optional<Length> parse_length(std::string_view text);

// A transform list as written (`translate(10 20) rotate(45 5 5) matrix(…)`, commas or spaces
// between); nothing for one that is not.
[[nodiscard]] std::optional<geom::AffineD> parse_transform(std::string_view text);

struct ViewBox {
    double x = 0, y = 0, width = 0, height = 0;
};

// How a viewBox is fitted into its viewport (`preserveAspectRatio`).
struct AspectRatio {
    enum class Align : std::uint8_t {
        none,
        x_min_y_min,
        x_mid_y_min,
        x_max_y_min,
        x_min_y_mid,
        x_mid_y_mid,
        x_max_y_mid,
        x_min_y_max,
        x_mid_y_max,
        x_max_y_max,
    };
    Align align = Align::x_mid_y_mid;
    bool slice = false;  // cover the viewport rather than meet it
};

// The transform that fits `box` into a viewport `width` × `height` as `ratio` says.
[[nodiscard]] geom::AffineD fit(const ViewBox& box, double width, double height,
                                const AspectRatio& ratio = {});

inline constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

struct Element {
    Kind kind = Kind::other;
    std::string name;  // as written, without a namespace prefix
    std::string id;
    std::vector<std::pair<std::string, std::string>> attributes;  // as written, in order
    std::string text;           // character data directly inside (a text's, a style sheet's)
    geom::AffineD transform;    // its own `transform` (identity when it has none)
    std::size_t parent = none;  // the root has none
    std::vector<std::size_t> children;
    Where where;

    // The value of attribute `name` as written (`xlink:href` and `href` alike), or nothing.
    [[nodiscard]] std::optional<std::string_view> attribute(std::string_view name) const;
};

struct Document {
    std::string file;
    std::vector<Element> elements;  // in document order; the root <svg> first
    double width = 0, height = 0;   // the root viewport, in user units (100% of 100 when not said)
    std::optional<ViewBox> view_box;
    AspectRatio aspect_ratio;
    std::map<std::string, std::size_t, std::less<>> ids;
    std::vector<Problem> problems;  // what was kept despite them

    // The element with that id, or `none`.
    [[nodiscard]] std::size_t find(std::string_view id) const;
    // A length of element `at` in user units: percentages of the nearest viewport's width,
    // height or their normalised diagonal (`axis` 'x', 'y' or 'd'), em and ex of 16 px for now.
    [[nodiscard]] double user_units(const Length& length, std::size_t at, char axis) const;
    // An attribute of element `at` read as a length in user units; `otherwise` when absent or not
    // a length (`read` records a problem for the second).
    [[nodiscard]] double length_of(std::size_t at, std::string_view attribute, char axis,
                                   double otherwise = 0) const;
    // The transform from element `at`'s user space to the root viewport's: every ancestor's
    // transform and each nested <svg>'s viewport, then the root's viewBox.
    [[nodiscard]] geom::AffineD to_root(std::size_t at) const;
    // The outline of a shape (path, rect, circle, ellipse, line, polyline, polygon) in its own user
    // space, before its transform: rectangles' rounded corners and ellipses as cubics, as SVG
    // defines them. Nothing for another element, or a shape SVG does not draw (a rectangle with a
    // zero width, a circle with no radius).
    [[nodiscard]] std::optional<geom::PathData> outline(std::size_t at) const;
};

struct Limits {
    std::size_t elements = 1 << 20;  // more: refused
    std::size_t depth = 1024;        // nesting
};

// The document `text` (file `file`, for the problems' text); its problems as values, or why it is
// refused (not XML, its root is not <svg>, over the limits).
[[nodiscard]] std::expected<Document, std::vector<Problem>>
read(std::string_view text, std::string_view file = "image.svg", const Limits& limits = {});

}  // namespace mlibs::svg

namespace mlibs::svg {
// The implementation's, shared by its units: a name's kind, a number taken from the front of text.
Kind kind_of(std::string_view name) noexcept;
std::optional<double> take_number(std::string_view& text);
}  // namespace mlibs::svg
