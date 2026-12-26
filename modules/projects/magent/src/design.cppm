// meng.agent:design — a designed subject's facets (meng.agent.design@1; D-338, D-343): what a generic editor, an
// agent or a test reads of any domain's design without knowing the domain — a tree of addressed nodes, each node's
// typed properties, its time, a picture of a moment, and what drew a pixel of it. The facets only read: every value
// that can be written names the request of the subject's own catalog that writes it, with `{"$value":{}}` where the
// value goes, so an edit made from an editor is the request an agent sends, decided, recorded and undone the same
// way (one write path). A session answers them as kernel requests beside `subjects`, `describe`, `find` and `log`,
// each decided as a reading:
//
//   → {"op":"tree","subject":"poster","depth":2,"limit":50}       nodes, depth first, and a cursor to go on from
//   → {"op":"props","subject":"poster","at":"shapes/sun"}          a node's typed properties and the requests that write them
//   → {"op":"time","subject":"poster"}                             its length, markers, and when each timed node runs
//   → {"op":"preview","subject":"poster","time":0.5}               a moment as a picture: a format and its bytes
//     ("sharp": true of a picture drawn while the design was being changed, without motion blur: ask again)
//   → {"op":"at","subject":"poster","x":120,"y":40,"time":0.5}     the node that drew a pixel, then those bearing on it
//   → {"op":"space","subject":"poster","time":0.5}                 where each node is drawn, and what moves and sizes it
//   → {"op":"diff","subject":"poster","from":{"poster.json":"…"}}   what differs from another state, by address
//   → {"op":"sources","subject":"poster"}                          its sources' texts; with "at": a node, where it is written
//   → {"op":"assets","subject":"poster"}                           the assets it holds or uses, and where each is used
// A subject of several documents draws and times one at a time: `at` names it for `time` and `preview`, `of` for `at`.
//
// A picture is a format and bytes, so the kernel knows no renderer (its closure stays the standard library's); what
// a pixel was drawn by, the domain answers.
export module meng.agent:design;

import std;
import :claims;
import :envelope;
import :history;

export namespace meng::agent {

// The protocol and its version (`describe` gives it with the facets).
inline constexpr std::string_view design_protocol = "meng.agent.design@1";

// The facets a designed subject answers. A client hides what a subject lacks, and a request of one is answered
// `unsupported` with the facets it has.
struct Facets {
    bool sources = false;     // its texts: the one truth, put in and taken back (Sources)
    bool operations = false;  // its catalog: every write is one of its operations
    bool structure = false;   // a tree of addressed nodes
    bool properties = false;  // each node's typed values, and the requests that write them
    bool preview = false;     // a moment as a picture, and what drew a pixel of it
    bool time = false;        // its length, markers, and when each timed node runs
    bool space = false;       // where each node is drawn at a moment, and the properties that place and size it
    bool diff = false;        // another state of its sources read as it is (`version`): what differs, by address
    bool reach = false;       // its writes' places name the stretch of time and the area they reach (claim units)
    bool assets = false;      // the assets it holds or uses, and the nodes that use each
    bool world = false;       // where each node of a world is in three dimensions, and the properties that place, turn and size it
};
// Its facets' names, in the order above ("sources", "operations", …).
[[nodiscard]] std::vector<std::string_view> facet_names(const Facets& facets);

// A node of the structure. Its address is unique in the subject, words with '/' between ("shapes/sun"); it is what
// claims, selections and a fact name the node by.
struct DesignNode {
    std::string address;
    std::string kind;          // its kind of node ("shape", "step")
    std::string label;         // a line a person reads
    std::size_t children = 0;  // how many nodes are directly inside it
};

// A kind of node, and the requests of the catalog that change the structure where one is: each a request with places to
// fill — `{"$parent":{}}`, `{"$address":{}}`, `{"$index":{}}`. Empty: not done so. The subject's own top is the kind ""
// (its address ""). An index is a place among the nodes inside the parent, as they are before the change: 0 before the
// first, their count after the last. What was done is told as the node it was done to (`Answer::changed`: "insert" with the
// address of the new one, "remove", "move" with where it is now). A copy is an insert: its name the subject makes unique,
// told as `insert` of the copy and taken back as one; of a document written in code it is the source of the item as it is
// written — its expressions stay —, not the data it gave.
struct NodeKind {
    std::string kind, summary;
    std::string insert;  // a new one put inside a node of this kind (`$parent`) at `$index`
    std::string remove;  // a node of this kind (`$address`) taken out
    std::string move;    // a node of this kind (`$address`) put into `$parent` at `$index`
    std::string duplicate;  // a copy of a node of this kind (`$address`) put into `$parent` at `$index`
};

// What a property's value is: how an editor shows it and what it accepts.
enum class ValueType : std::uint8_t {
    number,     // a JSON number
    integer,    // a whole JSON number
    boolean,
    text,       // a string
    vector,     // an array of numbers ([x, y] or [x, y, z])
    color,      // "#rrggbb" or "#rrggbbaa"
    duration,   // seconds, a number
    ease,       // a curve's name or its control points
    choice,     // one of `values`' words
    reference,  // another node's address, of the kind `values` names (empty: any)
    rotation,   // a quaternion [x, y, z, w]; an editor shows angles
    list,       // an array, its items of the type `values` names
    json,       // anything else: JSON as it is
    keys,       // a property's keys over time, in order: [[seconds, value], [seconds, value, ease], …] (the ease to the next)
    path,       // a shape's outline as SVG path data (a string: M, L, Q, C, A, Z …): what a vector editor edits (ED9)
};
[[nodiscard]] std::string_view value_type_name(ValueType type) noexcept;
[[nodiscard]] std::optional<ValueType> parse_value_type(std::string_view text) noexcept;

struct DesignProperty {
    std::string name;
    ValueType type = ValueType::json;
    std::string value;   // its value now, as JSON
    std::string values;  // a choice's words (a space between); a reference's kind; a list's item type
    std::string unit;    // "px", "s", "rad"; empty when it has none
    std::optional<double> minimum, maximum;
    bool animatable = false;  // a timeline can key it
    // It may be absent: its value is then null and its default applies, and writing null takes it out.
    bool optional = false;
    // The request of the subject's catalog that sets it, `{"$value":{}}` where the new value goes. Empty: it is read
    // only (derived, or set by another property).
    std::string write;
    // Where code makes it, when that is why no request writes it: `src/stage.ts:41` (empty: it is written, or read
    // only for another reason).
    std::string computed;
    // What applies while it is absent, as JSON, where the subject knows it (empty: not said).
    std::string fallback{};
};

// When a timed node runs, and the requests that change that by hand, `{"$value":{}}` where the seconds go (empty: not so):
// `write` sets its length, as its end is dragged; `starts` its start, the end staying where it is, as its beginning is;
// `moves` its start, the length staying, as the whole is — with `{"$row":{}}` in it, to the row at that address as well,
// one of the same kind; `stretches` its length with all it holds faster or slower; `splits` cuts it in two at a moment
// of the whole's time; `removes` takes it out, `closes` takes it out and moves what comes after on its row into the gap.
struct TimeSpan {
    std::string address, label;
    double start = 0, end = 0;  // seconds
    std::string write;
    std::string starts{}, moves{};
    std::string row{};  // the address of the row it is on ("": one of its own)
    std::string stretches{}, splits{}, removes{}, closes{};
};
// A moment with a name: of the whole, or of the node at `address`, on that row.
struct TimeMarker {
    std::string name;
    double time = 0;
    std::string address{}, row{};
};
// What a timeline draws in one line across: a track, a participant. In their order, with nothing on them too.
struct TimeRow {
    std::string address, label, kind;
};
struct DesignTime {
    double duration = 0;  // seconds; infinity: it does not end
    double rate = 60;     // frames a second, for a timeline's ticks
    std::vector<TimeMarker> markers;
    std::vector<TimeSpan> spans;
    std::vector<TimeRow> rows{};
};

// Raw pixels: 8 bits a channel, red green blue alpha, rows top to bottom, none between.
inline constexpr std::string_view rgba8 = "image/x-rgba8";

// A node where a document draws it at a moment (the `space` facet): its box in the picture's units at scale 1, and the
// properties a move and a resize write, each by the amount the box moves or grows — a number property (`x`) or a
// component of a vector one (`at/0`); empty: not moved (resized) by hand.
struct DesignBox {
    std::string address, label;
    double x = 0, y = 0, width = 0, height = 0;
    std::array<std::string, 2> moves;  // its x and its y
    std::array<std::string, 2> sizes;  // its width and its height
};

// A node where a world puts it at a moment (the `world` facet; `space` asked with `"dimensions":3`): its place, its
// turn (a quaternion x, y, z, w), the size of what it shows along its own axes, its colour (red, green, blue in 0…1;
// none: the editor's), and the shape an editor draws for it — `box`, `sphere`, `cylinder` or `plane`, each that size;
// `own`: the form the node has itself (asked as `form`), `size` times as large along each axis; empty: a box. `moves`, `turns` and `sizes` name the properties a move, a turn and a resize write: a vector of three
// (the new place), a rotation (the new turn), and a scale the size is the product of (a number: the same on every
// axis; the editor writes it times the size's change); empty: not by hand.
struct DesignPlacement {
    std::string address, label, shape;
    std::array<double, 3> position{0, 0, 0}, size{1, 1, 1};
    std::array<double, 4> rotation{0, 0, 0, 1};
    std::optional<std::array<double, 3>> colour;
    std::string moves, turns, sizes;
};

struct PreviewAsk {
    std::string at;      // the node drawn (a document of several); empty: the subject's own picture
    std::string asset;   // an asset's picture (a thumbnail; `assets`) in place of a node's
    double time = 0;     // seconds
    std::string format;  // one of `formats()`; empty: its first
    double scale = 1;    // pixels a unit of the subject's own
    // Its moment is on its way (played, scrubbed): what makes one picture cost many may be left out, and is told
    // (`Picture::sharp`); asked again once it stands.
    bool moving = false;
    // Asked to stop, it is no longer wanted: a picture that takes long is given up between two of its parts, an error.
    std::stop_token let_go;
};
// A moment as a picture: its format ("image/x-rgba8", "image/png", "image/svg+xml", a display list's), its size in
// pixels, and its bytes.
struct Picture {
    std::string format;
    std::uint32_t width = 0, height = 0;
    std::string bytes;
    // Drawn while the design was being changed, or its moment moved, without the motion blur: asked again once it has
    // stood a moment, the whole picture.
    bool sharp = false;
    // Not drawn yet: what is there is the last one drawn, or nothing; ask again.
    bool pending = false;
};

// The form of a node a world places, as it is at a moment, in the node's own axes and units: `omsh`, mlibs.geom's stored
// mesh (positions, normals and triangles in clusters).
struct DesignForm {
    std::string format = "omsh";
    std::string bytes;
};

// A state of a design as its structure and properties read it (the `diff` facet's two sides; D-349): every node by
// its address, with its kind, its parent and its place among its siblings, and its properties' values (JSON).
struct DesignState {
    struct Node {
        std::string kind, parent;
        std::size_t index = 0;
        std::map<std::string, std::string> values;
    };
    std::map<std::string, Node> nodes;
    bool whole = true;  // false: larger than was read
};

// What differs between two states at one address: a node added or removed (`before`, `after` its kind), its kind
// changed, moved (`before`, `after` where: {"parent":…,"index":…}) — into another parent, or out of the order of
// the siblings it kept (the fewest that account for the new order) —, or a property's value changed (`before`,
// `after` as JSON, "null" where it had none). In the order of the addresses, then of the properties.
struct DesignChange {
    enum class Kind : std::uint8_t { added, removed, retyped, moved, changed };
    std::string address;
    Kind kind = Kind::changed;
    std::string property, before, after;
};

// An asset a design holds or uses (the `assets` facet; the design 2026-12-20 §15): its stable id — what a reference
// names, so that a reference outlives a move of its file —, its kind, its content's hash, where it came from, its
// licence, the assets it is made from or refers to, and the nodes of this design that use it.
struct DesignAsset {
    std::string id, kind, label;
    std::string hash;     // "sha256:<hex>" of its content; empty: not known here
    std::string origin;   // where it came from, a line a person reads; empty: not known here
    std::string license;  // its licence (SPDX); empty: not known here
    std::vector<std::string> uses;     // the assets it is made from or refers to, by id
    std::vector<std::string> used_by;  // this design's nodes that use it, by address
};

// What a designed subject answers beside its catalog. Each facet's functions are asked only when `facets()` says it
// has the facet; the defaults say it has not. Asked at the owner's safe point, as operations are.
// Where a node is written in a design's sources (`sources` asked with `at`): the source's path, and the line and
// column its value begins at, from 1.
struct SourcePlace {
    std::string path;
    std::size_t line = 0, column = 0;
};

class Design {
public:
    virtual ~Design() = default;
    [[nodiscard]] virtual Facets facets() const noexcept = 0;
    // Its sources (`sources`), when it has them.
    [[nodiscard]] virtual Sources* sources() noexcept { return nullptr; }
    // `sources`: where the node at `address` is written in them. Error: they keep no places, or no node is there.
    [[nodiscard]] virtual std::expected<SourcePlace, std::string> source_of(std::string_view address);
    // The place a request of its catalog writes — a node's address and a property ("" the node whole) — or none
    // (not a write of one place): what the kernel holds claims against (the design 2026-12-20 §13.2). Only the
    // domain knows its requests' shape (`at`, `node`, …). With the `reach` facet, the stretch of time and the area of
    // the node it reaches (a key's moment, a clip's span before and after it moves; a box before and after): claims on
    // other stretches and areas of the node stand beside it.
    struct Place {
        std::string address, property;
        Reach reach;
    };
    [[nodiscard]] virtual std::optional<Place> place_of(const Request& request) const {
        (void)request;
        return std::nullopt;
    }
    // A place in a subject's design: "" the one asked.
    struct Reached {
        std::string subject;
        Place place;
    };
    // Every place an operation writes, for one its catalog says tells them (`places`): a request whose places only the
    // subject knows — a passage of code, whatever it changes. None: it cannot tell (it refuses the request itself).
    // Asked in place of `place_of`, never beside it.
    [[nodiscard]] virtual std::optional<std::vector<Reached>> places_of(const Request& request) {
        (void)request;
        return std::nullopt;
    }
    // The nodes directly inside `address` ("": those at the top), in order. Error: no node is there.
    [[nodiscard]] virtual std::expected<std::vector<DesignNode>, std::string> children(std::string_view address);
    // Its kinds of node and the requests that change the structure with them.
    [[nodiscard]] virtual std::vector<NodeKind> kinds() const { return {}; }
    // A node's properties. Error: no node is there.
    [[nodiscard]] virtual std::expected<std::vector<DesignProperty>, std::string> properties(std::string_view address);
    // The time of the node at `at` (a document of several); empty: the subject's own.
    [[nodiscard]] virtual std::expected<DesignTime, std::string> time(std::string_view at);
    // The formats it draws a picture in, the first its own.
    [[nodiscard]] virtual std::vector<std::string> formats() const { return {}; }
    [[nodiscard]] virtual std::expected<Picture, std::string> preview(const PreviewAsk& ask);
    // How large the picture of `of` is at scale 1, said without drawing it: a window lays it out before it is drawn. None:
    // it is known once it is drawn, or nothing is there.
    struct Extent {
        double width = 0, height = 0;
    };
    [[nodiscard]] virtual std::optional<Extent> extent(std::string_view of) {
        (void)of;
        return std::nullopt;
    }
    // What drew the pixel at (x, y) of the picture of `of` (as `preview` draws it; empty: the subject's own) at `time`,
    // in pixels at scale 1: the node's address, then the addresses of those bearing on it there (a step moving it);
    // empty when nothing did.
    [[nodiscard]] virtual std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time);
    // `space`: the nodes a document (`of`) draws at a moment, each with its box and how a move and a resize are written.
    [[nodiscard]] virtual std::expected<std::vector<DesignBox>, std::string> boxes(std::string_view of, double time);
    // `world`: the nodes a world (`of`) puts in three dimensions at a moment, each with its place, turn and size and how a
    // move, a turn and a resize are written.
    [[nodiscard]] virtual std::expected<std::vector<DesignPlacement>, std::string> placements(std::string_view of, double time);
    // … and of one whose shape is `own`, its form.
    [[nodiscard]] virtual std::expected<DesignForm, std::string> form(std::string_view at, double time);
    // `diff`: the design as other texts of its sources make it (each path its sources have; one not given as it is
    // now), read only — a state of its history, another branch, a proposal. Error: a text that does not read, and where.
    [[nodiscard]] virtual std::expected<std::unique_ptr<Design>, std::string> version(const std::map<std::string, std::string>& texts);
    // `assets`: those it holds or uses, in its own order.
    [[nodiscard]] virtual std::expected<std::vector<DesignAsset>, std::string> assets();
};

// A design's nodes under `at` ("" all of them), depth first, at most `most`. Error: it has no structure, or no node
// is at `at`.
[[nodiscard]] std::expected<DesignState, std::string> read_state(Design& design, std::string_view at = {}, std::size_t most = 100000);
// What differs from `before` to `after`, found from the two states alone: the same for every domain.
[[nodiscard]] std::vector<DesignChange> diff(const DesignState& before, const DesignState& after);
[[nodiscard]] std::string_view change_name(DesignChange::Kind kind) noexcept;

// A request with a value put in its place: each `{"$value":{}}` in `request` replaced by `value` (JSON text), each
// `{"$parent":{}}`, `{"$address":{}}`, `{"$index":{}}` and `{"$row":{}}` by those given. What an editor sends after an edit. Error:
// the request is not a JSON object.
struct Filled {
    std::string value, parent, address;
    std::optional<std::int64_t> index;
    std::string row{};  // the address of the row a `moves` goes to
};
[[nodiscard]] std::expected<std::string, std::string> fill(std::string_view request, const Filled& with);
// The operation a written request names (its "op"): what a client checks is in the subject's catalog.
[[nodiscard]] std::string operation_of(std::string_view request);

}  // namespace meng::agent

namespace meng::agent {

// The session's own (meng.agent:subject): whether a request is a facet's, and its answer — decided before, as a reading.
[[nodiscard]] bool design_request(std::string_view op) noexcept;
void answer_design(std::string_view subject, Design& design, const Request& request, Answer& answer);

}  // namespace meng::agent
