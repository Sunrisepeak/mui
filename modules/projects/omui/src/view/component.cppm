// omui.view:component — what a component is to the runtime.
//
// A component is a C++ class; `component_type<C>()` derives its function
// table at compile time from what the class defines (paint, measure,
// on_event, act, semantics, set_prop …), so a component writes only what it
// needs and pays no virtual call for what it lacks. The table is the one
// coarse boundary (one indirect call per node per phase, never per pixel or
// glyph); contract-generated bases (omui-gen) produce the same tables, which
// is why official and third-party components are alike.
export module omui.view:component;

import std;
import omui.core;
import meng.agent;
import hanim.engine;
import mlibs.layout;
import mrender.vector;
import mrender.raster;
import mlibs.rhi;
import mlibs.text;
import :element;
import :theme;
import :model;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::memory::Handle;
}

export namespace omui {

struct NodeTag;
using NodeId = Handle<NodeTag>;

// What the runtime knows about a node's interaction state.
struct NodeState {
    bool hovered = false;
    bool pressed = false;
    bool focused = false;
    bool focus_visible = false;  // focused by keyboard: draw the ring
    bool disabled = false;
    bool removing = false;
    bool animating = false;
};

// Where an overlay goes: against its parent (a menu below its button), or
// centred in the window (a dialog). It flips to stay inside the window.
struct Placement {
    // Beside its anchor (below … end), over the window's middle (center), or at an edge or a corner of the window
    // (top … bottom_end: a toast's), `offset` in from it; overlays at the same edge or corner stack, the first
    // nearest it. Or along the window's whole left or right edge, as tall as the window (a drawer's).
    enum class Side : std::uint8_t { below, above, start, end, center, top, bottom, top_start, top_end, bottom_start, bottom_end, left, right };
    enum class Anchor : std::uint8_t { parent, previous };  // previous: the sibling before it (a tooltip's target)
    Side   side = Side::below;
    Anchor anchor = Anchor::parent;
    float offset = 4;           // the gap to the anchor
    bool  modal = false;        // blocks the interface below; Tab stays inside
    bool  scrim = false;        // darkens what is below (theme `scrim`)
    bool  light_dismiss = true; // a press outside performs its `dismiss` action
    bool  match_width = false;  // at least as wide as the anchor (a select's popup)
    // At a point of the window instead (a context menu at the pointer): its corner there, flipped to the
    // point's other side where it would not fit, then kept inside as every overlay is.
    std::optional<Point> point;
    // The window's own, not its content's (who else is at work here): above every overlay whenever either opened; it
    // takes no pointer and no focus, and nothing dismisses it. Fixed for a component.
    bool window = false;
};

// The runtime's services, as components see them.
// How often frames are wanted (D-70): the runtime merges every source's —
// animations, input, timers, and the leases components take — and the host
// paces frames and asks the display (ProMotion, VRR) for a rate within it.
struct FrameDemand {
    double      min_hz = 0;        // slower than this shows (0: any)
    double      max_hz = 0;        // 0: no frame is needed; infinity: as fast as the display goes
    double      preferred_hz = 0;  // 0: as max_hz
    std::string reason;            // what asks: "camera", "animation", "streaming" (trace, HUD)

    [[nodiscard]] static FrameDemand fastest(std::string why) {
        return {0, std::numeric_limits<double>::infinity(), 0, std::move(why)};
    }
    [[nodiscard]] bool idle() const noexcept { return !(max_hz > 0); }
    // The rate it asks for: the preferred one, else the most it takes.
    [[nodiscard]] double wanted() const noexcept { return preferred_hz > 0 ? std::min(preferred_hz, max_hz) : max_hz; }
};

// Both ask, together: the most each wants, the reason of the one that wants most.
[[nodiscard]] FrameDemand merge(const FrameDemand& a, const FrameDemand& b);

// The time between frames for a demand on a display of `display_hz`: its
// wanted rate, at least its minimum, at most the display's (0: no frame).
[[nodiscard]] double frame_interval(const FrameDemand& d, double display_hz) noexcept;

// A frame a host showed (D-59): when, on the runtime's clock (the host's
// time; the headless host's virtual one), and what it cost the host — the
// frame's stages, drawing it (the CPU's raster or recording the GPU's
// commands) and presenting it — in milliseconds; negative where it is not
// measured (the headless host: its times are virtual, and a measured cost
// would make its pixels differ from run to run).
struct ShownFrame {
    hanim::seconds at{0};
    double         cost_ms = -1;
    double         device_ms = -1;  // of it, waiting for the device to draw (a host that measures it: DesktopOptions::time_device)
};

// The last frames shown, oldest first: a ring that never allocates — what a
// frame meter reads as it paints.
struct ShownFrames {
    static constexpr std::size_t capacity = 120;
    std::array<ShownFrame, capacity> items{};
    std::size_t                      head = 0;  // the oldest
    std::size_t                      count = 0;
    std::uint64_t                    total = 0;  // every frame shown since the runtime began
    hanim::seconds                   now{0};     // the clock as the frame being made began (frames' `at` are on it)

    void push(const ShownFrame& f) noexcept {
        items[(head + count) % capacity] = f;
        if (count < capacity) ++count;
        else head = (head + 1) % capacity;
        ++total;
    }
    [[nodiscard]] bool empty() const noexcept { return count == 0; }
    [[nodiscard]] std::size_t size() const noexcept { return count; }
    [[nodiscard]] const ShownFrame& operator[](std::size_t i) const noexcept { return items[(head + i) % capacity]; }
    [[nodiscard]] const ShownFrame& back() const noexcept { return (*this)[count - 1]; }
};

// How to take an action back (spec S-12): an action of the same node — or,
// for an item a node holds, of the same item — with its arguments.
struct Inverse {
    std::string action;
    Value       args;
    // Or the program's own (Runtime::taken_back_by): `run` takes the step
    // back, `again` puts it forward; no action is performed.
    std::function<void()> run, again;
};

// A picture as a host hands it over: 8-bit RGBA, rows top to bottom.
struct Picture {
    int                       width = 0, height = 0;
    std::vector<std::uint8_t> rgba;                  // width × height × 4
    bool                      premultiplied = false;  // by its alpha already
};
// How a picture's source becomes pixels where a host has them and no file does: a page's own pictures, which its
// browser decoded; a site's, found from the page being written. Nothing: not this reader's — a file's decoder reads it.
using PictureReader = std::function<std::optional<std::expected<Picture, std::string>>(std::string_view source)>;

class Services;

// What of a domain's a node shows and where (Element::places): the subject, its address there, its box in the window.
struct DomainPlace {
    std::string subject, address;
    Rect        box;
};

// A node as it stood in a picture held still (Services::still), in window coordinates: its box as it was drawn, and what of
// it is not clipped away.
struct StillPlace {
    NodeId                   node, parent;
    std::string              path;
    Rect                     box, seen;
    std::vector<DomainPlace> places;  // what of a domain's it showed (Element::places)
};

// One performed action, for audit (openas: who did what, with what result):
// the journal's (Runtime::action_journal), oldest first.
struct ActionEntry {
    std::string   path;
    std::string   action;
    std::string   actor;
    int           exit_code = 0;
    Value         args;        // what it was given
    std::uint64_t id = 0;      // the journal's own count, from 1 (Services::undoes)
    double        at = 0;      // when, in seconds of the runtime's clock
    std::uint64_t cause = 0;   // the input event it came of (InteractionRecord::cause); 0: none
};

// The interaction recorder (D-148): what each input event did — what it hit,
// why a press did nothing, what it activated — each record with its event's
// number, its cause, which the actions it led to carry too
// (ActionEntry::cause): a person's "I clicked and nothing happened" answered
// with what happened. How much is kept is the level's.
enum class RecordLevel : std::uint8_t {
    off,
    errors,        // what an input did not do: refused, missed, swallowed
    actions,       // and what it activated
    interactions,  // and every press, release, key and text, and what each hit
    full,          // and pointer moves
};

struct InteractionRecord {
    std::uint64_t        cause = 0;  // the input event's number, from 1: its chain
    double               at = 0;     // when, in seconds of the runtime's clock
    std::string          kind;       // input, hit, missed, refused, activated, handled
    std::string          node;       // the node concerned (its path), if one
    std::string          text;       // what: the event, why nothing came of it, what ran
    std::string          actor;      // whose input ("person:user", "agent:guide")
    std::optional<Point> position;   // where a pointer event was, in logical pixels
};

// What an agent says it is about to do, or hands back with (openas §4.4,
// §5.3): its intent before it acts — the steps, or a note — or, handing a
// task back to the person, what it did, what is left, what it was unsure of.
// Shown by its presence; kept until it says another; no action, no history.
// An intent is a piece of work from then on (`under_way`, D-470): over with
// the next thing they do, or say.
struct AgentNote {
    std::string actor;               // who says it ("agent:guide"), whatever they came through
    std::string text;                // empty: it withdraws what it said
    std::string node;                // the node it means, if one
    bool        hands_back = false;  // a handoff's summary, not an intent
    bool        under_way = false;   // what they are about to do, not done yet; else what they did
    double      at = 0;              // when, in seconds of the runtime's clock
};

// A web page in a view the system draws (D-141: an external surface), placed
// by the host over a node: what the framework knows of it — where it is, its
// title, whether it is loading, whether it can go back or forward.
struct WebPage {
    std::string url, title;
    bool        loading = false;
    bool        can_go_back = false, can_go_forward = false;
};

// The person's own agent, linked through a bridge on their machine (agent
// connect, D-95): unavailable (the host cannot: off the Web, or turned off),
// idle, waiting (for a bridge with `code`), paired (with `agent`), lost (the
// bridge went: looked for again), expired (ten minutes without one), stopped.
struct AgentLink {
    std::string state = "unavailable";
    std::string code;   // what the person gives their agent (XXXX-XXXX)
    std::string agent;  // who paired, as the bridge says (its --name)
    std::string error;  // the last thing the bridge refused, said plainly
    int         port = 0;
    std::string guide;  // where the application's agent.md is (the Web: beside the page), for the prompt
    std::string version, platform;  // the omui it paired through, as its bridge says (spec §6)
};

// A demand while it lasts (RAII): released when it goes — or when the
// runtime that granted it goes first (a program's model may outlive it).
class FrameDemandLease {
public:
    FrameDemandLease() = default;
    FrameDemandLease(Services* s, std::uint64_t token, std::weak_ptr<const void> life) noexcept
        : services_(s), token_(token), life_(std::move(life)) {}
    FrameDemandLease(FrameDemandLease&& o) noexcept
        : services_(std::exchange(o.services_, nullptr)), token_(std::exchange(o.token_, 0)), life_(std::move(o.life_)) {}
    FrameDemandLease& operator=(FrameDemandLease&& o) noexcept;
    FrameDemandLease(const FrameDemandLease&) = delete;
    FrameDemandLease& operator=(const FrameDemandLease&) = delete;
    ~FrameDemandLease() { release(); }
    void release() noexcept;
    [[nodiscard]] explicit operator bool() const noexcept { return token_ != 0; }

private:
    Services*                 services_ = nullptr;
    std::uint64_t             token_ = 0;
    std::weak_ptr<const void> life_;  // the granting runtime's
};

// A place of a domain's, asked of a node that may show it (Element::shows).
struct Showing {
    const meng::agent::Target& target;
    const meng::agent::Place*  place;  // within the target, in its own space; none: the whole of it
    const Services&            services;
    NodeId                     node;  // the node asked
};

// A node, and the services of the window it is in: what a node's own function is called with (Element::places).
struct NodeIn {
    const Services& services;
    NodeId          node;
};

class Services {
public:
    virtual ~Services() = default;
    // The tree around a node (components that coordinate: tabs and their tabs).
    [[nodiscard]] virtual NodeId parent(NodeId node) const = 0;
    [[nodiscard]] virtual std::vector<NodeId> children(NodeId node) const = 0;
    [[nodiscard]] virtual Value get(NodeId node, std::string_view property) const = 0;
    // As a script sets it: a two-way binding learns it, a plain property takes it.
    virtual void set(NodeId node, std::string_view property, const Value& value) = 0;
    // Handlers on another node (a tooltip on its target's hover); `off` takes the token.
    virtual std::uint64_t on(NodeId node, std::string event, Handler handler) = 0;
    virtual void off(std::uint64_t token) = 0;
    [[nodiscard]] virtual std::string path(NodeId node) const = 0;
    // What is under a point of the window, as a pointer finds it: the topmost node there that takes hits, the root
    // where none does. What is covered is not found.
    [[nodiscard]] virtual NodeId hit_test(Point window) const = 0;
    // A component's items: what it holds that is no node of its own, each with where it is (window coordinates).
    [[nodiscard]] virtual std::vector<spec::SemanticNode> virtual_items(NodeId node) const = 0;
    // One of them by its key, whatever else there is; none: it has none of that key.
    [[nodiscard]] virtual std::optional<spec::SemanticNode> virtual_item(NodeId node, std::string_view key) const = 0;
    // The nodes that show a place of a domain's (Element::shows), each with where, in window coordinates.
    [[nodiscard]] virtual std::vector<std::pair<NodeId, Rect>> shown(const meng::agent::Target& target, const meng::agent::Place* place) const = 0;
    // The node at a path, if it is there (nothing is materialised: see reveal).
    [[nodiscard]] virtual NodeId find(std::string_view path) const { (void)path; return {}; }
    // The node's default style depends on what changed (a menu that closed).
    virtual void restyle(NodeId node) = 0;
    // A composite component's own children are built again (compose()).
    virtual void recompose(NodeId node) = 0;
    // A model by name, made empty on first use.
    virtual Model& model(std::string_view name) = 0;
    // An outlet: what is mounted under a name while a mounted view shows a
    // slot of that name (a view document's `slot`, a script's slot()). A
    // region that reads it claims the name: Runtime::mount(name, …) then
    // shows there instead of at the top level, before or after.
    [[nodiscard]] virtual Signal<std::optional<Element>> outlet(std::string_view name) = 0;
    // The application's verbs (a view document's `verb` operation).
    [[nodiscard]] virtual Verbs& verbs() noexcept = 0;
    // The node at a path, materialised first if a virtualising ancestor (a
    // list) holds it unmaterialised (spec S-7); none when nothing is there.
    virtual NodeId reveal(std::string_view path) = 0;
    [[nodiscard]] virtual const Theme& theme() const = 0;
    // The person asked for less transparency (a system setting): glass and
    // other see-through materials draw as opaque panels.
    [[nodiscard]] virtual bool reduce_transparency() const { return false; }
    // Less motion (the person's setting, or a motion level below full): a
    // drawing that moves by itself (an indeterminate bar) holds still.
    [[nodiscard]] virtual bool motion_reduced() const { return false; }
    // Whether agents may join as players (plan §8.4): the application allows
    // them and the person did not turn them off (--no-agent-player). A game
    // offers its agent player tiers only then.
    [[nodiscard]] virtual bool agent_players() const { return false; }
    // What else this process holds for agents, shown here (D-162): a game in a viewport, a field. Found beside
    // the interface at the application's endpoint — `subjects`, then its own operations — for as long as it
    // is added; whoever adds it removes it before it goes.
    virtual void add_subject(meng::agent::Subject&) {}
    virtual void remove_subject(meng::agent::Subject&) {}
    // A picture drawn elsewhere and shown in the interface (D-162: a world in a viewport): whoever draws it gives
    // its pixels (premultiplied; none while it has nothing), and is given the number a node's display list
    // names it by — `external_texture(number, where)`. The number says what is shown: when the picture's
    // content changes, draw it by `picture_changed(number)` from then on, so whoever keeps a frame by its list
    // sees that it changed. 0: this host shows no such pictures. Whoever adds it removes it before it goes.
    virtual std::uint64_t add_picture(std::function<std::optional<mrender::raster::ImageView>()>) { return 0; }
    // The same, drawn on the host's own device (`device()`): its texture (rgba8, sampled; none while it has
    // nothing), shown as it is — nothing copied, nothing read back. 0: this host draws on no device. Removed as a
    // picture of pixels is.
    virtual std::uint64_t add_device_picture(std::function<std::optional<mlibs::rhi::Texture>()>) { return 0; }
    virtual void remove_picture(std::uint64_t) {}
    // The device the host draws its frames on, where it draws them on one (none: on the CPU): what a component draws
    // a world on to show it by `add_device_picture`. It outlives every component.
    [[nodiscard]] virtual mlibs::rhi::Device* device() const { return nullptr; }
    [[nodiscard]] static constexpr std::uint64_t picture_changed(std::uint64_t number) noexcept {
        return number == 0 ? 0 : (number & ~std::uint64_t{0xffffffffu}) | ((number + 1) & 0xffffffffu);
    }
    // Physical pixels per logical pixel: what a component rasterising its own
    // textures (a canvas's thumbnails) sizes them by.
    [[nodiscard]] virtual float pixel_scale() const { return 1; }
    // The clock is virtual or a render clock (headless runs, video export):
    // what a component hands to the task pool is waited for at the next
    // frame, so a frame shows what the frames before asked for, never what
    // the threads happened to finish (a canvas's textures).
    [[nodiscard]] virtual bool deterministic() const { return false; }
    // Every frame is drawn as it would be at rest: what would stream in over
    // the frames after (a canvas's textures at the screen's resolution, its
    // nodes that go live once the camera stops) is made before the frame is
    // drawn. So any frame rendered directly is the frame the ones before it
    // would have led to — what an offline render needs (a video rendered out
    // of order, in parallel or seeking back; a still).
    [[nodiscard]] virtual bool complete_frames() const { return false; }
    // The frames are drawn by a device (a GPU renderer): what it draws from a
    // display list costs it the same at any scale, so content that would be
    // rasterised a level of zoom for a CPU renderer is better given as its
    // list (a canvas's `content: auto`). A host says so (Runtime::set_on_device).
    [[nodiscard]] virtual bool on_device() const { return false; }
    // Frames at this rate while the lease lives (D-70, L2): a camera on a
    // spring asks for the display's fastest, a stream for 60.
    [[nodiscard]] virtual FrameDemandLease demand_frames(FrameDemand d) { (void)d; return {}; }
    virtual void release_frames(std::uint64_t token) noexcept { (void)token; }
    [[nodiscard]] virtual mlibs::text::FontCollection& fonts() = 0;
    [[nodiscard]] virtual mrender::ImageStore& images() = 0;
    // A picture's source as pixels where the host answers for it (Runtime::set_picture_reader): nothing where it
    // does not — the source is a file then, read by the decoder installed (mlibs.image's slot).
    [[nodiscard]] virtual std::optional<std::expected<Picture, std::string>> read_picture(std::string_view source) {
        (void)source;
        return std::nullopt;
    }
    [[nodiscard]] virtual hanim::seconds now() const = 0;
    // The frames the host showed, and who draws them ("cpu", "webgpu",
    // "webgl", "vulkan"…; empty: not said): what a frame meter shows.
    [[nodiscard]] virtual const ShownFrames& shown_frames() const = 0;
    [[nodiscard]] virtual std::string_view renderer() const { return {}; }
    // The page's time stands still (a time tool paused it): what animates on
    // its own waits for retimed() rather than asking for frames.
    [[nodiscard]] virtual bool time_paused() const { return false; }
    // The person here, or the host, wants less motion: what a component draws over time by itself stands still.
    [[nodiscard]] virtual bool less_motion() const { return false; }
    [[nodiscard]] virtual Rect bounds(NodeId node) const = 0;        // window coordinates
    // Where it is drawn now (window coordinates): its box under its own
    // transform — a translate, a scale, a spring moving it — this frame.
    [[nodiscard]] virtual Rect drawn_bounds(NodeId node) const = 0;
    // The picture held still (Runtime::hold_still): the window's nodes as they stood in it, in the order drawn, those of an
    // overlay last. Empty: none is.
    [[nodiscard]] virtual std::span<const StillPlace> still() const noexcept { return {}; }
    // What of a domain's a node shows now (Element::places); nothing where it shows none.
    [[nodiscard]] virtual std::vector<DomainPlace> places(NodeId node) const { return (void)node, std::vector<DomainPlace>{}; }
    // Where a node draws words of its own (Element::written).
    [[nodiscard]] virtual std::vector<Rect> written(NodeId node) const { return (void)node, std::vector<Rect>{}; }
    virtual void hold_still(NodeId owner, std::vector<std::string> live, std::vector<std::string> hidden = {}) { (void)owner, (void)live, (void)hidden; }
    virtual void let_go() {}
    // The picture held still looked at nearer: where a point of it is in the window. What is live over it stays as it is.
    virtual void view_still(const Affine& view) { (void)view; }
    // Where the pointer is (window coordinates): none while it is outside
    // the window or has not come in. A node that follows it (a figure
    // watching the pointer) asks `watch_pointer` to be drawn again as it moves — or told
    // (`pointer_moved`), where its type decides itself whether that changes what it shows.
    [[nodiscard]] virtual std::optional<Point> pointer() const { return std::nullopt; }
    virtual void watch_pointer(NodeId) {}
    // The text a person selected (one selection a window, over text nodes in
    // document order): this node's part of it, bytes [begin, end); none when
    // none of it is. Selecting from a node (an agent's set_selection, a test).
    [[nodiscard]] virtual std::optional<std::pair<std::size_t, std::size_t>> text_selection(NodeId) const { return std::nullopt; }
    virtual void select_text(NodeId, std::size_t /*anchor*/, std::size_t /*focus*/) {}
    // The control at a window point: the nearest node that takes focus (a
    // button, a field, a slider) — the one the pointer hits or an ancestor of
    // it; none over plain content. A figure over a page asks what is beneath
    // it (its own hits() saying false while it asks).
    [[nodiscard]] virtual NodeId control_at(Point window) const = 0;
    // The extent of the node's children (a scroll view's scroll range).
    [[nodiscard]] virtual Size content_size(NodeId node) const = 0;
    // Whether a row that folds (`overflow: fold`, openmui V-8) left the node out, there not being the room.
    [[nodiscard]] virtual bool folded(NodeId node) const = 0;
    // Whether a press is something to the node itself (it may be activated) — seen or not, disabled or not.
    [[nodiscard]] virtual bool pressable(NodeId node) const = 0;
    // The node's padding and border: its content box is its bounds inset by these.
    [[nodiscard]] virtual Insets content_insets(NodeId node) const = 0;
    [[nodiscard]] virtual NodeState state(NodeId node) const = 0;
    virtual void emit(NodeId node, std::string_view event, const Value& args) = 0;
    // A bindable property changed from inside (a slider moved): its source
    // learns the value (two-way binding).
    virtual void write_back(NodeId node, std::string_view property, const Value& value) = 0;
    virtual void invalidate_paint(NodeId node) = 0;
    virtual void invalidate_layout(NodeId node) = 0;
    virtual void invalidate_semantics(NodeId node) = 0;
    // What the input being dispatched did inside a node, for the interaction recorder (D-148; ui.timeline,
    // ui.explain): a record of `kind` under the event's cause, kept at `least` and above (a canvas behaviour's
    // transition: `behavior`, at `actions`).
    virtual void note_interaction(NodeId node, RecordLevel least, std::string_view kind, std::string text) { (void)node, (void)least, (void)kind, (void)text; }
    // Whether a record at `least` is kept now (its text need not be made otherwise).
    [[nodiscard]] virtual bool records(RecordLevel least) const { (void)least; return false; }
    // A view that scrolls moved to `to`: its `x` and `y` written back (their sources learn them) and its node is
    // new to readers — and nothing else is (what its offset moves is where things are: Runtime's
    // semantic_content_revision does not move for it).
    virtual void scrolled(NodeId node, Point to) {
        write_back(node, "x", Value(static_cast<double>(to.x)));
        write_back(node, "y", Value(static_cast<double>(to.y)));
        invalidate_semantics(node);
    }
    virtual void request_frame() = 0;
    // A component's own motion under way (a scroll easing, a knob sliding, a
    // lens on its way): said while painting, the node is animating to every
    // reader — `wait settled` waits for it — until a paint where it is not said.
    virtual void moving(NodeId) {}
    // Scrolls every scroll view around the node so that it is in view (what
    // the `scroll_into_view` action does): a document's anchors, a list's row.
    // Whether a node takes focus now (its kind does, it is shown and not disabled): what the
    // arrows of a toolbar move between.
    [[nodiscard]] virtual bool focusable(NodeId node) const {
        (void)node;
        return false;
    }
    // An address opened by the system (its browser, its mail): a link's activation. Only
    // http, https and mailto; false where no host opens them.
    virtual bool open_url(std::string_view url) {
        (void)url;
        return false;
    }
    // A web page in the system's own view, which the host places over a node (D-141): opened at
    // `url`, `changed` told each change of it (on the UI thread); 0 where the host has no web view
    // (headless, a host without one) — the component then draws its own and opens the system's browser.
    virtual std::uint64_t open_web(std::string_view url, std::function<void(const WebPage&)> changed) {
        (void)url, (void)changed;
        return 0;
    }
    // Where it is in the window (logical pixels) and whether it is shown; a command to it
    // ("navigate" with an address, "back", "forward", "reload"); and closed.
    virtual void place_web(std::uint64_t page, Rect bounds, bool shown) { (void)page, (void)bounds, (void)shown; }
    virtual bool command_web(std::uint64_t page, std::string_view command, std::string_view argument) {
        (void)page, (void)command, (void)argument;
        return false;
    }
    virtual void close_web(std::uint64_t page) { (void)page; }
    virtual void scroll_into_view(NodeId node) = 0;
    // The same for one part of a node (in its coordinates): a line of a long text, a row of a list drawn whole.
    virtual void scroll_into_view(NodeId node, const Rect& part) { (void)part, scroll_into_view(node); }
    // So that the node starts at the top of its view, as far as the view
    // scrolls (a document's anchor followed: its section read from the top).
    virtual void scroll_to_start(NodeId node) { scroll_into_view(node); }
    virtual void focus(NodeId node) = 0;
    // Whether the keyboard is on the node or on something inside it.
    [[nodiscard]] virtual bool holds_focus(NodeId node) const { return (void)node, false; }
    virtual void capture_pointer(NodeId node) = 0;
    virtual void release_pointer() = 0;
    // The pointer kept to a node (a world looked about by the mouse, R5): it no longer moves across the
    // interface or leaves the window, every pointer event goes to the node with `movement` — how far the hand
    // moved — and nothing else sees it. Whether the host could: one that cannot says no, and nothing changes.
    // It ends by `unlock_pointer`, when the window loses focus, when the node goes, or by Escape — which is
    // the person's way out and is not handed to the node.
    virtual bool lock_pointer(NodeId node) { (void)node; return false; }
    virtual void unlock_pointer() {}
    [[nodiscard]] virtual NodeId pointer_locked_to() const { return {}; }
    // Performs one of the node's own actions as the person whose input it is
    // handling — a drag's end, a key its contract does not bind — through the
    // same checks, journal and history (S-12) as any call: what a pointer
    // gesture does is undone as a key's or an agent's is. False when refused or failed.
    virtual bool perform(NodeId node, std::string_view action, const Value& args) = 0;
    // An action of the node's that its own input handling has done already
    // (a drag that moved the value as it went): journaled as the person's
    // and put into the history (S-12) with how to take it back, as if it
    // were performed now — nothing is performed again.
    virtual void performed(NodeId node, std::string_view action, const Value& args, std::vector<Inverse> inverse) = 0;
    // A change the history does not hold (a person's typing, kept by a text
    // box's own undo): what was undone in its scope stays undone — its redo
    // would put back what came before this change, over it.
    virtual void changed_outside_history(NodeId) {}
    // Text input (input methods): where the caret is, so the candidate
    // window follows it.
    virtual void text_input(NodeId node, std::optional<Rect> caret) = 0;
    [[nodiscard]] virtual std::string clipboard_text() = 0;
    virtual void set_clipboard_text(std::string_view text) = 0;
    // What others did here (a panel of another actor's actions): the
    // journal, oldest first; the scope whose `undo` takes an entry back now
    // — it is the last its history holds — if any; that undo, performed as
    // `actor` (none: the person), through the same checks.
    [[nodiscard]] virtual std::span<const ActionEntry> action_journal() const noexcept { return {}; }
    [[nodiscard]] virtual NodeId undoes(std::uint64_t entry) const { (void)entry; return {}; }
    virtual bool undo_entry(std::uint64_t entry, const Actor* actor) { (void)entry, (void)actor; return false; }
    // The person's own agent: the link's state; starting it answers the pairing code (empty where the host cannot).
    [[nodiscard]] virtual const AgentLink& agent_link() const noexcept {
        static const AgentLink none;
        return none;
    }
    virtual std::string link_agent() { return {}; }
    virtual void unlink_agent() {}
    // Whether the person has taken over from every agent (Runtime::take_over, S-14).
    [[nodiscard]] virtual bool taken_over() const { return false; }
    // What each agent last said it intends, or handed back with (Runtime::note), oldest first.
    [[nodiscard]] virtual std::span<const AgentNote> agent_notes() const noexcept { return {}; }
    // The claims held now (D-160), oldest first.
    [[nodiscard]] virtual std::vector<meng::agent::Claim> claims() const { return {}; }
    // While followed, the node is laid out, painted and stated again when an
    // action is journaled or the agent link changes.
    virtual void follow_actions(NodeId node, bool follow) { (void)node, (void)follow; }
    // Where each participant points, types and selects (meng.agent:presence, D-419): the kernel's book for this
    // window's sessions, what their marks are drawn from (an address of subject `ui` is a node's path, a place is in
    // that node's own box). While followed, the node is drawn again when anyone's changes.
    [[nodiscard]] virtual const meng::agent::Presence* presence() const noexcept { return nullptr; }
    // What each participant did, as it is done (meng.agent:acts, D-434): what shows their acts follows it (`on_act`).
    [[nodiscard]] virtual meng::agent::Acts* acts() const noexcept { return nullptr; }
    // Of work played again (a film's, whose next act is on record): where an act's places will be once it is done, in
    // window coordinates, as a first run of the same work saw them. In a window at work no one knows: empty.
    [[nodiscard]] virtual std::vector<Rect> foreseen(std::uint64_t act) const { return (void)act, std::vector<Rect>{}; }
    // The person at this window as the books name them, where an application said ("": only the devices' own name).
    [[nodiscard]] virtual std::string_view window_person() const noexcept { return {}; }
    // The role a participant has here (role@1), as the application that governs them gave it: a theme's marks and motions
    // may be a role's ("": none).
    [[nodiscard]] virtual std::string role_of(std::string_view participant) const { return (void)participant, std::string{}; }
    virtual void follow_presence(NodeId node, bool follow) { (void)node, (void)follow; }
    // A node pointed out over the frame by another — the one an action's
    // record acted on, its record hovered — outlined until another is
    // (empty: none), or `by` goes. Not a cursor: the pixels show it, the
    // tree does not change.
    virtual void point_out(NodeId by, std::string_view path) { (void)by, (void)path; }
    // The host's one hanim Engine: its interactive mode drives a scalar of the
    // node toward a target (scroll offsets, thumbs), on the runtime's clock.
    // For the runtime's own primitives: components draw their state (D-93).
    virtual hanim::Engine& engine() = 0;
    // Runs `fn` at the first frame at or after now + delay, on the clock of
    // the runtime (virtual and render clocks make timers deterministic).
    virtual std::uint64_t after(seconds delay, std::function<void()> fn) = 0;
    // The same, for something that goes on by itself while nothing happens (a caret's blink): hosts wake for it, but
    // it is no work a run waits for (a headless settle stops while only these are due).
    virtual std::uint64_t ambient_after(seconds delay, std::function<void()> fn) { return after(delay, std::move(fn)); }
    // The theme of a scope by its name, where one is set (Runtime::set_scope): what a component draws round a part that is
    // in it. None: the component's own.
    [[nodiscard]] virtual const Theme* scope_theme(std::string_view name) const { (void)name; return nullptr; }
    // How long from this frame to the next of a motion that goes on at rest, `hz` a second: half a refresh of the
    // display less than its interval, so that it is due at the refresh nearest to it, not at the one after.
    [[nodiscard]] virtual seconds ambient_frame(double hz = 60) const { return seconds(1.0 / hz); }
    virtual void cancel(std::uint64_t timer) = 0;
};

// A component states its current layout relationship; it does not animate.
// `box` describes box-shaped carrier geometry, `content` retains local shapes
// and font size. anchor chooses the fixed point when its allocation changes.
struct PaintPart {
    std::string_view role, id, reference;
    Rect allocation;
    Point anchor{0.5f,0.5f};
    mrender::PartKind kind = mrender::PartKind::content;
};

struct PaintContext {
    Services&            services;
    mrender::DisplayList& list;
    NodeId               node;
    Size                 size;     // the node's border box; drawing is in its local coordinates
    Rect                 content;  // the content box (inside padding and border), local coordinates
    NodeState            state;
    const Theme&         theme;
    template <class Draw> requires std::invocable<Draw&>
    void part(const PaintPart& part, Draw&& draw) {
        if (!part.reference.empty()) list.reference_box(0,part.reference,part.allocation);
        const mrender::ReferenceWeight reference{part.reference,1};
        const auto lineage = part.reference.empty() ? std::span<const mrender::ReferenceWeight>{} : std::span<const mrender::ReferenceWeight>(&reference,1);
        list.begin_part({0,part.role,part.id,part.allocation,part.anchor,part.kind,lineage});
        std::invoke(draw);
        list.end_part();
    }
};

struct MeasureContext {
    Services& services;
    NodeId    node;
};

struct EventContext {
    Services& services;
    NodeId    node;
    Point     local;          // pointer position in the node's coordinates
    bool      handled = false;
    bool      stopped = false;
    // Whose input this is (openas): what a component acts on their behalf as. Null for an event no one gave.
    const Actor* actor = nullptr;

    void stop() noexcept { stopped = handled = true; }
    void emit(std::string_view event, const Value& args = {}) { services.emit(node, event, args); }
    void repaint() { services.invalidate_paint(node); }
    void relayout() { services.invalidate_layout(node); }
};

// A component's text as it is laid out, for assistive technology (a screen
// reader's caret and character navigation): the lines in logical order, each
// grapheme's bytes and place on its line, and the selection. A component
// whose text a person edits or selects says it (`text_layout() const`).
struct TextLine {
    std::size_t                begin = 0, end = 0;  // bytes of `text`, the line break included
    Rect                       bounds;             // window coordinates, logical pixels
    bool                       rtl = false;
    std::vector<std::uint8_t>  lengths;            // each grapheme's bytes (at most 255: a longer one is split)
    std::vector<float>         positions, widths;  // each grapheme's start along the line and its advance
    std::vector<std::uint8_t>  word_starts;        // the graphemes that begin a word (its trailing spaces are its own)
    // The next line goes on along this one: a line of more than 255
    // graphemes is several (assistive technology counts a run's in an octet).
    bool                       continues = false;
};
struct TextLayout {
    std::string           text;
    std::vector<TextLine> lines;
    std::size_t           anchor = 0, focus = 0;  // the selection, in graphemes (equal: the caret)
};

// A line of a component's text as it is drawn: its bytes of the text (the line's break with it) and its box in the
// window. What a host places a page's own text by — the Web host's document layer puts each line's words where the
// canvas draws them. A component whose text is a paragraph says its lines (`text_lines() const`); none while it is
// not drawn.
struct TextLineBox {
    std::size_t begin = 0, end = 0;
    Rect        bounds;
    // Each grapheme of the line where it is drawn: its bytes and its left and right edges (window coordinates), in
    // the text's order — how a word of the line is found on the canvas.
    struct Stop {
        std::size_t begin = 0, end = 0;
        float       left = 0, right = 0;
    };
    std::vector<Stop> stops;
};
// A laid-out paragraph's lines, the paragraph drawn at `origin` (window coordinates).
[[nodiscard]] std::vector<TextLineBox> text_line_boxes(const mlibs::text::Paragraph& paragraph, Point origin);

struct ActResult {
    bool        ok = true;
    Value       data;
    std::string error;  // refused or failed: why
    // A reversible action that changed something and can be taken back: the
    // actions that take it back, in order — `toggle` for a toggle,
    // `set_value` with the value it replaced. The runtime keeps them in the
    // history (S-12); empty: it gives none, and is not in the history.
    std::vector<Inverse> undo;

    [[nodiscard]] static ActResult done(Value v = {}) { return {true, std::move(v), {}, {}}; }
    [[nodiscard]] static ActResult fail(std::string why) { return {false, {}, std::move(why), {}}; }
    // done(v).undo_by("set_value", Value{}.set("value", old))
    [[nodiscard]] ActResult&& undo_by(std::string action, Value args = {}) && {
        undo.push_back({std::move(action), std::move(args)});
        return std::move(*this);
    }
    ActResult& undo_by(std::string action, Value args = {}) & {
        undo.push_back({std::move(action), std::move(args)});
        return *this;
    }
};

struct ActContext {
    Services&    services;
    NodeId       node;
    const Value& args;
    // Who acts (openas): a person, an agent, a program — what a component
    // that seats players or keeps owners checks. Null outside an action.
    const Actor* actor = nullptr;
    // An undo or redo putting back what was (S-12): a value as it was,
    // exactly — not snapped to a step, not rounded.
    bool restoring = false;
};

struct SemanticsContext {
    Services& services;
    NodeId    node;
    NodeState state;
};

// What lies under a point of a framework-drawn window (D-75), for the
// system's own moving and resizing (so snapping and fullscreen still work).
enum class WindowArea : std::uint8_t {
    client, drag,
    resize_top_left, resize_top, resize_top_right, resize_right,
    resize_bottom_right, resize_bottom, resize_bottom_left, resize_left,
};

// The function table of a component type.
struct ComponentType {
    std::string_view          name;
    const spec::ContractInfo* contract = nullptr;
    Role                      role = Role::generic;
    bool                      focusable = false;
    bool                      clips = false;  // children are clipped to the node
    bool                      overlay = false;  // laid out and painted above everything, placed by `placement`
    // It draws its own disabled state (a button's muted text, a select's veil); else a disabled node of it is drawn,
    // children included, at the theme's `disabled_opacity`.
    bool                      draws_disabled = false;
    // It takes gamepad input (on_event's GamepadEvent): a window's host starts its gamepads once one is mounted.
    bool                      gamepads = false;
    std::string_view          cursor;         // the pointer's shape over it: "text", "pointer", "grab" … (empty: inherit)
    void* (*create)() = nullptr;
    void (*destroy)(void*) = nullptr;
    void (*mount)(void*, Services&, NodeId) = nullptr;
    bool (*set_prop)(void*, std::string_view, const Value&) = nullptr;  // false: not this component's
    Value (*get_prop)(const void*, std::string_view) = nullptr;
    void (*style)(const void*, const Theme&, mlibs::layout::Style&) = nullptr;
    Size (*measure)(void*, MeasureContext&, std::optional<float>, std::optional<float>, mlibs::layout::Available, mlibs::layout::Available) = nullptr;
    float (*baseline)(void*, MeasureContext&, Size) = nullptr;
    // What it draws, recorded — nothing more: a node no one can see is not painted (N5: outside what its clip or
    // the window shows), so what it makes, schedules or remembers belongs in laid_out or its timers.
    void (*paint)(const void*, PaintContext&) = nullptr;
    void (*paint_over)(const void*, PaintContext&) = nullptr;  // after the children (focus rings, scroll bars)
    // The surfaces it paints itself (a switch's track and thumb), for an
    // effect over it (neon lights them, metaball merges them, D-69); none:
    // its box. Answers how many it wrote.
    std::size_t (*effect_shapes)(const void*, Size, Rect content, std::span<mrender::EffectShape> out) = nullptr;
    // A window's frame (D-75): what a point of its box is — its title bar
    // moves the window, its edges resize it — or nothing, for what is beneath.
    std::optional<WindowArea> (*window_area)(const void*, Point local, Size) = nullptr;
    // Which points of its box take the pointer (a figure over a page: only
    // where it is drawn, the page beneath elsewhere); none: all of it.
    bool (*hits)(const void*, Point local, Size) = nullptr;
    // Whether a point is its own before its children's: a handle between two of them that reaches a little over each.
    bool (*hits_first)(const void*, Point local, Size) = nullptr;
    // What the node shows at a point of itself, when what it shows was drawn elsewhere (a world in a viewport):
    // what `ui.drew` says beside the node — which subject, and where in it. Nothing to say: a null value.
    Value (*shown_at)(const void*, Point local, Size) = nullptr;
    // Text a person can select (a page's words, as on any web page): the byte
    // offset at a local point (none: not selectable now), and its text.
    std::optional<std::size_t> (*text_offset)(const void*, Point local) = nullptr;
    std::string_view (*text_of)(const void*) = nullptr;
    bool (*event)(void*, EventContext&, const InputEvent&) = nullptr;
    ActResult (*act)(void*, ActContext&, std::string_view) = nullptr;
    // What an action would do, changing nothing (a dry run, S-13): `data`
    // the value the node would have, `undo` the inverse it would give, or a
    // failure and why. Optional; without it a dry run states only the checks.
    ActResult (*preview)(const void*, ActContext&, std::string_view) = nullptr;
    void (*semantics)(const void*, SemanticsContext&, spec::SemanticNode&) = nullptr;
    // A scroll container: its children are offset by this (and clipped).
    Point (*scroll_offset)(const void*) = nullptr;
    std::optional<TextLayout> (*text_layout)(const void*) = nullptr;  // its text, laid out (assistive technology)
    std::vector<TextLineBox> (*text_lines)(const void*) = nullptr;     // its text's lines as drawn (a page's own text over a canvas)
    // The theme changed: drop what was resolved from it (shaped text).
    void (*restyle)(void*) = nullptr;
    // An overlay's place (overlays only).
    Placement (*placement)(const void*) = nullptr;
    // Whether a key of its contract has something to do now, by the action it runs; one that has not goes on to what is
    // around it (Escape where nothing is chosen). None: every key of its contract is taken.
    bool (*takes_key)(const void*, std::string_view action) = nullptr;
    // A composite component's own children (a select's popup and options),
    // after those its element gave; built again on Services::recompose.
    std::vector<Element> (*compose)(void*) = nullptr;
    // Virtualising components (spec S-7): every item, materialised or not,
    // in order, as the semantic tree states them (`path` is the node's), and
    // materialising one by its key.
    std::vector<spec::SemanticNode> (*virtual_items)(const void*, std::string_view path) = nullptr;
    // Optional: a number that changes whenever `virtual_items` would answer differently, unique to the instance (a
    // long list's items are read again only when its rows or its selection change, not each frame it scrolls).
    // Without it the items are read each time the semantic tree is.
    std::uint64_t (*items_revision)(const void*) = nullptr;
    bool (*reveal)(void*, std::string_view key) = nullptr;
    // The keys of the items a gesture holds (S-14): what a drag of one clip, row or key leaves to others. None: it
    // cannot say which, or holds none, and what is held is the component whole.
    std::vector<std::string> (*held_items)(const void*) = nullptr;
    // A virtualising component whose items need not become nodes to be acted
    // on (a canvas's thousands): one item's semantics by key, stated or not,
    // and its actions, performed by the component.
    std::optional<spec::SemanticNode> (*virtual_item)(const void*, std::string_view path, std::string_view key) = nullptr;
    ActResult (*act_item)(void*, ActContext&, std::string_view key, std::string_view action) = nullptr;
    // After each layout pass, with bounds known (measured sizes, keeping
    // something in view): changes made here show at the next frame.
    void (*laid_out)(void*) = nullptr;
    // Of a node that watches the pointer (Services::watch_pointer): the person's moved, or left the window. Without
    // it the node is drawn again each time.
    void (*pointer_moved)(void*) = nullptr;
    // The page's time was moved, paused or let go (a time tool, D-60): what
    // the component animates on its own (a canvas's camera) is shown as it
    // was at `t`, as the runtime does for the animations it holds.
    void (*retimed)(void*, hanim::seconds) = nullptr;
    // The host's device is about to go, or another to take its place (a window closes, a device is lost or let go at
    // rest): what the component made on it is destroyed before this returns; `Services::device()` still answers it.
    // A later frame may have a device again. A component that makes nothing on the device has nothing to say.
    void (*device_leaves)(void*) = nullptr;
    // A component that shows a model's rows (a list) takes the view of a row
    // from whoever builds it: a builder, or a view document's `for`.
    void (*set_item)(void*, std::function<Element(const Row&, std::size_t)>) = nullptr;
    // A type made at run time (a view document with an interface) carries
    // what its instances are made from: they come from create_in(context).
    const void* context = nullptr;
    void* (*create_in)(const void* context) = nullptr;
};

// The function table of component class C. C declares `static constexpr
// std::string_view name`, and optionally `role`, `focusable`, `clips`,
// `contract`, and member functions with the shapes the table names.
template <class C>
[[nodiscard]] const ComponentType& component_type() {
    static const ComponentType t = [] {
        ComponentType x;
        x.name = C::name;
        if constexpr (requires { C::role; }) x.role = C::role;
        if constexpr (requires { C::focusable; }) x.focusable = C::focusable;
        if constexpr (requires { C::clips; }) x.clips = C::clips;
        if constexpr (requires { C::cursor; }) x.cursor = C::cursor;
        if constexpr (requires { C::overlay; }) x.overlay = C::overlay;
        if constexpr (requires { C::draws_disabled; }) x.draws_disabled = C::draws_disabled;
        if constexpr (requires { C::gamepads; }) x.gamepads = C::gamepads;
        if constexpr (requires(C& c) { { c.compose() } -> std::same_as<std::vector<Element>>; })
            x.compose = [](void* p) { return static_cast<C*>(p)->compose(); };
        if constexpr (requires(const C& c, std::string_view p) { { c.virtual_items(p) } -> std::same_as<std::vector<spec::SemanticNode>>; })
            x.virtual_items = [](const void* p, std::string_view path) { return static_cast<const C*>(p)->virtual_items(path); };
        if constexpr (requires(const C& c) { { c.items_revision() } -> std::same_as<std::uint64_t>; })
            x.items_revision = [](const void* p) { return static_cast<const C*>(p)->items_revision(); };
        if constexpr (requires(const C& c, std::string_view p) { { c.virtual_item(p, p) } -> std::same_as<std::optional<spec::SemanticNode>>; })
            x.virtual_item = [](const void* p, std::string_view path, std::string_view key) { return static_cast<const C*>(p)->virtual_item(path, key); };
        if constexpr (requires(C& c, ActContext& ctx, std::string_view k) { { c.act_item(ctx, k, k) } -> std::same_as<ActResult>; })
            x.act_item = [](void* p, ActContext& ctx, std::string_view key, std::string_view a) { return static_cast<C*>(p)->act_item(ctx, key, a); };
        if constexpr (requires(C& c, std::string_view k) { { c.reveal(k) } -> std::same_as<bool>; })
            x.reveal = [](void* p, std::string_view key) { return static_cast<C*>(p)->reveal(key); };
        if constexpr (requires(const C& c) { { c.held_items() } -> std::same_as<std::vector<std::string>>; })
            x.held_items = [](const void* p) { return static_cast<const C*>(p)->held_items(); };
        if constexpr (requires(C& c) { c.laid_out(); })
            x.laid_out = [](void* p) { static_cast<C*>(p)->laid_out(); };
        if constexpr (requires(C& c) { c.pointer_moved(); })
            x.pointer_moved = [](void* p) { static_cast<C*>(p)->pointer_moved(); };
        if constexpr (requires(C& c, hanim::seconds t) { c.retimed(t); })
            x.retimed = [](void* p, hanim::seconds t) { static_cast<C*>(p)->retimed(t); };
        if constexpr (requires(C& c) { c.device_leaves(); })
            x.device_leaves = [](void* p) { static_cast<C*>(p)->device_leaves(); };
        if constexpr (requires(const C& c) { { c.placement() } -> std::same_as<Placement>; })
            x.placement = [](const void* p) { return static_cast<const C*>(p)->placement(); };
        if constexpr (requires(const C& c, std::string_view action) { { c.takes_key(action) } -> std::same_as<bool>; })
            x.takes_key = [](const void* p, std::string_view action) { return static_cast<const C*>(p)->takes_key(action); };
        if constexpr (requires { C::contract(); }) x.contract = &C::contract();
        if constexpr (requires(C& c, std::function<Element(const Row&, std::size_t)> f) { c.item = std::move(f); })
            x.set_item = [](void* p, std::function<Element(const Row&, std::size_t)> f) { static_cast<C*>(p)->item = std::move(f); };
        x.create = [] { return static_cast<void*>(new C()); };
        x.destroy = [](void* p) { delete static_cast<C*>(p); };
        if constexpr (requires(C& c, Services& s, NodeId n) { c.mount(s, n); })
            x.mount = [](void* p, Services& s, NodeId n) { static_cast<C*>(p)->mount(s, n); };
        if constexpr (requires(C& c, const Value& v) { { c.set_prop(std::string_view{}, v) } -> std::same_as<bool>; })
            x.set_prop = [](void* p, std::string_view k, const Value& v) { return static_cast<C*>(p)->set_prop(k, v); };
        if constexpr (requires(const C& c) { { c.get_prop(std::string_view{}) } -> std::same_as<Value>; })
            x.get_prop = [](const void* p, std::string_view k) { return static_cast<const C*>(p)->get_prop(k); };
        if constexpr (requires(const C& c, const Theme& t, mlibs::layout::Style& s) { c.style(t, s); })
            x.style = [](const void* p, const Theme& t, mlibs::layout::Style& s) { static_cast<const C*>(p)->style(t, s); };
        if constexpr (requires(C& c, MeasureContext& m, std::optional<float> w, mlibs::layout::Available a) {
                          { c.measure(m, w, w, a, a) } -> std::same_as<Size>;
                      })
            x.measure = [](void* p, MeasureContext& m, std::optional<float> w, std::optional<float> h, mlibs::layout::Available aw,
                           mlibs::layout::Available ah) { return static_cast<C*>(p)->measure(m, w, h, aw, ah); };
        if constexpr (requires(C& c, MeasureContext& m, Size s) { { c.baseline(m, s) } -> std::same_as<float>; })
            x.baseline = [](void* p, MeasureContext& m, Size s) { return static_cast<C*>(p)->baseline(m, s); };
        if constexpr (requires(const C& c, PaintContext& ctx) { c.paint(ctx); })
            x.paint = [](const void* p, PaintContext& ctx) { static_cast<const C*>(p)->paint(ctx); };
        if constexpr (requires(const C& c, Size sz, Rect r, std::span<mrender::EffectShape> o) { { c.effect_shapes(sz, r, o) } -> std::same_as<std::size_t>; })
            x.effect_shapes = [](const void* p, Size sz, Rect r, std::span<mrender::EffectShape> o) { return static_cast<const C*>(p)->effect_shapes(sz, r, o); };
        if constexpr (requires(const C& c, Point p, Size sz) { { c.window_area(p, sz) } -> std::same_as<std::optional<WindowArea>>; })
            x.window_area = [](const void* p, Point at, Size sz) { return static_cast<const C*>(p)->window_area(at, sz); };
        if constexpr (requires(const C& c, Point p, Size sz) { { c.hits(p, sz) } -> std::same_as<bool>; })
            x.hits = [](const void* p, Point at, Size sz) { return static_cast<const C*>(p)->hits(at, sz); };
        if constexpr (requires(const C& c, Point p, Size sz) { { c.hits_first(p, sz) } -> std::same_as<bool>; })
            x.hits_first = [](const void* p, Point at, Size sz) { return static_cast<const C*>(p)->hits_first(at, sz); };
        if constexpr (requires(const C& c, Point p, Size sz) { { c.shown_at(p, sz) } -> std::same_as<Value>; })
            x.shown_at = [](const void* p, Point at, Size sz) { return static_cast<const C*>(p)->shown_at(at, sz); };
        if constexpr (requires(const C& c, Point p) { { c.text_offset(p) } -> std::same_as<std::optional<std::size_t>>; })
            x.text_offset = [](const void* p, Point at) { return static_cast<const C*>(p)->text_offset(at); };
        if constexpr (requires(const C& c) { { c.text_of() } -> std::convertible_to<std::string_view>; })
            x.text_of = [](const void* p) -> std::string_view { return static_cast<const C*>(p)->text_of(); };
        if constexpr (requires(const C& c, PaintContext& ctx) { c.paint_over(ctx); })
            x.paint_over = [](const void* p, PaintContext& ctx) { static_cast<const C*>(p)->paint_over(ctx); };
        if constexpr (requires(C& c, EventContext& ctx, const InputEvent& e) { { c.on_event(ctx, e) } -> std::same_as<bool>; })
            x.event = [](void* p, EventContext& ctx, const InputEvent& e) { return static_cast<C*>(p)->on_event(ctx, e); };
        if constexpr (requires(C& c, ActContext& ctx) { { c.act(ctx, std::string_view{}) } -> std::same_as<ActResult>; })
            x.act = [](void* p, ActContext& ctx, std::string_view a) { return static_cast<C*>(p)->act(ctx, a); };
        if constexpr (requires(const C& c, ActContext& ctx) { { c.preview(ctx, std::string_view{}) } -> std::same_as<ActResult>; })
            x.preview = [](const void* p, ActContext& ctx, std::string_view a) { return static_cast<const C*>(p)->preview(ctx, a); };
        if constexpr (requires(const C& c, SemanticsContext& ctx, spec::SemanticNode& n) { c.semantics(ctx, n); })
            x.semantics = [](const void* p, SemanticsContext& ctx, spec::SemanticNode& n) { static_cast<const C*>(p)->semantics(ctx, n); };
        if constexpr (requires(const C& c) { { c.scroll_offset() } -> std::same_as<Point>; })
            x.scroll_offset = [](const void* p) { return static_cast<const C*>(p)->scroll_offset(); };
        if constexpr (requires(const C& c) { { c.text_layout() } -> std::same_as<std::optional<TextLayout>>; })
            x.text_layout = [](const void* p) { return static_cast<const C*>(p)->text_layout(); };
        if constexpr (requires(const C& c) { { c.text_lines() } -> std::same_as<std::vector<TextLineBox>>; })
            x.text_lines = [](const void* p) { return static_cast<const C*>(p)->text_lines(); };
        if constexpr (requires(C& c) { c.restyle(); })
            x.restyle = [](void* p) { static_cast<C*>(p)->restyle(); };
        return x;
    }();
    return t;
}

}  // namespace omui
