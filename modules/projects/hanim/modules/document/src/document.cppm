// hanim.document — an animation as a document an Agent (or a person) writes: its model, its reader and what it
// makes in an Engine (D-327: a package of its own, since its JSON and its drawing through mrender are not the core's).
//
// A document (`<name>.animation.xdef.json`) names its objects — shapes with a fill, a stroke, where they stand — and
// its program: steps (move, rotate, scale, fill, fade, morph, drop, pulse, shake, wobble, hanim's recipes) composed
// in sequences, parallels, staggers, waits and loops. `read` checks all of it and reports every problem where it is
// (a JSON pointer, or the line and column of a syntax error); `build` makes its objects in an Engine and the program
// hanim plays; `Cast` says which track draws each object and from when; `Recorder` records a moment of a playback
// into a display list, an object a node. Formulas, graphs and a 3D world are `Extensions` a host gives
// (hanim.studio gives all three); without them they are refused, each with its way out.
//
//     auto document = hanim::document::read(text, {});              // or every problem
//     auto built = hanim::document::build(engine, *document, {});   // its objects and program
//
// Every moment is a pure function of the document and the time: the same numbers, the same pixels, in any order.
export module hanim.document;

import std;
export import hanim;
export import hanim.render.vector;
export import mrender.vector;

export namespace hanim::document {

// What is wrong, and where: a JSON pointer into the document ("/program/items/2/ease"),
// or "line L, column C" for a syntax error.
struct Problem {
    std::string where, text;
};
using Problems = std::vector<Problem>;
[[nodiscard]] std::string to_text(const Problems& problems);

enum class ShapeKind : std::uint8_t { rect, circle, ellipse, polygon, star, path, formula, graph };
// A graph's numbers along an axis: from, to, a tick every step.
struct GraphRange {
    double from = -5, to = 5, step = 1;
};
// A function drawn on a graph: y of x (hanim.math's function_of reads it), and its colour.
struct GraphFunction {
    std::string y;
    Rgba color{0.98f, 0.82f, 0.25f, 1};
};
struct GraphSpec {
    GraphRange x{-5, 5, 1}, y{-3, 3, 1};
    Vec2 size{400, 240};                   // the plane's box, from the object's origin (its top left)
    std::vector<GraphFunction> functions;
    bool grid = false;                     // a number plane's grid under the axes
};
// A shape about its object's origin, in pixels: a rectangle (size, corner
// radius), a circle (radius), an ellipse (radii), a polygon (points), a star
// (points, outer and inner radius), a path (SVG path data, its own coordinates);
// a formula (LaTeX, set by mlibs.text's math in Latin Modern Math, its origin the
// start of its baseline: a part a term, `shape.<address>`); a graph (axes or a
// number plane and functions of x, hanim.math's: parts `shape.axes…`, `shape.function.<k>`).
struct ShapeSpec {
    ShapeKind kind = ShapeKind::rect;
    Vec2 size{};                // rect: width, height; ellipse: the two radii
    double radius = 0;          // rect: corner; circle and star: outer
    double inner = 0;           // star: inner radius
    int count = 5;              // star: its points
    std::vector<Vec2> points;   // polygon
    std::string data;           // path: SVG path data (one contour or several); formula: its LaTeX
    double font_size = 48;      // formula: pixels an em
    GraphSpec graph;            // graph
};
struct ObjectSpec {
    std::string id;
    ShapeSpec shape;
    std::optional<Rgba> fill;
    std::optional<PartStroke> stroke;
    Vec2 at{};                  // where its origin stands
    double rotation = 0;        // radians
    Vec2 scale{1, 1};
    bool hidden = false;        // drawn only while animated (a morph's target)
};

enum class StepKind : std::uint8_t {
    sequence, parallel, stagger, wait, loop, marker,
    move_to, move_by, rotate_to, rotate_by, scale_to, scale_by, fill_to, fade_to,
    morph, drop, pulse, shake, wobble,
    // hanim's recipe library (anim::): entrances, exits, cues, idle loops, moves
    fade_in, rise_in, sink_in, slide_in, settle_in, pop_in, zoom_in, spin_in, unfold_in, write_in, drop_in,
    fade_out, rise_out, sink_out, slide_out, settle_out, pop_out, zoom_out, spin_out, fold_out, unwrite,
    bounce, flash, heartbeat, rubber_band, swing, tada, nudge,
    bob, breathe, spin, sway, orbit, blink,
    arc_to, swap, reorder, turn,
    // the world's nodes (3D): placed, turned (to a rotation, or through keys by squad), scaled, coloured; the camera
    place_to, turn_to, turn_through, scale3_to, color3_to, camera_orbit, camera_dolly, camera_look
};
[[nodiscard]] std::string_view step_name(StepKind kind) noexcept;
struct StepSpec {
    StepKind kind = StepKind::sequence;
    std::string where;                 // its JSON pointer, for what is said about it
    std::string object, into, name;    // the object; morph's target; a marker's name
    Vec2 vector{};                     // to / by (a point, a scale, an amplitude)
    double number = 0;                 // radians, opacity, a pulse's factor
    std::optional<Rgba> color;
    std::optional<seconds> duration;   // its own, when it says
    std::optional<Ease> ease;
    std::optional<SpringParams> spring;
    std::vector<StepSpec> items;       // sequence, parallel, stagger; loop's one
    double count = std::numeric_limits<double>::infinity();  // loop
    bool alternate = false;            // loop
    seconds step{0.1};                 // stagger, reorder
    anim::DropOptions drop;
    seconds period{1};                 // an idle loop's course
    std::string with;                  // swap's other object
    std::vector<std::string> objects;  // reorder's
    std::vector<Vec2> offsets;         // reorder's, one an object
    // The world's steps: the node; a place, a factor or a subject; a rotation; turn_through's keys; the camera's
    // numbers (an orbit's radius, its start and turn in radians, its height; a dolly's distance).
    std::string node;
    Vec3 point{};
    Rotation turn{};
    std::vector<Rotation> turns;
    double radius = 3, from = 0, around = 6.283185307179586, height = 0, distance = 1;
    bool keep_framing = false;
};
// The world (a 3D stage behind the plane's objects): its nodes' meshes made by code or read from a glTF file beside
// the document, each placed (a rotation as a quaternion [x, y, z, w]), coloured and lit; a camera and a sun.
enum class MeshKind : std::uint8_t { box, sphere, cylinder, surface, axes, gltf };
struct MeshSpec {
    MeshKind kind = MeshKind::box;
    Vec3 size{1, 1, 1};           // box: its sides
    double radius = 0.5;          // sphere, cylinder
    double height = 1;            // cylinder
    double length = 1.5;          // axes: each rod from −length to +length
    std::string data;             // surface: y of x and z (`0.3*sin(2x)*cos(2y)`, y reads as z); gltf: the file, beside the document
    GraphRange x{-1, 1, 0}, z{-1, 1, 0};  // surface's ranges
    int cells = 32;               // surface's quads along each side
};
// What the character in a node's glTF file does (hanim.skeleton's `Performance`, by the file's names): its clips one
// after another, joints turned beyond them by keys, what it looks at and what its limbs reach for — other nodes, or
// places in the world. Times are the document's; the pose at one is a function of it, so a moment is sought as played.
struct CharacterSpec {
    struct Play {
        std::string clip;
        double start = 0, speed = 1, fade = 0.3;  // a clip's start, how fast, the seconds it is gone over to in
        bool loop = true;
    };
    struct Key {
        double time = 0;
        Rotation to{};
        std::string ease;  // to the next key (empty: linear)
    };
    struct Turn {
        std::string joint;
        std::vector<Key> keys;
    };
    // Where something is asked to be or to look: a node, or a place.
    struct Goal {
        std::string node;  // empty: `at`
        Vec3 at{};
    };
    struct Look {
        std::string name, joint;
        int joints = 2;                     // how many turn, the one that looks among them
        Goal at;
        double mix = 1, most = 1.2217304763960306;  // radians (the document says degrees: 70)
        Vec3 facing{0, 0, 1};               // which way it looks at rest, in the file's space
    };
    struct Reach {
        std::string name, joint;
        int joints = 2;                     // how many above it turn: 2, a limb
        Goal to;
        double mix = 1;
        Vec3 pole{0, 0, 1};                 // which way a straight limb bends, in the file's space
    };
    std::vector<Play> plays;
    std::vector<Turn> turns;
    std::vector<Look> looks;
    std::vector<Reach> reaches;
};
struct NodeSpec {
    std::string id;
    MeshSpec mesh;
    std::optional<CharacterSpec> character;  // of a glTF with a skeleton
    Rgba color{0.8f, 0.8f, 0.8f, 1};
    double roughness = 0.6, metallic = 0;
    Vec3 at{};
    Rotation rotation{};
    Vec3 scale{1, 1, 1};
};
struct WorldSpec {
    Vec3 camera{0, 1.6, 4}, look{0, 0, 0};
    double field_of_view = 0.7853981633974483;  // vertical, radians (the document says degrees)
    Vec3 light{-0.4, -1, -0.3};                 // the sun's direction
    std::vector<NodeSpec> nodes;
};
struct Document {
    int version = 1;
    double width = 480, height = 320;  // the stage, in pixels
    Rgba background{0.06f, 0.07f, 0.1f, 1};
    std::optional<WorldSpec> world;
    std::filesystem::path directory;   // where files it names are (a glTF), set by whoever read it from a file
    std::vector<ObjectSpec> objects;
    StepSpec program;
};

struct Extensions;
// The document in `text`, checked whole: every problem, each where it is. A formula, a graph's function and a
// surface are read by `extensions` (hanim.studio's); a reader without them refuses those, each with the way out.
[[nodiscard]] std::expected<Document, Problems> read(std::string_view text, const Extensions& extensions);

// A variant of a document (Part 2 H: alternatives a person picks from by
// looking): the document with one value changed, read again whole.
struct Variant {
    std::string value;  // the value set, as JSON (empty: the document as written)
    std::string text;   // the variant's document
    std::expected<Document, Problems> document;
};
// `text` as written, then once with each of `values` (JSON text) at `where` —
// a JSON pointer to a value, or to a key its object does not have yet. A
// variant the reader refuses carries its problems; a pointer to nowhere or a
// value that is not JSON refuses them all.
[[nodiscard]] std::expected<std::vector<Variant>, Problems> vary(std::string_view text, std::string_view where,
                                                                 std::span<const std::string> values, const Extensions& extensions);

// What a host adds to a document's reading and making: formulas (LaTeX set in a math font), graphs (functions of x
// on axes), and a 3D world behind the plane. Each one absent refuses what needs it, with its way out.
struct World {
    ObjectRef object;            // the object whose parts are the world's nodes (the steps of the world move them)
    std::vector<Program> start;  // played first, at once: each node at its rest
};
// A character as a host that shows one reads it: what it does, what is wrong with it, and where it names another node
// of its world and which (whether there is one is the document's to say).
struct CharacterReading {
    CharacterSpec character;
    Problems problems;
    std::vector<std::pair<std::string, std::string>> nodes;
};
[[nodiscard]] CharacterReading read_character(std::string_view json, const std::string& where);
struct Extensions {
    // Reading: the reason a formula's LaTeX, a graph's function of x or a surface's function of x and z does not
    // read (nothing: it reads).
    std::function<std::optional<std::string>(std::string_view latex)> formula_reads;
    std::function<std::optional<std::string>(std::string_view function)> function_reads;
    std::function<std::optional<std::string>(std::string_view function)> surface_reads;
    // … and what a character of the world does: `read_character`, of a host that has a 3D scene (a page's player has
    // none, and does not carry its reading).
    std::function<CharacterReading(std::string_view json, const std::string& where)> character;
    // Making: a formula's object and a graph's (many parts, the root `shape`); two formulas a morph pairs, made as
    // their match (the same parts at both ends) — a refusal's `where` is `from` or `into` (that object's shape) or
    // empty (the morph step).
    std::function<std::expected<ObjectDescription, std::string>(const ObjectSpec& spec)> formula;
    std::function<std::expected<ObjectDescription, std::string>(const ObjectSpec& spec)> graph;
    std::function<std::expected<std::pair<ObjectDescription, ObjectDescription>, Problem>(const ObjectSpec& from, const ObjectSpec& into)> formulas;
    // The world, made in the engine once the plane's objects are.
    std::function<std::expected<World, Problems>(Engine& engine, const Document& document)> world;
};

// A document made in an Engine: its objects (in the document's order), the world's object when it has one, and
// the program — what stands still held where it is, the steps under their JSON pointers (hanim::labelled) — with
// the limits it needs (a generated scene of hundreds of objects gets them in proportion).
struct Built {
    std::vector<ObjectRef> refs;
    std::optional<ObjectRef> world;
    Program program;
    ProgramLimits limits;
};
[[nodiscard]] std::expected<Built, Problems> build(Engine& engine, const Document& document, const Extensions& extensions);

// What a prepared document draws: each object's track (none: it stands still unanimated), and from when it is on
// the stage — an object whose first step is an entrance is not there before that entrance begins.
struct Cast {
    std::vector<std::optional<std::size_t>> track_of;
    std::vector<double> enters_at;
    [[nodiscard]] static Cast of(const Document& document, std::span<const ObjectRef> refs, const PreparedProgram& plan);
    [[nodiscard]] bool on_stage(std::size_t index, seconds time) const noexcept { return time.count() >= enters_at[index]; }
};

// A playback's moment recorded into a display list: the objects on the stage in the document's order (its z order),
// each a node (its index from 1, so the object-id buffer, and a pixel, says which object drew it); each segment
// bound once and kept.
class Recorder {
public:
    [[nodiscard]] std::expected<void, std::string> record(Engine& engine, PlaybackRef playback, const Cast& cast, seconds time, mrender::DisplayList& list);

private:
    std::map<std::size_t, vector_render::PreparedVector> bindings_;
    mrender::DisplayList recording_;
    std::vector<mlibs::geom::Affine> world_;
    std::vector<float> parameters_;
    std::vector<mlibs::geom::Rect> layers_;
};

// A document played: made in an Engine of its own and held paused, any moment of it recorded in any order, the same
// each time. What a page shows is one of these; the studio, whose every call is decided and kept, drives its own.
class Player {
public:
    [[nodiscard]] static std::expected<Player, Problems> open(Document document, const Extensions& extensions = {});

    [[nodiscard]] const Document& document() const noexcept { return document_; }
    [[nodiscard]] const PreparedProgram& plan() const noexcept { return plan_; }
    // How long it plays (infinite for a loop without a count).
    [[nodiscard]] seconds duration() const noexcept { return plan_.duration(); }
    // The stage at `time` (held at the program's ends) into `list`, in the document's own size.
    [[nodiscard]] std::expected<void, std::string> record(seconds time, mrender::DisplayList& list);

private:
    Player(Document document, Engine engine) : document_(std::move(document)), engine_(std::move(engine)) {}
    Document document_;
    Engine engine_;
    PreparedProgram plan_;
    PlaybackRef playback_;
    Cast cast_;
    Recorder recorder_;
};

}  // namespace hanim::document
