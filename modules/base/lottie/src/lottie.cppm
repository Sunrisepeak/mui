// mlibs.lottie: Lottie animations as data. The model follows the Lottie Animation Community's
// specification (1.0.1: the ratified subset, and its JSON Schema); the features players share
// beyond it are read into the same model and marked as such; members the model has no field for
// are kept as written and written back. Reading is mlibs.json's, so every problem has its JSON
// pointer, line and column. The format alone: hanim maps the model to its objects (D-359).
export module mlibs.lottie;

import std;
export import mlibs.json;
// `lottie_schema`: the specification's JSON Schema (1.0.1) as published, carried in the program.
export import :lottie_schema;

export namespace mlibs::lottie {

// The specification this model follows.
inline constexpr std::string_view specification = "1.0.1";

// Members of an object the model has no field for, in the order they were read: each key with its
// member's JSON text. Written back after the members the model writes.
struct Extra {
    std::vector<std::pair<std::string, std::string>> members;
    [[nodiscard]] bool empty() const noexcept {
        return members.empty();
    }
    [[nodiscard]] const std::string* find(std::string_view key) const noexcept;
    friend bool operator==(const Extra&, const Extra&);
};

// ---- Values (spec: values) ----------------------------------------------------------------------

using Vector = std::vector<double>;  // values/vector: an array of numbers
using Point = std::array<double, 2>;

// values/color: red, green, blue and, when written, alpha, each from 0 to 1.
struct Color {
    double red = 0, green = 0, blue = 0;
    std::optional<double> alpha;
    friend bool operator==(const Color&, const Color&);
};

// values/bezier: a path's vertices with their tangents, relative to each vertex.
struct Bezier {
    bool closed = false;              // c
    std::vector<Point> vertices;      // v
    std::vector<Point> in_tangents;   // i
    std::vector<Point> out_tangents;  // o
    std::string at;
    Extra extra;
    friend bool operator==(const Bezier&, const Bezier&);
};

// values/gradient: the colour stops (offset, red, green, blue) as one flat list, then, when the
// gradient has transparency, the alpha stops (offset, alpha); a gradient's property says how many
// colour stops there are.
using Gradient = std::vector<double>;

// ---- Constants (spec: constants) ----------------------------------------------------------------
// Each enumeration holds any value of its type, so a value the specification does not name reads,
// is kept and is written back; validation names it.

enum class FillRule : int { non_zero = 1, even_odd = 2 };
enum class LineCap : int { butt = 1, round = 2, square = 3 };
enum class LineJoin : int { miter = 1, round = 2, bevel = 3 };
enum class GradientType : int { linear = 1, radial = 2 };
enum class ShapeDirection : int { normal = 1, reversed = 3 };
enum class StarType : int { star = 1, polygon = 2 };
enum class TrimMultiple : int { simultaneously = 1, individually = 2 };
enum class MatteMode : int {
    normal = 0,
    alpha = 1,
    inverted_alpha = 2,
    luma = 3,
    inverted_luma = 4
};
// lighten, darken and difference are players' modes beyond the specification.
enum class MaskMode : char {
    none = 'n',
    add = 'a',
    subtract = 's',
    intersect = 'i',
    lighten = 'l',
    darken = 'd',
    difference = 'f'
};
enum class DashType : char { dash = 'd', gap = 'g', offset = 'o' };

// The layer types the specification names (`ty`); a layer holds any number.
enum class LayerType : int { precomposition = 0, solid = 1, image = 2, null = 3, shape = 4 };

// ---- Properties (spec: properties) --------------------------------------------------------------

// properties/easing-handle: one coordinate per dimension (a single number when written as one).
struct Easing {
    std::vector<double> x;
    std::vector<double> y;
    Extra extra;
    friend bool operator==(const Easing&, const Easing&);
};

// A keyframe of a property whose values are `T` (double, Vector, Color or Bezier).
template <class T>
struct Keyframe {
    double time = 0;                    // t
    std::optional<T> value;             // s (absent from an older file's last keyframe)
    bool hold = false;                  // h
    std::optional<Easing> in;           // i
    std::optional<Easing> out;          // o
    std::optional<Vector> tangent_in;   // ti: a position keyframe's spatial tangents
    std::optional<Vector> tangent_out;  // to
    std::string at;
    Extra extra;
    friend bool operator==(const Keyframe&, const Keyframe&) = default;
};

// A property: a value, keyframes, or the slot that gives it (spec: slottable-property).
template <class T>
struct Property {
    bool animated = false;               // a
    std::optional<T> value;              // k, not animated
    std::vector<Keyframe<T>> keyframes;  // k, animated
    std::optional<std::string> slot;     // sid
    std::optional<std::string>
        expression;  // x: players' expressions, beyond the specification (never evaluated)
    std::string at;
    Extra extra;
    friend bool operator==(const Property&, const Property&) = default;
};

using ScalarProperty = Property<double>;  // properties/scalar-property
using VectorProperty = Property<Vector>;  // properties/vector-property
using PositionProperty =
    Property<Vector>;                     // properties/position-property (keyframes with tangents)
using ColorProperty = Property<Color>;    // properties/color-property
using BezierProperty = Property<Bezier>;  // properties/bezier-property

// properties/gradient-property.
struct GradientProperty {
    int count = 0;             // p: how many colour stops
    Property<Gradient> stops;  // k
    std::string at;
    Extra extra;
    friend bool operator==(const GradientProperty&, const GradientProperty&);
};

// properties/split-position: x and y (and z) animated apart.
struct SplitPosition {
    ScalarProperty x;
    ScalarProperty y;
    std::optional<ScalarProperty> z;
    std::string at;
    Extra extra;
    friend bool operator==(const SplitPosition&, const SplitPosition&);
};

// ---- Helpers (spec: helpers) --------------------------------------------------------------------

// helpers/transform. Every part may be absent: its default is the identity's.
struct Transform {
    std::optional<PositionProperty> anchor;                                 // a
    std::optional<std::variant<PositionProperty, SplitPosition>> position;  // p
    std::optional<VectorProperty> scale;                                    // s, in percent
    std::optional<ScalarProperty> rotation;                                 // r, in degrees
    std::optional<ScalarProperty> opacity;                                  // o, 0 to 100
    std::optional<ScalarProperty> skew;                                     // sk
    std::optional<ScalarProperty> skew_axis;                                // sa
    std::string at;
    Extra extra;
    friend bool operator==(const Transform&, const Transform&);
};

// helpers/mask.
struct Mask {
    std::optional<MaskMode> mode;           // mode
    std::optional<ScalarProperty> opacity;  // o
    BezierProperty shape;                   // pt
    std::string name;                       // nm
    std::string at;
    Extra extra;
    friend bool operator==(const Mask&, const Mask&);
};

// helpers/marker.
struct Marker {
    std::string comment;  // cm
    double time = 0;      // tm
    double duration = 0;  // dr
    std::string at;
    Extra extra;
    friend bool operator==(const Marker&, const Marker&);
};

// helpers/slot: a property's value given by the animation's `slots`, kept as its JSON text (the
// property's type is that of the properties naming the slot).
struct Slot {
    std::string id;
    std::string property;  // p, as JSON
    std::string at;
    Extra extra;
    friend bool operator==(const Slot&, const Slot&);
};

// ---- Shapes (spec: shapes) ----------------------------------------------------------------------

struct Shape;

struct Group {                             // gr
    std::optional<double> property_count;  // np
    std::vector<Shape> items;              // it
    friend bool operator==(const Group&, const Group&);
};
struct Path {              // sh
    BezierProperty shape;  // ks
    friend bool operator==(const Path&, const Path&);
};
struct Rectangle {                            // rc
    PositionProperty position;                // p: the centre
    VectorProperty size;                      // s
    std::optional<ScalarProperty> roundness;  // r
    friend bool operator==(const Rectangle&, const Rectangle&);
};
struct Ellipse {                // el
    PositionProperty position;  // p
    VectorProperty size;        // s
    friend bool operator==(const Ellipse&, const Ellipse&);
};
struct PolyStar {                                   // sr
    PositionProperty position;                      // p
    ScalarProperty outer_radius;                    // or
    ScalarProperty outer_roundness;                 // os
    ScalarProperty rotation;                        // r
    ScalarProperty points;                          // pt
    std::optional<StarType> star_type;              // sy
    std::optional<ScalarProperty> inner_radius;     // ir (a star's)
    std::optional<ScalarProperty> inner_roundness;  // is
    friend bool operator==(const PolyStar&, const PolyStar&);
};
// shapes/stroke-dash.
struct Dash {
    std::optional<DashType> type;          // n
    std::optional<ScalarProperty> length;  // v
    std::string name;                      // nm
    std::string at;
    Extra extra;
    friend bool operator==(const Dash&, const Dash&);
};
// shapes/base-stroke.
struct StrokeStyle {
    ScalarProperty width;                                // w
    std::optional<LineCap> cap;                          // lc
    std::optional<LineJoin> join;                        // lj
    std::optional<double> miter_limit;                   // ml
    std::optional<ScalarProperty> animated_miter_limit;  // ml2
    std::vector<Dash> dashes;                            // d
    friend bool operator==(const StrokeStyle&, const StrokeStyle&);
};
// shapes/base-gradient.
struct GradientStyle {
    GradientProperty gradient;                       // g
    PositionProperty start;                          // s
    PositionProperty end;                            // e
    GradientType type = GradientType::linear;        // t
    std::optional<ScalarProperty> highlight_length;  // h
    std::optional<ScalarProperty> highlight_angle;   // a
    friend bool operator==(const GradientStyle&, const GradientStyle&);
};
struct Fill {                      // fl
    ScalarProperty opacity;        // o
    ColorProperty color;           // c
    std::optional<FillRule> rule;  // r
    friend bool operator==(const Fill&, const Fill&);
};
struct Stroke {              // st
    ScalarProperty opacity;  // o
    ColorProperty color;     // c
    StrokeStyle style;
    friend bool operator==(const Stroke&, const Stroke&);
};
struct GradientFill {        // gf
    ScalarProperty opacity;  // o
    GradientStyle gradient;
    std::optional<FillRule> rule;  // r
    friend bool operator==(const GradientFill&, const GradientFill&);
};
struct GradientStroke {      // gs
    ScalarProperty opacity;  // o
    GradientStyle gradient;
    StrokeStyle style;
    friend bool operator==(const GradientStroke&, const GradientStroke&);
};
struct ShapeTransform {  // tr: the transform's members on the shape itself
    Transform transform;
    friend bool operator==(const ShapeTransform&, const ShapeTransform&);
};
struct TrimPath {                          // tm
    ScalarProperty start;                  // s, 0 to 100
    ScalarProperty end;                    // e
    ScalarProperty offset;                 // o, in degrees
    std::optional<TrimMultiple> multiple;  // m
    friend bool operator==(const TrimPath&, const TrimPath&);
};
// Beyond the specification: the shapes players share (lottie-web, ThorVG) that 1.0.1 has not
// ratified. Each is read and written like the specification's, and `beyond_specification` names it.
struct Repeater {                                 // rp
    ScalarProperty copies;                        // c
    ScalarProperty offset;                        // o
    std::optional<int> composite;                 // m: 1 each copy under the one before, 2 over it
    Transform transform;                          // tr: each copy's transform
    std::optional<ScalarProperty> start_opacity;  // tr.so, 0 to 100
    std::optional<ScalarProperty> end_opacity;    // tr.eo
    friend bool operator==(const Repeater&, const Repeater&);
};
struct MergePaths {           // mm
    std::optional<int> mode;  // mm: 1 merge, 2 add, 3 subtract, 4 intersect, 5 exclude
    friend bool operator==(const MergePaths&, const MergePaths&);
};
struct OffsetPath {                             // op
    ScalarProperty amount;                      // a
    std::optional<LineJoin> join;               // lj
    std::optional<ScalarProperty> miter_limit;  // ml
    friend bool operator==(const OffsetPath&, const OffsetPath&);
};
struct PuckerBloat {        // pb
    ScalarProperty amount;  // a, in percent
    friend bool operator==(const PuckerBloat&, const PuckerBloat&);
};
struct RoundedCorners {     // rd
    ScalarProperty radius;  // r
    friend bool operator==(const RoundedCorners&, const RoundedCorners&);
};
struct ZigZag {                                // zz
    ScalarProperty frequency;                  // r: ridges a segment
    ScalarProperty amplitude;                  // s
    std::optional<ScalarProperty> point_type;  // pt: 1 corner, 2 smooth
    friend bool operator==(const ZigZag&, const ZigZag&);
};
struct Twist {                             // tw
    ScalarProperty angle;                  // a
    std::optional<VectorProperty> center;  // c
    friend bool operator==(const Twist&, const Twist&);
};

// A shape of a type the model does not know: all of it is in the shape's `extra`.
struct UnknownShape {
    friend bool operator==(const UnknownShape&, const UnknownShape&);
};

using ShapeKind =
    std::variant<Group, Path, Rectangle, Ellipse, PolyStar, Fill, Stroke, GradientFill,
                 GradientStroke, ShapeTransform, TrimPath, Repeater, MergePaths, OffsetPath,
                 PuckerBloat, RoundedCorners, ZigZag, Twist, UnknownShape>;

// shapes/graphic-element: a shape, a style, a group or a modifier.
struct Shape {
    std::string type;                         // ty, as written ("gr", "sh", …)
    std::string name;                         // nm
    bool hidden = false;                      // hd
    std::optional<ShapeDirection> direction;  // d (el, rc, sh, sr)
    ShapeKind kind;
    std::string at;
    Extra extra;
    friend bool operator==(const Shape&, const Shape&);
};

// ---- Layers (spec: layers) ----------------------------------------------------------------------

struct Layer;

struct PrecompositionLayer {                   // ty 0
    std::string reference;                     // refId: a precomposition's id
    std::optional<int> width;                  // w
    std::optional<int> height;                 // h
    std::optional<double> stretch;             // sr
    std::optional<double> start_time;          // st
    std::optional<ScalarProperty> time_remap;  // tm
    friend bool operator==(const PrecompositionLayer&, const PrecompositionLayer&);
};
struct SolidLayer {     // ty 1
    int width = 0;      // sw
    int height = 0;     // sh
    std::string color;  // sc: "#rrggbb"
    friend bool operator==(const SolidLayer&, const SolidLayer&);
};
struct ImageLayer {         // ty 2
    std::string reference;  // refId: an image's id
    friend bool operator==(const ImageLayer&, const ImageLayer&);
};
struct NullLayer {  // ty 3
    friend bool operator==(const NullLayer&, const NullLayer&);
};
struct ShapeLayer {             // ty 4
    std::vector<Shape> shapes;  // shapes
    friend bool operator==(const ShapeLayer&, const ShapeLayer&);
};
// Beyond the specification: a text layer (ty 5). Its documents are keyframed (t.d.k); the
// options, the path and the animators of its text (t.m, t.p, t.a) are kept in `extra`. Shaping
// the text is the caller's: the model holds what the file says.
struct TextDocument {                      // t.d.k[].s
    std::string text;                      // t ("\r" breaks a line)
    std::string font;                      // f: a font's name in the animation's `fonts`
    double size = 0;                       // s
    std::optional<Color> fill;             // fc
    std::optional<Color> stroke;           // sc
    std::optional<double> stroke_width;    // sw
    std::optional<bool> stroke_over_fill;  // of
    std::optional<int> justify;            // j: 0 left, 1 right, 2 centre, 3–6 the last line's
    std::optional<double> tracking;        // tr, in thousandths of an em
    std::optional<double> line_height;     // lh
    std::optional<double> baseline_shift;  // ls
    std::optional<Vector> box_size;        // sz: a paragraph's box
    std::optional<Vector> box_position;    // ps
    std::optional<int> caps;               // ca: 0 regular, 1 all caps, 2 small caps
    std::string at;
    Extra extra;
    friend bool operator==(const TextDocument&, const TextDocument&);
};
struct TextKeyframe {
    double time = 0;        // t
    TextDocument document;  // s
    std::string at;
    Extra extra;
    friend bool operator==(const TextKeyframe&, const TextKeyframe&);
};
struct TextLayer {                        // ty 5
    std::vector<TextKeyframe> documents;  // t.d.k
    Extra document_extra;                 // t.d's other members (a slot's sid among them)
    std::string at;                       // t
    Extra extra;                          // t's other members: m, p, a
    friend bool operator==(const TextLayer&, const TextLayer&);
};

// A layer of a type the model does not know: what is not common to layers is in its `extra`.
struct UnknownLayer {
    friend bool operator==(const UnknownLayer&, const UnknownLayer&);
};

// Beyond the specification: an effect on a layer (ef), as After Effects names them (`mn`), with
// its values; what a player draws for it is the player's.
struct EffectValue {
    int type = 0;  // ty: 0 slider, 1 angle, 2 colour, 3 point, 4 checkbox, 7 drop-down, 10 layer
    std::string name;                      // nm
    std::optional<ScalarProperty> scalar;  // v, of a slider, angle, checkbox, drop-down or layer
    std::optional<VectorProperty> point;   // v, of a point
    std::optional<ColorProperty> color;    // v, of a colour
    std::string at;
    Extra extra;
    friend bool operator==(const EffectValue&, const EffectValue&);
};
struct Effect {
    int type = 0;                     // ty
    std::string name;                 // nm
    std::optional<bool> enabled;      // en
    std::vector<EffectValue> values;  // ef
    std::string at;
    Extra extra;
    friend bool operator==(const Effect&, const Effect&);
};

using LayerKind = std::variant<PrecompositionLayer, SolidLayer, ImageLayer, NullLayer, ShapeLayer,
                               TextLayer, UnknownLayer>;

// layers/layer and layers/visual-layer.
struct Layer {
    int type = 0;                         // ty, as written (LayerType names the specification's)
    std::string name;                     // nm
    bool hidden = false;                  // hd
    std::optional<int> index;             // ind
    std::optional<int> parent;            // parent: another layer's index
    double in_point = 0;                  // ip
    double out_point = 0;                 // op
    std::optional<Transform> transform;   // ks (required of a visual layer)
    bool auto_orient = false;             // ao
    std::optional<MatteMode> matte_mode;  // tt
    std::optional<int> matte_parent;      // tp: the index of the matte's layer
    std::vector<Mask> masks;              // masksProperties
    // Beyond the specification:
    std::optional<int> blend_mode;     // bm: 0 normal, 1 multiply, 2 screen, 3 overlay, …
    std::optional<bool> three_d;       // ddd
    std::optional<bool> matte_target;  // td: this layer is a matte for the next
    std::vector<Effect> effects;       // ef
    LayerKind kind;
    std::string at;
    Extra extra;
    friend bool operator==(const Layer&, const Layer&);
};

// ---- Assets (spec: assets) ----------------------------------------------------------------------

struct Precomposition {
    std::vector<Layer> layers;  // layers
    friend bool operator==(const Precomposition&, const Precomposition&);
};
struct Image {
    std::optional<double> width;           // w
    std::optional<double> height;          // h
    std::string path;                      // p: a file name or a data URL
    std::optional<std::string> directory;  // u
    std::optional<bool> embedded;          // e
    friend bool operator==(const Image&, const Image&);
};
// An asset that is neither (a player's sound, a data source): all of it but its id is in `extra`.
struct UnknownAsset {
    friend bool operator==(const UnknownAsset&, const UnknownAsset&);
};

struct Asset {
    std::string id;    // id
    std::string name;  // nm
    std::variant<Precomposition, Image, UnknownAsset> kind;
    std::string at;
    Extra extra;
    friend bool operator==(const Asset&, const Asset&);
};

// Beyond the specification: a font a text layer names (fonts.list).
struct Font {
    std::string name;                 // fName
    std::string family;               // fFamily
    std::string style;                // fStyle
    std::optional<double> ascent;     // ascent
    std::optional<std::string> path;  // fPath
    std::optional<int> origin;        // origin: 0 local, 1 CSS URL, 2 script URL, 3 font URL
    std::string at;
    Extra extra;
    friend bool operator==(const Font&, const Font&);
};

// ---- The animation (spec: composition) ----------------------------------------------------------

struct Animation {
    std::optional<int> version;   // ver
    std::string name;             // nm
    double frame_rate = 60;       // fr
    double in_point = 0;          // ip
    double out_point = 60;        // op
    int width = 512;              // w
    int height = 512;             // h
    std::vector<Asset> assets;    // assets
    std::vector<Marker> markers;  // markers
    std::vector<Slot> slots;      // slots, in the order written
    std::vector<Layer> layers;    // layers: the first is drawn on top
    // Beyond the specification:
    std::optional<bool> three_d;  // ddd
    std::vector<Font> fonts;      // fonts.list (the glyphs, `chars`, stay in `extra`)
    Extra fonts_extra;            // fonts' other members
    Extra extra;
    friend bool operator==(const Animation&, const Animation&);

    // The precomposition an asset id names, or none.
    [[nodiscard]] const Precomposition* precomposition(std::string_view id) const noexcept;
};

// ---- Beyond the specification
// --------------------------------------------------------------------

// A use of a feature the specification does not ratify, where it is.
struct Beyond {
    std::string at;       // the JSON pointer of what uses it
    std::string feature;  // "text layer", "repeater", "expression", "a layer of type 13", …
    friend bool operator==(const Beyond&, const Beyond&);
};

// Every use in the animation of a feature beyond the specification, in document order: the typed
// ones above, an expression, a mask mode beyond the four, kept members that name one (`chars`), and
// layers and shapes of a type the model does not know.
[[nodiscard]] std::vector<Beyond> beyond_specification(const Animation& animation);

// ---- Validation -------------------------------------------------------------------------------

// The problems of a text against the specification's JSON Schema (`lottie_schema`), each at its
// pointer, line and column: what a player that keeps to the specification may refuse. A file that
// reads may still have them (reading is as lenient as players are); malformed JSON is one problem.
[[nodiscard]] std::vector<json::Problem> validate(std::string_view text, std::string file = "animation.json");

// ---- Reading and writing ------------------------------------------------------------------------

// Reads an animation. A member of the specification whose value has the wrong shape is a problem
// at its pointer (what was expected, and what to write); a member the model does not know is kept.
// Every object of the model holds the pointer it was read at (`at`).
[[nodiscard]] std::expected<Animation, std::vector<json::Problem>>
read(std::string_view text, std::string file = "animation.json");

// A slot's property (Slot::property) read as the type of the properties that name it (`sid`): double, Vector (a
// gradient's stops too), Color or Bezier. A player gives a property with a slot the slot's value this way.
template <class T>
[[nodiscard]] std::expected<Property<T>, std::vector<json::Problem>> read_slot(const Slot& slot);

struct WriteOptions {
    bool pretty = false;  // two spaces a level; compact otherwise
};

// Writes an animation: the model's members in the specification's order, then each object's kept
// members as they were read. read(write(a)) == a, but for the pointers of objects made in code.
[[nodiscard]] std::string write(const Animation& animation, const WriteOptions& options = {});

}  // namespace mlibs::lottie
