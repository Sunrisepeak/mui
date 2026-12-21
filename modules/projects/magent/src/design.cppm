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
//   → {"op":"at","subject":"poster","x":120,"y":40,"time":0.5}     the node that drew a pixel, then those bearing on it
// A subject of several documents draws and times one at a time: `at` names it for `time` and `preview`, `of` for `at`.
//
// A picture is a format and bytes, so the kernel knows no renderer (its closure stays the standard library's); what
// a pixel was drawn by, the domain answers.
export module meng.agent:design;

import std;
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

// A kind of node, and the requests of the catalog that change the structure with it: each a request with places to
// fill — `{"$parent":{}}`, `{"$address":{}}`, `{"$index":{}}`. Empty: not done so.
struct NodeKind {
    std::string kind, summary;
    std::string insert;  // a new one inside `$parent` at `$index`
    std::string remove;  // `$address` taken out
    std::string move;    // `$address` into `$parent` at `$index`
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
};

// When a timed node runs, and the request that sets its length (`{"$value":{}}` the seconds; empty: fixed).
struct TimeSpan {
    std::string address, label;
    double start = 0, end = 0;  // seconds
    std::string write;
};
struct TimeMarker {
    std::string name;
    double time = 0;
};
struct DesignTime {
    double duration = 0;  // seconds; infinity: it does not end
    double rate = 60;     // frames a second, for a timeline's ticks
    std::vector<TimeMarker> markers;
    std::vector<TimeSpan> spans;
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

struct PreviewAsk {
    std::string at;      // the node drawn (a document of several); empty: the subject's own picture
    double time = 0;     // seconds
    std::string format;  // one of `formats()`; empty: its first
    double scale = 1;    // pixels a unit of the subject's own
};
// A moment as a picture: its format ("image/x-rgba8", "image/png", "image/svg+xml", a display list's), its size in
// pixels, and its bytes.
struct Picture {
    std::string format;
    std::uint32_t width = 0, height = 0;
    std::string bytes;
};

// What a designed subject answers beside its catalog. Each facet's functions are asked only when `facets()` says it
// has the facet; the defaults say it has not. Asked at the owner's safe point, as operations are.
class Design {
public:
    virtual ~Design() = default;
    [[nodiscard]] virtual Facets facets() const noexcept = 0;
    // Its sources (`sources`), when it has them.
    [[nodiscard]] virtual Sources* sources() noexcept { return nullptr; }
    // The place a request of its catalog writes — a node's address and a property ("" the node whole) — or none
    // (not a write of one place): what the kernel holds claims against (the design 2026-12-20 §13.2). Only the
    // domain knows its requests' shape (`at`, `node`, …).
    struct Place {
        std::string address, property;
    };
    [[nodiscard]] virtual std::optional<Place> place_of(const Request& request) const {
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
    // What drew the pixel at (x, y) of the picture of `of` (as `preview` draws it; empty: the subject's own) at `time`,
    // in pixels at scale 1: the node's address, then the addresses of those bearing on it there (a step moving it);
    // empty when nothing did.
    [[nodiscard]] virtual std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time);
    // `space`: the nodes a document (`of`) draws at a moment, each with its box and how a move and a resize are written.
    [[nodiscard]] virtual std::expected<std::vector<DesignBox>, std::string> boxes(std::string_view of, double time);
};

// A request with a value put in its place: each `{"$value":{}}` in `request` replaced by `value` (JSON text), each
// `{"$parent":{}}`, `{"$address":{}}` and `{"$index":{}}` by those given. What an editor sends after an edit. Error:
// the request is not a JSON object.
struct Filled {
    std::string value, parent, address;
    std::optional<std::int64_t> index;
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
