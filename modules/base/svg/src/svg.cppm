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

// A colour as CSS writes it: a name ("rebeccapurple"), #rgb, #rgba, #rrggbb, #rrggbbaa, rgb() and
// rgba() with numbers or percentages, hsl() and hsla(), "transparent"; nothing for one that is not
// (currentColor is the cascade's).
[[nodiscard]] std::optional<geom::Color> parse_color(std::string_view text);

// How a shape is filled or stroked.
struct Paint {
    enum class Kind : std::uint8_t { none, color, server, context_fill, context_stroke };
    Kind kind = Kind::none;
    geom::Color color = geom::Color::black();  // the colour, or a server's fallback
    std::string server;                        // url(#id)'s id: a gradient or a pattern
    bool fallback = false;                     // a server's fallback colour was given
    bool current_color = false;  // currentColor: inherited as itself, each element's own colour
};

enum class LineCap : std::uint8_t { butt, round, square };
enum class LineJoin : std::uint8_t { miter, miter_clip, round, bevel, arcs };

// The computed style of an element: every property SVG draws with, after the cascade (presentation
// attributes, then the document's style sheets by specificity and order, then the `style`
// attribute; `!important` above all) and inheritance. Lengths in user units.
struct Style {
    Paint fill{Paint::Kind::color};
    float fill_opacity = 1;
    geom::FillRule fill_rule = geom::FillRule::nonzero;
    Paint stroke;
    float stroke_opacity = 1;
    double stroke_width = 1;
    LineCap stroke_linecap = LineCap::butt;
    LineJoin stroke_linejoin = LineJoin::miter;
    double stroke_miterlimit = 4;
    std::vector<double> stroke_dasharray;  // none: empty; an odd count written twice
    double stroke_dashoffset = 0;
    float opacity = 1;
    bool display = true;  // false: display: none on it or an ancestor (nothing of it is drawn)
    bool visible = true;  // visibility: visible (inherited; a child may be visible again)
    geom::Color color = geom::Color::black();
    std::string font_family = "serif";
    double font_size = 16;
    int font_weight = 400;
    enum class FontStyle : std::uint8_t { normal, italic, oblique } font_style = FontStyle::normal;
    enum class Anchor : std::uint8_t { start, middle, end } text_anchor = Anchor::start;
    std::string clip_path, mask, filter;  // url(#id)'s id, or empty
    std::string marker_start, marker_mid, marker_end;
    geom::Color stop_color = geom::Color::black();
    float stop_opacity = 1;
    // A nested <svg>, a symbol, an image, a marker and a pattern start hidden (SVG's user-agent
    // style sheet): they clip what they hold.
    enum class Overflow : std::uint8_t { visible, hidden } overflow = Overflow::visible;
    // The space a gradient's colours are mixed in (on a gradient, its own or inherited).
    enum class Interpolation : std::uint8_t { srgb, linear_rgb } color_interpolation = Interpolation::srgb;
    // CSS's background-color: on the outermost <svg>, painted under its viewport (as browsers do
    // for an SVG document); kept on others, not drawn.
    geom::Color background = geom::Color::transparent();
};

inline constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

// The dashes a stroke is drawn with, in user units along the outline.
struct Dashes {
    std::vector<double> lengths;  // dash, gap, dash…; empty: a solid stroke
    double offset = 0;
};

// Coordinates of a paint server, clip path or mask: fractions of the element's bounding box, or
// the user space of the element that refers to it.
enum class Units : std::uint8_t { object_bounding_box, user_space_on_use };

struct Stop {
    double offset = 0;  // 0 … 1, each at least the one before
    geom::Color color = geom::Color::black();
    float opacity = 1;
};

// A linear or radial gradient, its `href` chain resolved (attributes the element does not say
// come from the one it refers to; the stops from the first in the chain that has some).
struct Gradient {
    std::size_t element = none;
    bool radial = false;
    Units units = Units::object_bounding_box;
    geom::AffineD transform;
    enum class Spread : std::uint8_t { pad, reflect, repeat } spread = Spread::pad;
    double x1 = 0, y1 = 0, x2 = 1, y2 = 0;                           // linear
    double cx = 0.5, cy = 0.5, r = 0.5, fx = 0.5, fy = 0.5, fr = 0;  // radial
    std::vector<Stop> stops;
};

// A pattern, its `href` chain resolved; `content` is the element whose children are its tile.
struct Pattern {
    std::size_t element = none, content = none;
    Units units = Units::object_bounding_box, content_units = Units::user_space_on_use;
    geom::AffineD transform;
    double x = 0, y = 0, width = 0, height = 0;
    std::optional<ViewBox> view_box;
    AspectRatio aspect_ratio;
};

struct Clip {
    std::size_t element = none;
    Units units = Units::user_space_on_use;
    geom::AffineD transform;          // the <clipPath>'s own
    std::vector<std::size_t> shapes;  // its children that clip (shapes, text, use)
};

struct Mask {
    std::size_t element = none;
    Units units = Units::object_bounding_box, content_units = Units::user_space_on_use;
    double x = -0.1, y = -0.1, width = 1.2, height = 1.2;  // in `units`
    bool luminance = true;                                 // mask-type: luminance (or alpha)
};

// What a <use> draws: the element it refers to, placed at (x, y); a <symbol> or <svg> placed at its
// own x and y too and its viewBox fitted into the width and height asked for (the transform is
// then its children's: a nested <svg>'s own viewport is replaced by this one).
struct Use {
    std::size_t target = none;
    geom::AffineD transform;  // after the <use>'s own transform: the translation and the fit
};

struct Image {
    std::string href;                // as written
    std::string media_type;          // a data URL's ("image/png"), or empty
    std::vector<std::uint8_t> data;  // a data URL's bytes, decoded; empty for a file or a link
    double x = 0, y = 0, width = 0, height = 0;
    AspectRatio aspect_ratio;
};

// A run of a text's characters that one element holds: its style is that element's.
struct TextSpan {
    std::size_t element = none;        // the <text>, <tspan>, <textPath> or <a>
    std::size_t first = 0, count = 0;  // in Text::characters
    std::size_t path = none;           // inside a <textPath>: the path it follows
    Length start_offset;               // that textPath's startOffset (a percentage of its length)
};

// A <text> as data: its characters after SVG's white-space handling (xml:space), the spans of
// them each element holds, and each character's position attributes as SVG assigns them (an
// element's lists to its own characters, a descendant's over its ancestor's; rotate's last value
// for the characters after it). Shaping them is the caller's (D-377).
struct Text {
    std::size_t element = none;
    std::u32string characters;
    std::vector<TextSpan> spans;
    std::vector<std::optional<double>> x, y;  // absolute positions, where one is given
    std::vector<double> dx, dy, rotate;       // relative shifts and rotations (degrees)
    std::optional<double> text_length;        // textLength
    bool spacing_and_glyphs = false;          // lengthAdjust="spacingAndGlyphs"
};

struct Element {
    Kind kind = Kind::other;
    std::string name;  // as written, without a namespace prefix
    std::string id;
    std::vector<std::pair<std::string, std::string>> attributes;  // as written, in order
    std::string text;  // character data directly inside (a text's, a style sheet's)
    // Children and character data in document order, for an element that has character data (a
    // text's mixed content): each a child's index, or characters with `child` none.
    struct Content {
        std::size_t child = std::numeric_limits<std::size_t>::max();
        std::string characters;
    };
    std::vector<Content> content;
    geom::AffineD transform;    // its own `transform` (identity when it has none)
    std::size_t parent = none;  // the root has none
    std::vector<std::size_t> children;
    Where where;

    // The value of attribute `name` as written, or nothing; `href` is `xlink:href` too when the
    // element has no `href` of its own (SVG 2's wins).
    [[nodiscard]] std::optional<std::string_view> attribute(std::string_view name) const;
};

// A paint as a renderer draws it on an element: nothing, a colour (its alpha joins `opacity`), a
// gradient or a pattern. A gradient with no stops draws the paint's fallback colour or nothing;
// with one stop (or a radial one with no radius) it is that stop's colour; of stops at one offset
// only the first and the last count, each stop's opacity times its colour's alpha. A server in
// objectBoundingBox units on an element whose box has no width or height, or a reference to no
// server, draws the fallback or nothing.
struct Painted {
    enum class Kind : std::uint8_t { none, color, linear, radial, pattern } kind = Kind::none;
    geom::Color color = geom::Color::black();  // a colour's, its alpha in `opacity`
    float opacity = 1;                         // the paint's opacity, a colour's alpha in it
    Gradient gradient;                         // linear, radial: its stops as drawn
    Pattern pattern;
};

// What a document draws (its rendering tree, as usvg resolves it): containers (the root, nested
// <svg>, <g>, <a>, a <use> and the instance it holds, a symbol) and what draws (shapes with an
// outline, <text>, <image>), in drawing order, each after its container. A <use> holds an instance
// of what it refers to, styled from it; context-fill and -stroke are the innermost <use>'s paints.
// Not in it: what only other elements refer to (definitions, symbols and servers outside a <use>,
// clip paths, masks, markers), what display: none takes out with all it holds, a shape or text
// that is not visible, a shape with no outline, a container whose transform cannot be inverted.
struct Drawn {
    std::size_t element = none;   // its index in `elements`
    std::size_t parent = none;    // its container's index in the tree; none for the root
    std::size_t instance = none;  // the innermost <use> it is drawn through (in the tree), or none
    geom::AffineD local;          // its user space in its container's; the root's in its viewport
    Style style;                  // as computed where it is drawn; context paints resolved
};

struct Document {
    std::string file;
    std::vector<Element> elements;  // in document order; the root <svg> first
    double width = 0, height = 0;   // the root viewport, in user units (100% of 100 when not said)
    std::optional<ViewBox> view_box;
    AspectRatio aspect_ratio;
    std::map<std::string, std::size_t, std::less<>> ids;
    std::vector<Style> styles;  // each element's computed style, by its index
    // Each element's cascaded values as written: per property, the declaration that won (from a
    // presentation attribute, a style sheet or the style attribute), before inheritance.
    std::vector<std::vector<std::pair<std::string, std::string>>> declarations;
    std::vector<Problem> problems;  // what was kept despite them

    // The element with that id, or `none`.
    [[nodiscard]] std::size_t find(std::string_view id) const;
    // Element `at`'s computed style.
    [[nodiscard]] const Style& style(std::size_t at) const;
    // Element `at`'s style where a <use> draws it: its own declarations, inheriting from `parent`
    // (the <use>'s style for the element it refers to, then each instance's parent's) instead of
    // from its parent in the document; style sheets still match it where it is written.
    [[nodiscard]] Style style_in(std::size_t at, const Style& parent) const;
    // A length of element `at` in user units: percentages of the nearest viewport's width,
    // height or their normalised diagonal (`axis` 'x', 'y' or 'd'), em and ex of its font size.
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
    // zero width, a circle with no radius, a path of moves alone).
    [[nodiscard]] std::optional<geom::PathData> outline(std::size_t at) const;
    // Element `at`'s dashes: its stroke-dasharray and stroke-dashoffset, scaled by its pathLength
    // (the outline's length over the author's; with a pathLength of 0 every length but 0 is
    // endless, and an endless first dash is a solid stroke).
    [[nodiscard]] Dashes dashes(std::size_t at) const;
    // The outline's bounding box, exact from the curves' extrema: in its own user space by default
    // (what objectBoundingBox units are fractions of), or mapped by `space` first (to_root(at)
    // for the root viewport's); nothing for an element with no outline.
    [[nodiscard]] std::optional<geom::Rect> bounding_box(std::size_t at,
                                                         const geom::AffineD& space = {}) const;
    // The paint servers, clip paths and masks by id; nothing for an id that is not one of them.
    [[nodiscard]] std::optional<Gradient> gradient(std::string_view id) const;
    [[nodiscard]] std::optional<Pattern> pattern(std::string_view id) const;
    [[nodiscard]] std::optional<Clip> clip(std::string_view id) const;
    [[nodiscard]] std::optional<Mask> mask(std::string_view id) const;
    // A <use>'s target and placement; nothing for one that refers to nothing it may draw (`read`
    // says why: no such id, or a reference back to itself or an ancestor).
    [[nodiscard]] std::optional<Use> use(std::size_t at) const;
    // An <image>'s source and box; a data URL decoded.
    [[nodiscard]] std::optional<Image> image(std::size_t at) const;
    // A <text> as data.
    [[nodiscard]] std::optional<Text> text(std::size_t at) const;
    // `paint` (with `opacity`, the fill's or stroke's) as drawn on element `at`, whose own bounding
    // box objectBoundingBox units are fractions of.
    [[nodiscard]] Painted painted(const Paint& paint, float opacity, std::size_t at) const;
    // The rendering tree.
    [[nodiscard]] std::vector<Drawn> drawn() const;
};

struct Limits {
    std::size_t elements = 1 << 20;  // more: refused; the instances <use> makes counted too
    std::size_t depth = 1024;        // nesting, through <use> too
};

// The document `text` (file `file`, for the problems' text); its problems as values, or why it is
// refused (not XML, its root is not <svg>, over the limits).
[[nodiscard]] std::expected<Document, std::vector<Problem>>
read(std::string_view text, std::string_view file = "image.svg", const Limits& limits = {});

}  // namespace mlibs::svg

namespace mlibs::svg {
// The implementation's, shared by its units: a name's kind, a number taken from the front of text,
// the cascade run over a document read.
Kind kind_of(std::string_view name) noexcept;
std::optional<double> take_number(std::string_view& text);
void cascade(Document& document);
void check_references(Document& document);
std::optional<AspectRatio> parse_aspect_ratio(std::string_view text);
}  // namespace mlibs::svg
