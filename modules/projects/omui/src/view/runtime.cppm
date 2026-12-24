// omui.view:runtime — the tree of a running interface and its frames.
//
// The runtime owns the nodes (a component instance each, with properties,
// bindings, handlers, transitions and a layout box), runs a frame
// (§3.1 of the plan) —
//
//   input → handlers and actions → signals → regions rebuilt → animations
//   → layout (incremental) → paint (display list)
//
// — and answers the questions the semantic layer, agents, scripts and tests
// ask: what is at this path, what does this node say about itself, perform
// this action. Everything runs on the thread that owns the runtime; other
// threads post work through the queue.
export module omui.view:runtime;

import std;
import omui.core;
import meng.agent;
import mlibs.layout;
import mrender.vector;
import mrender.raster;
import mlibs.rhi;
import mlibs.pipeline;
import mlibs.text;
import mlibs.compose;
import mlibs.stats;
import :element;
import :theme;
import :error;
import :model;
import :component;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::memory::FunctionRef;
}

export namespace omui {

// How much drawings move when they change (Runtime::set_motion_level).
enum class MotionLevel : std::uint8_t { full, reduced, off };

// How the frame is drawn here and now (performance tiers §4, §5, D-94): the
// device's tier (its host's), and what the frame budget allows — the
// governor lowers motion, then effects, when frames keep missing it, and
// raises them again when there is room. Recorded with a session (an input):
// a replay draws as the recording did.
struct Adaptation {
    mlibs::pipeline::Tier tier = mlibs::pipeline::Tier::t3;     // the device's
    MotionLevel    motion = MotionLevel::full;    // at most this (the person's own setting may be less)
    mlibs::pipeline::Tier effects = mlibs::pipeline::Tier::t4;  // effects drawn as on this tier, at most the device's
    std::string    reason;                        // why it is so now, said plainly
    friend bool operator==(const Adaptation&, const Adaptation&) = default;
};

// The morphs universal motion moves a changed drawing by (D-93): hanim.visual's, and the glyph source their text
// is read through, installed at the slot `omui.core.morphs` (mlibs.compose; terminal design §9 step ③) by a
// program's root that draws pixels — omui::run (omui.sdk's feature `morphs`), the headless host where none is, a
// program or test of its own. A program that draws none (a terminal) does not, and carries none of them: there a
// change shows at once, as with motion off, and the log says so once. Installed already: nothing changes.
std::expected<void, mlibs::compose::Error> install_morphs();
// Whether they are installed.
[[nodiscard]] bool morphs_installed() noexcept;

// What a host that draws pixels brings for its renderers, where the program installed none: mrender's pixel effects (a
// node's `pixel_effect`, a closing window's dissolve), the morphs (a change moving), mlibs.image's picture reader (the
// view's `image`). What cannot be installed is said.
void install_drawing();

// A node's drawing moving between two (Runtime::motions).
struct MotionState {
    NodeId      node;
    std::string path;
    double      progress = 0;   // its curve's, 0 to 1 (a spring may pass 1 on its way)
    double      start = 0, end = 0;
    std::size_t matched = 0, from_only = 0, to_only = 0, glyphs_kept = 0;
};

// Development aids drawn over the interface (never in what tests pin).
struct DebugOptions {
    bool   bounds = false;     // every node's border box, coloured by depth
    bool   repaints = false;   // nodes whose properties changed flash
    bool   inspector = false;  // the hovered node: its boxes, path, type, size and source line
    bool   hud = false;        // frame time (mean, p95), nodes, layout and paint counts
    double slow_frame_ms = 0;  // a frame slower than this logs its phases ("frame" category); 0: off
};

// How far a frame goes: the semantic tree alone (H0: build and reconcile),
// with layout (H1: bounds, hit testing), or to a display list (H2 and up).
enum class Stages : std::uint8_t { semantics, layout, paint };

struct RuntimeOptions {
    Theme                 theme = Theme::light();
    mlibs::text::FontCollection* fonts = nullptr;  // nullptr: the runtime loads the default fonts
    hanim::Clock           clock = hanim::Clock::virtual_time();
    Size                  size{800, 600};   // logical pixels
    float                 scale = 1.0f;     // physical pixels per logical pixel
    bool                  reduce_motion = false;
    bool                  reduce_transparency = false;  // see-through materials (glass) drawn opaque
    bool                  dark_preferred = false;       // the person prefers a dark appearance (Runtime::set_dark_preferred)
    bool                  agent_players = false;  // agents may join as players (Services::agent_players)
    Stages                stages = Stages::paint;
    bool                  complete_frames = false;  // every frame as at rest (Services::complete_frames): offline renders
    DebugOptions          debug;
    // The frame's pipeline (D-66): nullopt is runtime_pipeline(stages). A
    // custom one may replace, add or leave out stages; `plugins` adds the
    // stage plugins it names to the runtime's registry.
    std::optional<mlibs::pipeline::Description>            pipeline;
    std::function<void(mlibs::pipeline::Registry&)>        plugins;
    // Null preserves the legacy global fallback. Applications and embedded
    // providers bind an instance so caps, grants and sessions are isolated.
    std::shared_ptr<AgentAccess> access;
};

// What the stages of a frame exchange (pipeline resources). The tree, the
// layout and the bounds are the runtime's own state, passed as tokens: a
// stage reading `bounds` runs after the stage that computes them.
struct FrameTree {
    class Runtime* runtime = nullptr;
};
struct FrameLayout {
    class Runtime* runtime = nullptr;
};
struct FrameBounds {
    class Runtime* runtime = nullptr;
};
namespace frame_resource {
inline constexpr std::string_view input = "frame";     // FrameInput, from the caller
inline constexpr std::string_view tree = "tree";       // FrameTree, from the caller
inline constexpr std::string_view layout = "layout";   // FrameLayout
inline constexpr std::string_view bounds = "bounds";   // FrameBounds
inline constexpr std::string_view display = "display"; // mrender::DisplayList
}  // namespace frame_resource

// A style's effect on what a selector names (D-69): "window" (the whole
// window), a component type ("button"), or "role:<role>" ("role:switch").
// `effect` is written as the pixel_effect property is: {name, params…}. A
// node's own pixel_effect wins.
struct EffectRule {
    std::string selector;
    Value       effect;
};

// Whose devices input comes from (D-419): the actor's own virtual devices — its own pointer and focus in the window —
// or the system's, as the person at the machine gives it (interface tests; the person's pointer and focus move).
enum class InputFrom : std::uint8_t { virtual_devices, system_devices };

// A participant's pointer and focus in the window (D-419): the system's, and each other participant's whose input
// came from its own virtual devices, in the window's own places (the kernel's book says them by node: meng.agent:presence).
struct PointerFocus {
    Actor                actor;
    bool                 system = false;  // the system's devices'
    std::optional<Point> pointer;         // window coordinates; none while it has not pointed, or has left the window
    NodeId               under;           // what its pointer is over
    NodeId               pressed;         // what it presses
    NodeId               dragged;         // what it drags: its press has travelled
    NodeId               focus;
};

// One thing the person at the window did, as an agent is told of it (D-472).
struct PersonDeed {
    std::string   what;            // press, act, type, select, resize, take_over, hand_back, rest
    std::string   node;            // by its nearest node with an id of its own ("": none)
    std::string   action;          // a press: what it activated; an act: the action
    Value         value;           // what an act set; a resize's [width, height]
    std::string   built;           // an unanswered press: where a script built the control
    std::size_t   chars = 0;       // typed or selected: how much, never what (D-148)
    double        seconds = 0;     // how long the pointer rested
    std::uint32_t times = 1;       // the same things merged
    bool          taken = true;    // a press: false, nothing took it
    bool          failed = false;  // what it activated or set did not succeed
};

// What the person did since one participant was last told (Runtime::person_did): at most five things and five
// presses on what looks like a control (a role that acts, or focusable) and took nothing, the newest last.
struct PersonDid {
    std::vector<PersonDeed> done, unanswered;
    [[nodiscard]] bool empty() const noexcept { return done.empty() && unanswered.empty(); }
};

// Something a person would see wrong, read from the layout and the values drawn, never pixels (Runtime::look_problems,
// D-486).
struct LookProblem {
    std::string node;        // its address ("": the root)
    std::string kind;        // "cut", "outside", "covered", "contrast" or "small"
    std::string fact;        // what, and by how much
    double      by = 0;      // how far it is from right: pixels, bytes or contrast
    friend bool operator==(const LookProblem&, const LookProblem&) = default;
};

// What the runtime refused a participant's input, or took from it (D-419: one control, one participant at a time): who
// holds the control, what they do with it and how long to wait; or that the person took over what it was doing.
struct InputNotice {
    Actor       participant;
    std::string node;              // the control concerned (its path)
    std::string holder;            // who holds it, or took it over ("person:user", "agent:editor")
    std::string doing;             // "pressing", "dragging", "typing"
    double      retry_after = 0;   // seconds; 0 where it was taken over
    bool        taken_over = false;
};

// Host-owned attribution for a half-open event interval. These are trusted
// C++ session handles, never decoded from event/request JSON. Intervals are
// ordered, nonempty, disjoint and bounded by FrameInput::events. Uncovered
// events are the person's; one frame still performs layout and paint once.
struct InputAttribution {
    std::size_t begin = 0, end = 0;
    Actor actor{"agent", "anonymous", {}};
    std::shared_ptr<const AgentSession> session;
    InputFrom from = InputFrom::virtual_devices;
};

struct FrameInput {
    std::optional<hanim::seconds> time;   // virtual and render clocks: the frame's time
    std::vector<InputEvent>      events;
    // Interactive clock: when the host predicts this frame reaches the
    // screen; its animations are evaluated there, so motion keeps pace with
    // what is seen whatever the refresh rate (D-70). Unset: now.
    std::optional<std::chrono::steady_clock::time_point> present_at;
    // The refresh rate of the display the frame goes to (0: unknown).
    double display_hz = 0;
    // Borrowed for the synchronous frame call; a host with one agent batch
    // can provide a stack array, without allocating a container each frame.
    std::span<const InputAttribution> attribution;
};
[[nodiscard]] std::expected<void, ViewFailure> validate_input_attribution(const FrameInput& input);

}  // namespace omui

export namespace mlibs::pipeline {
template <>
struct resource_type<omui::FrameInput> {
    static constexpr std::string_view name = "omui.FrameInput";
};
template <>
struct resource_type<omui::FrameTree> {
    static constexpr std::string_view name = "omui.FrameTree";
};
template <>
struct resource_type<omui::FrameLayout> {
    static constexpr std::string_view name = "omui.FrameLayout";
};
template <>
struct resource_type<omui::FrameBounds> {
    static constexpr std::string_view name = "omui.FrameBounds";
};
template <>
struct resource_type<mrender::DisplayList> {
    static constexpr std::string_view name = "render.DisplayList";
};
}  // namespace mlibs::pipeline

export namespace omui {

// Where a frame's time went, in milliseconds (also traced as spans of the
// category "frame" while openmui.trace records).
struct FrameTimings {
    double timers = 0, input = 0, regions = 0, animations = 0, layout = 0, bounds = 0, paint = 0;
    double other = 0;  // stages a custom pipeline added
    double total = 0;
};

struct FrameStats {
    std::size_t  nodes = 0;
    std::size_t  laid_out = 0;    // layout nodes computed (not from cache)
    std::size_t  painted = 0;     // nodes painted (0 when the list was reused)
    std::size_t  bindings = 0;    // property bindings re-evaluated
    std::size_t  animating = 0;   // animation channels still moving
    FrameTimings timings;
};


// A frame that came late or cost much, kept with what was going on (D-402).
struct SlowFrame {
    std::uint64_t number = 0;       // among the frames shown, from 1
    seconds       at{0};
    double        interval_ms = 0;  // since the frame shown before it, where frames were wanted all the while (0: the first of a stretch)
    std::size_t   missed = 0;       // refreshes in it that showed no new frame
    double        cost_ms = -1;     // what it cost the host, from taking the input to presenting it (negative: not measured)
    double        device_ms = -1;   // of it, the device's part (negative: not measured)
    std::uint64_t cause = 0;        // the input event it came of, or the last before it (`interactions`, ui.explain); 0: none yet
    std::string   reason;           // what asked for frames as it was made ("animation", "camera" …)
    FrameStats    stats;
};
// The frames shown where the display's rate was asked for without a pause: the last 2,400 of them. A stretch's first half
// second — what is made the first time it is used — is told apart.
struct FramePacing {
    mlibs::stats::Pacing steady;
    std::uint64_t        stretches = 0;
    double               longest_at_start_ms = 0;
    std::size_t          missed_at_start = 0;
};

struct FrameOutput {
    const mrender::DisplayList* list = nullptr;  // the runtime's list, valid until the next frame
    bool                       repainted = false;
    bool                       animating = false;  // another frame is wanted
    std::uint64_t              revision = 0;       // semantic revision after the frame
    FrameStats                 stats;
    std::optional<seconds>     next_timer;         // when the earliest timer is due (hosts sleep until then)
    std::optional<seconds>     next_work;          // the same, ambient timers (a caret's blink) left out: what a run waits for
    FrameDemand                demand;             // how often frames are wanted from now on, and why (D-70)
    // Why a stage failed (the pipeline stopped there; logged too); empty
    // when every stage ran. A host may say so, retry, or give up.
    std::string                failure;
};

// What a history holds (S-12), for tools and agents: oldest first.
struct HistoryItem {
    std::string label;          // "toggle on 'main/dark'", or a transaction's own
    std::size_t steps = 1;      // the actions in it (a transaction's several)
    bool        barrier = false;  // irreversible or external: nothing before it can be undone
    std::string by = {};          // who did it, as the journal has it ("" where it no longer does)
    double      at = 0;           // … and when, in seconds of the runtime's clock
};
struct History {
    std::string              scope;  // the scope's path ("app": the window)
    std::vector<HistoryItem> undo, redo;
};

// How many steps a scope's history keeps; the oldest go first.
inline constexpr std::size_t history_limit = 200;

// The process's task pool (Tasks::shared) as the CPU renderer's Parallel:
// hosts draw bands of rows at the same time, with the bytes of a serial render.
[[nodiscard]] mrender::Parallel& raster_parallel() noexcept;

// The runtime's frame pipeline for a level: H0 (semantics) is timers, input,
// regions and animations; H1 (layout) adds layout and bounds; H2 (paint)
// adds paint and the debug overlay. Its stage plugins are
// `omui.view.<stage>`.
[[nodiscard]] mlibs::pipeline::Description runtime_pipeline(Stages stages);

// An explicitly selected local presentation layer, independent of business
// layout and style values. All drawable kinds and descendants use the same
// layer; ordinary component state feedback remains live beneath it.
enum class PresentationChannel : std::uint8_t { none=0, translation=1, rotation=2, scale=4, shear=8, transform=15, image=16 };
[[nodiscard]] constexpr PresentationChannel operator|(PresentationChannel a,PresentationChannel b) noexcept {
    return static_cast<PresentationChannel>(static_cast<unsigned>(a)|static_cast<unsigned>(b));
}
struct PresentationTarget {
    NodeId node;
    PresentationChannel channels=PresentationChannel::transform;
    mlibs::geom::Point anchor{.5f,.5f};
};
enum class PresentationError : std::uint8_t { invalid_node,invalid_configuration,occupied,busy,stale,invalid_pose,capacity,unsupported_frame,invalid_effect,stale_effect };
[[nodiscard]] constexpr std::string_view presentation_error_name(PresentationError error) noexcept {
    switch(error) {
        case PresentationError::invalid_node:return "invalid-node";
        case PresentationError::invalid_configuration:return "invalid-configuration";
        case PresentationError::occupied:return "occupied";
        case PresentationError::busy:return "busy";
        case PresentationError::stale:return "stale";
        case PresentationError::invalid_pose:return "invalid-pose";
        case PresentationError::capacity:return "capacity";
        case PresentationError::unsupported_frame:return "unsupported-frame";
        case PresentationError::invalid_effect:return "invalid-effect";
        case PresentationError::stale_effect:return "stale-effect";
    }return "unknown";
}
struct PresentationFailure { PresentationError code; std::size_t target=0; };
struct PresentationState {
    NodeId node;
    hanim::Transform2D pose;
    mlibs::geom::Point anchor;
    PresentationChannel channels=PresentationChannel::none;
    bool has_frame=false, applied=false;
    std::optional<PresentationError> error;
    std::size_t image_effects=0,image_parameters=0;
};
struct PresentationImageLayer {
    mrender::EffectRef effect;
    std::uint64_t generation=0;
    std::span<const float> parameters;
};
struct PresentationEffects {std::span<const PresentationImageLayer> layers;};
inline constexpr std::size_t presentation_max_image_layers=64,presentation_max_image_parameters=4096;
class PresentationLease {
public:
    PresentationLease() noexcept = default;
    PresentationLease(PresentationLease&&) noexcept;
    PresentationLease& operator=(PresentationLease&&) noexcept;
    PresentationLease(const PresentationLease&)=delete;
    PresentationLease& operator=(const PresentationLease&)=delete;
    ~PresentationLease();
    [[nodiscard]] bool attached() const noexcept;
    [[nodiscard]] std::span<const PresentationTarget> targets() const & noexcept {return targets_;}
    std::span<const PresentationTarget> targets() const && = delete;
    // All selected fields publish together. No time, playback or callback is
    // owned here. Unselected fields belong to their other declared writers.
    // Cold reservation for a selected node's image channel; existing values
    // remain live. Capacity is bounded and shared with this lease's lifetime.
    [[nodiscard]] std::expected<void,PresentationFailure> reserve_effects(std::size_t target,std::size_t layers,std::size_t parameters);
    void release_effects(std::size_t target) noexcept;
    // An empty effects span leaves image channels alone. Otherwise it has
    // one entry per target, and poses plus image chains publish atomically.
    [[nodiscard]] std::expected<void,PresentationFailure> publish(std::span<const hanim::Transform2D>,std::span<const PresentationEffects> = {});
    void release() noexcept;
private:
    friend class Runtime;
    class Runtime* runtime_=nullptr;
    std::uint64_t token_=0;
    std::weak_ptr<const void> life_;
    std::vector<PresentationTarget> targets_;
};

class Runtime final : public Services {
public:
    explicit Runtime(RuntimeOptions options = {});
    ~Runtime() override;
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    // ── mounting ──
    // Mounts a view at a slot (a top-level id), replacing what was there, in its place among the slots.
    NodeId mount(std::string_view slot, View view);
    // Mounts a view beneath every other slot: painted first, reached by the
    // pointer last (a window's own frame, under the application).
    NodeId mount_beneath(std::string_view slot, View view);
    void unmount(std::string_view slot);
    // The view mounted at a slot, as it was mounted (none: nothing is): a host that moves a region to another window
    // mounts it there from this and unmounts it here.
    [[nodiscard]] std::optional<View> mounted_view(std::string_view slot) const;
    // The slots that have a view mounted, by name.
    [[nodiscard]] std::vector<std::string> mounted_slots() const;
    // A region shows the slot (a view document's `slot`, a script's slot()):
    // what is mounted under the name goes there rather than the top level.
    [[nodiscard]] bool claimed(std::string_view slot) const;
    // The slot's view keeps `insets` from the window's edges (the
    // application inside a window's own frame); none by default.
    void set_slot_insets(std::string_view slot, Insets insets);
    [[nodiscard]] Insets slot_insets(std::string_view slot) const;
    // The corners of the window's own edge, where its frame rounds them: what darkens the whole of it keeps inside them.
    void set_window_corners(CornerRadii corners);
    [[nodiscard]] NodeId root() const noexcept;

    // ── the tree ──
    [[nodiscard]] bool valid(NodeId node) const noexcept;
    [[nodiscard]] NodeId find(std::string_view path) const override;
    // The component of type C at a node — the program's own access to what
    // it mounted (a canvas's statistics for its HUD); null when the node is
    // not a C. Checked against C's type, not cast blindly (no RTTI needed).
    template <class C>
    [[nodiscard]] C* component(NodeId node) noexcept {
        return static_cast<C*>(instance_of(node, component_type<C>()));
    }
    [[nodiscard]] void* instance_of(NodeId node, const ComponentType& type) noexcept;
    [[nodiscard]] const void* instance_of(NodeId node, const ComponentType& type) const noexcept;
    [[nodiscard]] std::string path(NodeId node) const override;
    [[nodiscard]] NodeId parent(NodeId node) const override;
    [[nodiscard]] std::vector<NodeId> children(NodeId node) const override;
    [[nodiscard]] const ComponentType& type(NodeId node) const;
    [[nodiscard]] std::source_location origin(NodeId node) const;  // where its element was built
    // Where a script built it, `file:line:column` (development mode keeps it;
    // Live Design's design.locate), or empty.
    [[nodiscard]] std::string_view built_at(NodeId node) const;
    // What a node shows at a point of the window, when what it shows was drawn elsewhere (its component's
    // `shown_at`): null where it has nothing to say.
    [[nodiscard]] Value shown_at(NodeId node, Point window) const;
    // The other way: the nodes a script built on a line of a file (its path as
    // the script was run by), in tree order.
    [[nodiscard]] std::vector<NodeId> built_on(std::string_view file, std::uint32_t line) const;
    [[nodiscard]] Value get(NodeId node, std::string_view property) const override;
    void set(NodeId node, std::string_view property, const Value& value) override;
    // A property read from a source from now on: a signal, an expression, two-way
    // where the source writes (what an element's property is; the C ABI's omuiBind).
    void bind(NodeId node, std::string property, Source source);
    // Handlers added at run time (scripts); returns a token for `off`.
    std::uint64_t on(NodeId node, std::string event, Handler handler) override;
    void off(std::uint64_t token) override;
    // Pre-order traversal from the root.
    void walk(FunctionRef<void(NodeId, int depth)> visit) const;
    [[nodiscard]] std::size_t node_count() const noexcept;
    // The node whose index is `index` (display-list node markers carry it).
    [[nodiscard]] NodeId node_at_index(std::uint32_t index) const;

    // ── frames ──
    FrameOutput frame(const FrameInput& input = {});
    [[nodiscard]] const mrender::DisplayList& display_list() const noexcept;
    // A node's layout style as the layout has it for the frame last laid out (mlibs.layout's: CSS's flexbox and
    // grid model) — what projects a frame's look reads it (omui.semantic's look); none for a node the layout has not.
    [[nodiscard]] const mlibs::layout::Style* layout_style(NodeId node) const;
    [[nodiscard]] std::expected<PresentationLease,PresentationFailure> acquire_presentation(std::span<const PresentationTarget>);
    [[nodiscard]] std::optional<PresentationState> presentation(NodeId) const noexcept;
    void resize(Size size, float scale);
    // An external allocation change, scoped to this existing subtree. Unlike
    // model reordering, placement follows the new layout while content/state
    // keeps its motion. resize opens this transaction for the whole tree.
    // Ends after consequent layout and laid_out region rebuilds settle, not
    // after an animation/timer duration. Invalid boundaries are ignored.
    void constraints_changed(NodeId boundary);
    [[nodiscard]] Size size() const noexcept;
    [[nodiscard]] float scale() const noexcept;
    [[nodiscard]] hanim::Clock& clock() noexcept;
    // Time control for tools (the animation inspector, time-travel
    // debugging): the application's time follows the host's clock until one
    // of these is used, and then the host's time mapped by them. Timers and
    // animations both follow it. Seeking re-evaluates every live animation at
    // the new time (animations are pure functions of time), backwards too.
    struct TimeState {
        hanim::seconds host{0};   // the host's clock
        hanim::seconds shown{0};  // what the application sees
        bool          controlled = false;
        bool          paused = false;
        double        rate = 1;
    };
    void pause_time(bool paused);
    void set_time_rate(double rate);
    void step_time(hanim::seconds dt);   // takes effect at the next frame
    void seek_time(hanim::seconds t);    // takes effect at the next frame
    void release_time();                // back to the host's time
    [[nodiscard]] TimeState time_state() const noexcept;
    // Frames drawn in the last second of real time (a frame with nothing to
    // draw is not one): what a HUD shows as its frame rate.
    [[nodiscard]] double frame_rate() const noexcept;
    // The last frames' statistics, oldest first (up to 240).
    [[nodiscard]] std::vector<FrameStats> frame_history() const;
    // A frame the host showed: after presenting it, the host says when and
    // what it cost (D-59). A frame with nothing new to show is not one.
    void frame_shown(ShownFrame f) noexcept;
    [[nodiscard]] const ShownFrames& shown_frames() const noexcept override;
    // How evenly they came (a diagnosis made in the process, by when the host had presented each; a judgement is measured
    // outside it), and the sixteen slowest since the runtime began, the slowest first.
    [[nodiscard]] FramePacing frame_pacing() const;
    [[nodiscard]] std::vector<SlowFrame> slow_frames() const;
    // Who draws the frames, as the host says ("cpu", "webgpu", "webgl", "vulkan"…).
    void set_renderer(std::string name);
    // Who gives the input of the frames that follow, when it is not the
    // person at the machine: an agent giving input as their devices would
    // (the agent protocol's `input`). The actions that input performs are
    // the agent's (openas: its actor, via the input), journaled as theirs
    // and decided as their requests over the bus are: the person's own
    // actions refused (S-10), the cap and the grants (S-11), the answer an
    // irreversible one needs. None: the person again. `from`: whose devices it comes from — the actor's own virtual
    // ones (its own pointer and focus, D-419), or the system's.
    void set_input_actor(std::optional<Actor> actor, std::shared_ptr<const AgentSession> session = {}, InputFrom from = InputFrom::virtual_devices);
    // Everyone's pointer and focus here, the system's first (D-419).
    [[nodiscard]] std::vector<PointerFocus> pointers_and_focuses() const;
    [[nodiscard]] const meng::agent::Presence* presence() const noexcept override;
    [[nodiscard]] meng::agent::Acts* acts() const noexcept override;
    [[nodiscard]] bool less_motion() const override;
    [[nodiscard]] std::vector<Rect> foreseen(std::uint64_t act) const override;
    [[nodiscard]] std::string_view window_person() const noexcept override;
    [[nodiscard]] std::string role_of(std::string_view participant) const override;
    void follow_presence(NodeId node, bool follow) override;
    // What was refused of or taken from `participant`'s input since this was last asked (D-419).
    [[nodiscard]] std::vector<InputNotice> take_input_notices(const Actor& participant);
    // When the person's own devices last said anything — pointer, wheel, keys, text, touch —, on now()'s clock: not a
    // participant's input, nor one an agent gave through the system's devices. None until they have. An application tells
    // by it that they were away (nothing for a while, then something again).
    [[nodiscard]] std::optional<double> person_input() const noexcept;
    void set_agent_access(std::shared_ptr<AgentAccess> access);
    [[nodiscard]] AgentAccess& agent_access() noexcept;
    [[nodiscard]] const AgentAccess& agent_access() const noexcept;
    [[nodiscard]] std::shared_ptr<AgentAccess> agent_access_binding() const noexcept;
    [[nodiscard]] std::string_view renderer() const noexcept override;
    // The frame's pipeline and the stage plugins it is built from: tools
    // read them, and replace, add or remove stages between frames.
    [[nodiscard]] mlibs::pipeline::Pipeline& frame_pipeline() noexcept;
    [[nodiscard]] mlibs::pipeline::Registry& stage_plugins() noexcept;
    // Told as each frame begins and as it is done, whatever became of it: what is asked once a frame and answered from
    // then on is held between the two (none: nobody).
    void around_frames(std::function<void(bool begins)> told);
    void set_debug(DebugOptions debug);
    [[nodiscard]] const DebugOptions& debug() const noexcept;
    // Everything the runtime knows of a node, for tools (`omui agent inspect`):
    // type, contract, where it was built, properties, layout style and frame,
    // bounds, state, transitions and handlers.
    [[nodiscard]] Value inspect(NodeId node) const;
    // When the earliest timer is due (hosts sleep until then); none when no timer waits.
    [[nodiscard]] std::optional<seconds> next_timer() const noexcept;
    [[nodiscard]] std::optional<seconds> next_work() const noexcept;  // ambient timers left out
    [[nodiscard]] NodeId hit_test(Point window) const override;
    [[nodiscard]] NodeId control_at(Point window) const override;

    // ── actions, focus, verbs ──
    // Performs an action of a node (pointers, keys, agents and scripts all
    // come here): S-1 effects and their answers (needs-answer), S-4 nodes
    // being removed, disabled nodes, the verb a node invokes. `call.args`
    // are the action's arguments; answers with an envelope.
    Envelope act(NodeId node, std::string_view action, const Invocation& call = {});
    // An action on an item a virtualising node holds without a node of its
    // own (its `act_item`): the item's action checked as a node's is —
    // effect, answer, arguments — and journaled.
    Envelope act_item(NodeId holder, std::string_view key, std::string_view action, const Invocation& call = {});
    // An item of a virtualising node, stated or not (its `virtual_item`).
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(NodeId holder, std::string_view key) const override;
    [[nodiscard]] bool acts_on_items(NodeId holder) const;
    [[nodiscard]] std::span<const ActionEntry> action_journal() const noexcept override;

    // The interaction recorder (D-148): development mode keeps everything
    // (full); otherwise errors, unless the application says otherwise.
    // Live Design's presentation (D-149): for `duration` from now, a design
    // step is seen over the application's own motion, as its kind says
    // (design_presentation); what did not change does not move, and the
    // person's motion level still holds.
    void present_design(seconds duration = seconds(0.9));
    // How the next design steps are presented (W14 step 4, designer-set):
    //   edit       what it adds grows in — written and unfolded from its top,
    //              a parent before what it holds; what it removes dissolves;
    //              what it changes springs, the nearest the change first;
    //   undo       played back: what the undone step made unwrites and what it
    //              took writes back, each the last first;
    //   switch_to  the shared elements (the same id, or found again by role
    //              and name) carried from where they were to where they are;
    //              the rest fades in and out.
    // `pace` scales its time (0.25 … 4; 2 is twice as fast). `changes`: what the step changes (its words,
    // its places) springs at the pace too — a show played (generate.replay: each change seen over its beat);
    // otherwise a change keeps the application's own motion (a preview flying, an undo's order).
    struct DesignPresentation {
        enum class Kind : std::uint8_t { edit, undo, switch_to };
        Kind   kind = Kind::edit;
        double pace = 1;
        bool   changes = false;
    };
    void set_design_presentation(DesignPresentation presentation);
    [[nodiscard]] DesignPresentation design_presentation() const noexcept;
    // A design change the person follows (LD3, D-480, D-485): set before a design edit, what it changes is held as it
    // was on screen and shown place by place (omui.view:unshown), the application at the newest all along. `change` is
    // the participant's change number: a new one, their next change.
    struct Followed {
        std::string   who;
        std::uint64_t change = 0;
    };
    void follow_design(std::optional<Followed> by);
    // Of the change followed: these places' words, and their step of a batch (shown in order).
    void name_unshown(std::span<const std::string> places, std::string_view words, std::uint32_t step);
    // The places shown since this was last asked: whose change it was, when it was made, from when to when it was seen
    // (now()'s clock). What nobody asks for is kept up to the latest 1024.
    struct ShownPlace {
        std::string who, place;
        double      made = 0, began = 0, ended = 0;
    };
    [[nodiscard]] std::vector<ShownPlace> take_shown_places();
    // A design change of one place, as its source says it: the node, the property and its values as JSON. One that is no
    // value (what a press does) has none, and its maker's words for a property. Taken once, by who tells the change as an act, at the moment it was made.
    struct OnePlace {
        std::string node, property, before, after;
        double      at = 0;  // now()'s
    };
    void changed_one(std::optional<OnePlace> place);
    [[nodiscard]] std::optional<OnePlace> take_changed_one();
    // How many places wait to be shown, and when the oldest was made (now()'s clock).
    struct Waiting {
        std::size_t           places = 0;
        std::optional<double> since;
    };
    [[nodiscard]] Waiting unshown() const;
    void show_newest();  // all of them, as one transition
    // The drawing of the application as it is now, whole: what a capture takes while places are being shown.
    [[nodiscard]] const mrender::DisplayList& complete_list() const noexcept;
    // The picture held still (D-482): the window stands as it is once what moves has arrived, half a second at most; the
    // application and everybody at work in it go on, and what reads it (a capture, a node's place, the semantic tree) reads
    // it as it is. `owner`, and `live`, the nodes (paths, or their ends) shown over the picture as they are, with what they open; `hidden`:
    // those not shown meanwhile. Let go, or its owner gone, the window goes from the picture to the application as it is by then.
    void hold_still(NodeId owner, std::vector<std::string> live, std::vector<std::string> hidden = {}) override;
    void let_go() override;
    void view_still(const Affine& view) override;
    [[nodiscard]] std::span<const StillPlace> still() const noexcept override;
    [[nodiscard]] std::vector<DomainPlace> places(NodeId node) const override;
    [[nodiscard]] std::vector<Rect> written(NodeId node) const override;
    // Whether a design edit's presentation moves what is mounted at `slot` (every slot's view, unless said so): a view
    // that reports on the design rather than being part of it — a replay's card and course, a maker's note, the
    // agents' presence — is not presented and keeps its own motion (its caption read as it changes, its course at the
    // step). Kept for the slot's name, mounted or not.
    void set_slot_presented(std::string_view slot, bool presented);
    [[nodiscard]] bool slot_presented(std::string_view slot) const;
    void set_record_level(RecordLevel level);
    [[nodiscard]] RecordLevel record_level() const noexcept;
    // What was recorded of the input events after `since` (a cause; 0: all
    // that is kept — the last 4096 records), oldest first.
    [[nodiscard]] std::vector<InteractionRecord> interactions(std::uint64_t since = 0) const;
    // Every frame since the recorder kept everything (full: development
    // mode) — its time and the input it was given — as a scenario a fresh
    // instance replays (`--replay`, W12): {"omui", "kind": "input", "size",
    // "frames": [{"t", "events"?}…]}. What a person typed is in it: it is
    // kept only at full, and read as the person's records are.
    [[nodiscard]] Value input_scenario() const;
    // A press and what came of it: from the pointer's press to its release,
    // the records and the actions they led to, and what it comes to in a
    // sentence ("activated main/save", "released outside main/save …").
    struct Explanation {
        std::uint64_t                  cause = 0;  // the press's
        std::vector<InteractionRecord> records;
        std::vector<ActionEntry>       actions;
        std::string                    summary;
    };
    // The last press within a few pixels of `at`, or the one numbered
    // `cause`; nothing when none is recorded.
    [[nodiscard]] std::optional<Explanation> explain(std::optional<Point> at, std::uint64_t cause = 0) const;
    // What the person did, for their agents (D-472): their presses, the values they set and the choices they made,
    // what they typed (how much) and selected, the window resized, taking over and handing back, and where the pointer
    // rested over a second — never a path of movement. Kept unless the recorder is off, whatever its level.
    // `person_did` answers what was done since `participant` was last told, and takes note that it was.
    [[nodiscard]] PersonDid person_did(std::string_view participant);
    // Whether the person has done something `participant` was not told (a rest is not doing something).
    [[nodiscard]] bool person_has_done(std::string_view participant);
    // What was done until now is told to no one (the person turned the telling off, or on again).
    void forget_person();
    [[nodiscard]] NodeId undoes(std::uint64_t entry) const override;
    bool undo_entry(std::uint64_t entry, const Actor* actor) override;
    // The actions a node offers now, with their effects.
    [[nodiscard]] std::vector<spec::ActionDesc> actions(NodeId node) const;
    // An application verb, as `act` performs an action: its checks (S-1,
    // S-10, S-11), a dry run, the journal; an irreversible or external one
    // ends what the window's history can undo (S-12).
    Envelope invoke(std::string_view verb, const Invocation& call = {});

    // ── history and transactions (S-12, S-13) ──
    // A reversible action whose implementation gives its inverse
    // (ActResult::undo) joins the history of its scope: the nearest node
    // around it (or itself) with `undo_scope`, else the window (the root).
    // `undo` and `redo` are actions of the scope's node, offered while there
    // is something to undo or redo; undoing performs the inverses as the one
    // undoing would perform them. An irreversible or external action is a
    // barrier: undo stops there (refused). A read action is not recorded; an
    // action that gives no inverse is not recorded either. Any new change
    // clears what could be redone.
    // Inside an action's handlers — a button's on_activated, a verb's
    // function, what a change of value calls — how the program takes back
    // what it just did, and does it again: the action joins its scope's
    // history (undo runs `undo`, redo runs `redo`), as an action whose
    // component gives its inverse does. A reversible action that changes
    // the program's own state says how here, or undo passes over it.
    // Outside an action, nothing.
    void taken_back_by(std::function<void()> undo, std::function<void()> redo);
    // The person takes over from every agent (spec S-14): until they hand
    // back, each change an agent asks for — an action, a verb, undo or redo,
    // a transaction, a preview — is refused with `conflict` (no retry_after:
    // the person decides when), and nothing it asked for takes effect after;
    // reading stays open to it, and what it did stays in the history, to be
    // undone a step at a time. The person's own verbs `agents.take_over` and
    // `agents.hand_back` do the same from a control (an agent cannot: S-10).
    void take_over();
    void hand_back();
    [[nodiscard]] bool taken_over() const override;
    // An agent says what it intends, or hands back (AgentNote): the one note
    // an actor has is replaced (empty text: withdrawn); its presence shows it.
    void note(AgentNote note);
    [[nodiscard]] std::span<const AgentNote> agent_notes() const noexcept override;
    // What a person would see wrong as of the last frame (D-486): a text cut short or a word broken, a node past its
    // parent or over its sibling, a text hard to read on what is under it (under 4.5:1; 3:1 from 24 px), a press
    // target under 24 x 24 px beside another.
    [[nodiscard]] std::vector<LookProblem> look_problems() const;
    // Lines kept for `participant`'s next answer, and those kept, taken: what the checks of a design found.
    void keep_checks(std::string_view participant, std::vector<std::string> lines);
    [[nodiscard]] std::vector<std::string> take_checks(std::string_view participant);
    // Claims (D-160): an actor holding a part of the interface while it designs it — a node by its
    // path ("main/settings/notifications"), one of its properties, or the node and everything
    // inside it — so another agent's change there is refused (`conflict`: who holds it, what for,
    // for how long). The book is the agent kernel's (meng::agent::Claims: what meets, leases,
    // renewal); here it is kept on the runtime's clock and recorded. A person is never held; `by`
    // a person releases any claim, and taking over releases them all.
    std::expected<meng::agent::Claim, meng::agent::Claim> claim(const meng::agent::ClaimRequest& request, const Actor& by);  // error: the claim in the way
    bool release_claim(std::string_view node, std::string_view property, const Actor& by);
    [[nodiscard]] std::vector<meng::agent::Claim> claims() const override;
    // The claim another than `actor` holds over this node (itself, a property of it, or a subtree around it), if one.
    [[nodiscard]] std::optional<meng::agent::Claim> claim_over(NodeId node, std::string_view actor) const;
    // Who performs the action under way (its handlers run inside it): what
    // an action the program performs in turn carries on as its actor
    // (openas: an agent's click that takes a card takes it as the agent).
    // None outside an action.
    [[nodiscard]] std::optional<Actor> acting() const;
    // Trusted host code may retain the current authority for a deferred
    // continuation. Resubmit through invoke/act: permissions are checked
    // again, and revoked sessions remain revoked. Never accept this from JSON.
    [[nodiscard]] std::optional<Invocation> current_invocation() const;
    // The press under way: its number (each press of a pointer counts one),
    // none while no pointer is held. What a drag changes, step by step, is one
    // gesture: a program's own history joins its steps by it (a slider
    // dragged twice is two steps, however quick).
    [[nodiscard]] std::optional<std::uint64_t> pointer_gesture() const;
    [[nodiscard]] NodeId undo_scope(NodeId node) const;
    [[nodiscard]] History history(NodeId scope) const;
    void clear_history(NodeId scope);
    Envelope undo(NodeId scope, const Invocation& call = {});
    Envelope redo(NodeId scope, const Invocation& call = {});
    // A transaction: the actions performed until it ends are one step of
    // history, all done or all taken back. Inside one, an irreversible or
    // external action is refused before it runs (nothing could take it
    // back), and so are undo and redo. Rolling back takes every step back,
    // last first. Transactions nest: the outermost one decides.
    void begin_transaction(std::string label);
    // A preview (Part 2 §4.1, A: shown before it is allowed): until
    // end_preview nothing done is journaled and nothing drawn moves (motion
    // off: a change shows its end at once), so a transaction run and rolled
    // back inside one is seen only by whoever looks between — the picture of
    // what an agent's actions would make, with nothing left of them after.
    // Previews nest; the outermost ends it.
    void begin_preview();
    void end_preview();
    [[nodiscard]] bool previewing() const noexcept;
    Envelope commit_transaction();
    Envelope rollback_transaction(const Invocation& call = {});
    [[nodiscard]] bool in_transaction() const noexcept;
    [[nodiscard]] NodeId focused() const noexcept;
    void focus_next(bool backward = false);
    [[nodiscard]] Verbs& verbs() noexcept override;
    [[nodiscard]] UiQueue& queue() noexcept;

    // ── semantics ──
    // The node as the semantic tree states it (contract ①).
    [[nodiscard]] spec::SemanticNode semantic_node(NodeId node) const;
    // A node's text as laid out (a text field's): none when it has none to say.
    [[nodiscard]] std::optional<TextLayout> text_layout(NodeId node) const;
    // A node's text as drawn, line by line (a paragraph's, a heading's): none when it says none or is not drawn.
    [[nodiscard]] std::vector<TextLineBox> text_lines(NodeId node) const;
    // Bumped whenever a node's semantics may have changed.
    [[nodiscard]] std::uint64_t semantic_revision() const noexcept;
    // Bumped whenever a node's semantics may have changed in more than where it is: not when only geometry moved
    // (a layout's frame placed again, a view's offset, what that brings into or out of sight) and the views that
    // scroll took their own new offsets (a scroll: the view's node says where it is now). A reader whose last read
    // is of this revision re-reads the views that scroll and only where every other node is (semantic_geometry).
    [[nodiscard]] std::uint64_t semantic_content_revision() const noexcept;
    // Where a node is for its readers, as semantic_node states it before its component speaks: its border in the
    // window (none without layout) and whether it is drawn nowhere — outside the window or what an ancestor clips to.
    struct SemanticGeometry {
        std::optional<spec::Rect> bounds;
        bool                      offscreen = false;
        friend bool operator==(const SemanticGeometry&, const SemanticGeometry&) = default;
    };
    [[nodiscard]] SemanticGeometry semantic_geometry(NodeId node) const;

    // ── theme ──
    void set_theme(Theme theme);
    // Whether the person prefers a dark appearance, as the host reads it from the system (a page's
    // prefers-color-scheme, a desktop's setting); false where nothing says. A theme that follows it:
    // `chosen(dark)` is the theme now and again whenever the preference changes, until a theme is set outright
    // (set_theme). omui.theme's schemes are composed this way (`theme::apply(rt, {"system"})`).
    void set_dark_preferred(bool dark);
    [[nodiscard]] bool dark_preferred() const noexcept;
    void set_theme_by_preference(std::function<Theme(bool dark)> chosen);
    [[nodiscard]] bool theme_follows_preference() const noexcept;
    // Its fonts changed (one arrived later: FontCollection::add_fallback):
    // every text shapes and lays out again, drawn in what it has now.
    void fonts_changed();
    // A reader needs every face the host deferred (another language's: a
    // reference frame drawn in it): the host fetches them, as it does when
    // text first has a glyph no face it has covers. Taken once by the host.
    void want_fonts() noexcept;
    [[nodiscard]] bool take_font_request() noexcept;
    // Theme scopes: a subtree with a theme and effect rules of its own — a
    // style pack previewed inside a page that keeps its own. A node joins the
    // scope its `theme_scope` property names, and its descendants with it
    // (overlays it opens too); the nearest scope wins, whole: its theme and
    // its rules replace the runtime's, nothing merges. A name not registered
    // leaves the node in its parent's. "window" rules apply to the node that
    // joins the scope. Setting a registered scope again restyles its nodes.
    void set_scope(std::string_view name, Theme theme, std::vector<EffectRule> rules = {});
    // The same with a theme that follows the person's preference, as `set_theme_by_preference` for the whole window.
    void set_scope_by_preference(std::string_view name, std::function<Theme(bool dark)> chosen);
    void remove_scope(std::string_view name);
    [[nodiscard]] const Theme* scope_theme(std::string_view name) const override;
    [[nodiscard]] const std::vector<EffectRule>* scope_rules(std::string_view name) const;
    // The theme the node is drawn in: its scope's, else the runtime's.
    [[nodiscard]] const Theme& theme_of(NodeId node) const;
    void set_reduce_motion(bool reduce);
    [[nodiscard]] bool reduce_motion() const noexcept;
    // How much the drawing moves when it changes (universal motion, D-93; the
    // user's setting where the application exposes it, D-94): full, reduced
    // (short tweens, no stagger) or off. Reduced motion asked by the system is off.
    void set_motion_level(MotionLevel level);
    [[nodiscard]] MotionLevel motion_level() const noexcept;
    // Where the application is within itself — a page's place, `zh/features`
    // — for hosts with an address to show it (the Web: the URL's hash, a
    // step of the browser's history) and to set it when a person goes back
    // or forward. The application sets it as it goes, and follows it when
    // it changes otherwise (route_revision says when).
    void set_route(std::string route);
    [[nodiscard]] const std::string& route() const noexcept;
    [[nodiscard]] std::uint64_t route_revision() const noexcept;
    // The person's choice among the motions a slot offers (universal motion
    // §5.2: a setting the application exposes — "simple", "liquid", "ink"):
    // a slot whose candidates include it moves by it while it fits the
    // device; others, as they would. Empty: none.
    void set_motion_choice(std::string name);
    [[nodiscard]] const std::string& motion_choice() const noexcept;
    // The morphs under way: whose, how far, how much of the two drawings was matched.
    [[nodiscard]] std::vector<MotionState> motions() const;
    // A hold on a node's morph under way (universal motion §6.2: a tool's —
    // the motion studio, a time knob — or a program's): its own time paused,
    // sought, reversed, slowed. Held, it is kept when it rests, until
    // released (then it goes on from where it is, at the runtime's pace). A
    // node with no morph under way: false, nothing held.
    bool hold_motion(NodeId node);
    void release_motion(NodeId node);
    void pause_motion(NodeId node);
    void play_motion(NodeId node);
    void seek_motion(NodeId node, double seconds);  // since its start: 0 the first drawing, its length the second
    void set_motion_rate(NodeId node, double rate);  // negative: backwards
    // Its length (seconds until it rests) and its own time now; nullopt with no morph under way.
    [[nodiscard]] std::optional<std::pair<double, double>> motion_time(NodeId node) const;
    // The device's tier, as its host finds it (the GPU it has, the Web, an MCU).
    void set_device_tier(mlibs::pipeline::Tier tier, std::string reason);
    [[nodiscard]] const Adaptation& adaptation() const noexcept;
    // As a session recorded it, or a tool sets it: the governor's say set aside until it is turned on again.
    void set_adaptation(const Adaptation& a);
    // The frame-budget governor (performance tiers §4.2): on where frames are
    // shown to a person (the desktop's and the Web's hosts); off in tests,
    // films and replays, where the frames' cost must not change what is drawn.
    void set_governor(bool on);
    // The host's measure of the last frame's whole cost (milliseconds, its
    // raster and present included): what the governor weighs.
    void report_frame_cost(double ms);
    void set_reduce_transparency(bool reduce);
    // What lies out of sight is drawn too — a long list's rows outside its viewport, what is past the window (N5
    // leaves them out of a frame): the frame of a reading of the whole, as a page's look is measured from it
    // (omui.semantic:look). Off again, frames are as before.
    void set_draws_unseen(bool whole);
    [[nodiscard]] bool draws_unseen() const noexcept;

    // ── Services ──
    [[nodiscard]] const Theme& theme() const override;
    [[nodiscard]] bool reduce_transparency() const override;
    // Agents may join as players (the application allows, the person agrees).
    // Whether anything mounted takes gamepad input (a component type that says so, a `gamepad_*` handler): a
    // window's host starts its gamepads then, not before (an idle window polls no devices). Once true, it stays.
    [[nodiscard]] bool gamepads_wanted() const noexcept;
    // Said outright (a component's on_event that takes GamepadEvent without saying `gamepads`, an application's own loop).
    void want_gamepads() noexcept;
    void set_agent_players(bool allowed);
    [[nodiscard]] bool agent_players() const override;
    // The subjects this process holds beside the interface (a world shown in it, the host's frame): what the
    // application's endpoint answers `subjects` with, after `ui`.
    void add_subject(meng::agent::Subject& subject) override;
    void remove_subject(meng::agent::Subject& subject) override;
    [[nodiscard]] std::span<meng::agent::Subject* const> subjects() const noexcept;
    // The books the agent kernel's sessions of this process share for those subjects: what was asked (facts), what
    // changed by address (changes) and who holds which place (claims, on this runtime's clock). Every connection,
    // and an application's own session (Meng Studio's person), reads and holds against the same ones.
    // An application that governs its agents sets the other two (Meng Studio's workbench): requests that ask a
    // person wait in `approvals` without blocking the agent, and each agent's own level in `levels` narrows the
    // access. None: such a request is answered needs-answer, and the access alone decides.
    struct KernelBooks {
        std::shared_ptr<meng::agent::Facts>          facts;
        std::shared_ptr<meng::agent::Changes>        changes;
        std::shared_ptr<meng::agent::Claims>         claims;
        std::shared_ptr<meng::agent::Approvals>      approvals;
        std::shared_ptr<meng::agent::control::Levels> levels;
        // Remarks on places and their threads (meng.agent:annotations), read alike by every session here.
        std::shared_ptr<meng::agent::Annotations>    annotations;
        // What brings a subject for an operation none of its subjects has (SessionOptions::wake): a host's plugins.
        std::function<std::vector<meng::agent::Subject*>(std::string_view operation)> wake;
        // The role a participant has here (SessionOptions::role; role@1), as the application that governs them
        // gave it (Meng Studio's workbench). None: no roles.
        std::function<std::shared_ptr<const meng::agent::Role>(const openas::Actor& actor)> role_of;
        // Where each participant points, types and selects (meng.agent:presence, D-419), one for every session here: the
        // window's own participants are written into it, and what draws their marks reads it.
        std::shared_ptr<meng::agent::Presence> presence;
        // What each participant did (meng.agent:acts, D-434), one for every session here: what shows them follows it.
        std::shared_ptr<meng::agent::Acts> acts;
        // Services::foreseen, of an act by its number: set by whoever plays recorded work a second time.
        std::function<std::vector<Rect>(std::uint64_t act)> foreseen;
        // The person at this window as the books name them ("person:ana"), where an application knows it; the
        // devices' own name (person:user) is theirs whether or not.
        std::string person;
    };
    [[nodiscard]] KernelBooks& kernel_books() noexcept;
    // The pictures components show from elsewhere (Services::add_picture): what a host that draws on the CPU
    // gives its renderer for external_texture() commands (`CpuOptions::external`). Whatever its content's count.
    std::uint64_t add_picture(std::function<std::optional<mrender::raster::ImageView>()> pixels) override;
    // And those drawn on the host's device: what a host that draws on it gives its renderer (`GpuFrameOptions::external`).
    std::uint64_t add_device_picture(std::function<std::optional<mlibs::rhi::Texture>()> texture) override;
    void remove_picture(std::uint64_t number) override;
    [[nodiscard]] bool has_picture(std::uint64_t number) const noexcept;  // shown by a component still
    [[nodiscard]] std::optional<mrender::raster::ImageView> picture(std::uint64_t number) const;
    [[nodiscard]] std::optional<mlibs::rhi::Texture> device_picture(std::uint64_t number) const;
    // Whether a component shows a picture drawn on the device: one the CPU does not have.
    [[nodiscard]] bool has_device_pictures() const noexcept;
    // The device the host draws on (none: the CPU) — the host's to say, once it has one, and again before it lets it go
    // (`nullptr`, or the next one): each component that made something on the one before destroys it in this call
    // (`ComponentType::device_leaves`), so nothing of the interface is on a device when the host destroys it (D-404).
    void set_device(mlibs::rhi::Device* device);
    [[nodiscard]] mlibs::rhi::Device* device() const override;
    [[nodiscard]] bool motion_reduced() const override;
    [[nodiscard]] float pixel_scale() const override { return scale(); }
    [[nodiscard]] bool deterministic() const override;
    [[nodiscard]] bool complete_frames() const override;
    // Whether a device draws the frames (Services::on_device): the host's to say, once it has one.
    void set_on_device(bool on);
    // The host's own way to a picture's pixels, asked before a file is read (a Web page's pictures, decoded by its
    // browser; a site's files as its pages are written). Set before the view is mounted: a picture is read as its
    // node mounts.
    void set_picture_reader(PictureReader reader);
    [[nodiscard]] std::optional<std::expected<Picture, std::string>> read_picture(std::string_view source) override;
    [[nodiscard]] bool on_device() const override;
    [[nodiscard]] FrameDemandLease demand_frames(FrameDemand d) override;
    void release_frames(std::uint64_t token) noexcept override;
    // What the last frame found frames are wanted for: animations, input in
    // the last 300 ms, timers, the leases (D-70).
    // The style's effects (they replace the rules before), and a cross-fade
    // from what is on screen now to what comes, over `length` (a style's or
    // a theme's change seen as one).
    void set_effect_rules(std::vector<EffectRule> rules);
    [[nodiscard]] const std::vector<EffectRule>& effect_rules() const noexcept;
    void crossfade(seconds length);
    // Only the scope's nodes' area (a scoped style's change).
    void crossfade(seconds length, std::string_view scope);
    [[nodiscard]] const FrameDemand& frame_demand() const noexcept;
    // The display's refresh rate, as the host last said (0: unknown).
    [[nodiscard]] double display_hz() const noexcept;
    [[nodiscard]] mlibs::text::FontCollection& fonts() override;
    [[nodiscard]] mrender::ImageStore& images() override;
    [[nodiscard]] hanim::seconds now() const override;
    [[nodiscard]] bool time_paused() const override;
    [[nodiscard]] Rect bounds(NodeId node) const override;
    // The sampled border box actually presented by the last painted frame,
    // including drawing morphs and ancestor transforms. This is independent
    // of ink (transparent controls still have a frame). Before first paint or
    // in a layout-only pipeline, visual layout transforms are the fallback.
    [[nodiscard]] Rect drawn_bounds(NodeId node) const override;
    // What a node draws in the last frame's list, in window coordinates: the bounds of its own drawing and its
    // children's, clipped as drawn and kept to its box — a stretched text is as wide as its words (measured glyph by
    // glyph where the program draws pixels, an em box around each otherwise), what a scroll view cuts off does not
    // count. Nothing drawn, or no frame yet: its drawn box (drawn_bounds). A film's camera comes to this.
    [[nodiscard]] Rect ink_bounds(NodeId node) const;
    [[nodiscard]] std::optional<Point> pointer() const override;
    void watch_pointer(NodeId node) override;
    [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> text_selection(NodeId node) const override;
    void select_text(NodeId node, std::size_t anchor, std::size_t focus) override;
    // The selected text (each node's part, a line apart), and none selected again.
    [[nodiscard]] std::string selected_text() const;
    void clear_text_selection();
    // Where it is on the window as set: through its own and its ancestors'
    // transforms as they are set, not part way through their transitions —
    // a canvas's target node where the camera will show it. Kept as a target
    // API: semantics and real pointer input use the current presented frame.
    [[nodiscard]] Rect screen_bounds(NodeId node) const;
    [[nodiscard]] Size content_size(NodeId node) const override;
    [[nodiscard]] bool folded(NodeId node) const override;
    [[nodiscard]] bool pressable(NodeId node) const override;
    [[nodiscard]] Insets content_insets(NodeId node) const override;
    [[nodiscard]] NodeState state(NodeId node) const override;
    void emit(NodeId node, std::string_view event, const Value& args) override;
    void write_back(NodeId node, std::string_view property, const Value& value) override;
    void invalidate_paint(NodeId node) override;
    void invalidate_layout(NodeId node) override;
    void invalidate_semantics(NodeId node) override;
    void note_interaction(NodeId node, RecordLevel least, std::string_view kind, std::string text) override;
    [[nodiscard]] bool records(RecordLevel least) const override;
    void scrolled(NodeId node, Point to) override;
    void restyle(NodeId node) override;
    void recompose(NodeId node) override;
    Model& model(std::string_view name) override;
    [[nodiscard]] Signal<std::optional<Element>> outlet(std::string_view name) override;
    NodeId reveal(std::string_view path) override;
    // Why revealing `path` for `call` waits: another drags something in a view that would scroll to show it (S-14).
    [[nodiscard]] std::optional<Envelope> reveal_kept(std::string_view path, const Invocation& call) const;
    // A virtualising node's items as the semantic tree states them (S-7).
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(NodeId node) const override;
    [[nodiscard]] std::vector<std::pair<NodeId, Rect>> shown(const meng::agent::Target& target, const meng::agent::Place* place) const override;
    // What says whether they changed (a component's `items_revision`); none: read them each time.
    [[nodiscard]] std::optional<std::uint64_t> items_revision(NodeId node) const;
    // A scroll container's offset as its children were last placed (they are drawn moved back by it): none for a node
    // that does not scroll. Bounds in the window are the content's less the offsets of the containers above.
    [[nodiscard]] std::optional<Point> scroll_offset(NodeId node) const;
    void request_frame() override;
    // Something changed since the last frame, or one was asked for: a host that lets an idle window alone asks this.
    [[nodiscard]] bool owes_frame() const noexcept;
    void moving(NodeId node) override;
    void scroll_into_view(NodeId node) override;
    void scroll_into_view(NodeId node, const Rect& part) override;
    void scroll_to_start(NodeId node) override;
    void focus(NodeId node) override;
    [[nodiscard]] bool holds_focus(NodeId node) const override;
    // The focus moved where a person's keys or assistive technology asked
    // (a page's skip link): its ring drawn.
    void focus_visibly(NodeId node);
    void capture_pointer(NodeId node) override;
    void release_pointer() override;
    bool perform(NodeId node, std::string_view action, const Value& args) override;
    void performed(NodeId node, std::string_view action, const Value& args, std::vector<Inverse> inverse) override;
    void changed_outside_history(NodeId node) override;
    void text_input(NodeId node, std::optional<Rect> caret) override;
    [[nodiscard]] std::string clipboard_text() override;
    void set_clipboard_text(std::string_view text) override;
    hanim::Engine& engine() override;
    std::uint64_t after(seconds delay, std::function<void()> fn) override;
    std::uint64_t ambient_after(seconds delay, std::function<void()> fn) override;
    [[nodiscard]] seconds ambient_frame(double hz = 60) const override;
    void cancel(std::uint64_t timer) override;

    // The text-input request of the last frame (hosts show the IME there).
    [[nodiscard]] std::optional<Rect> text_input_rect() const noexcept;
    // The pointer's shape over the hovered node: its `cursor` property, its
    // type's, or its ancestors' ("default" when none asks).
    [[nodiscard]] std::string_view cursor() const;
    // Where the clipboard is (a host's system clipboard); without one the
    // runtime keeps its own.
    void set_clipboard(std::function<std::string()> read, std::function<void(std::string_view)> write);
    // The host's pointer lock: asked to hold the pointer (true) or let it go; whether it did. A host that has
    // none sets nothing, and `lock_pointer` says no.
    void set_pointer_lock(std::function<bool(bool held)> host);
    bool lock_pointer(NodeId node) override;
    void unlock_pointer() override;
    [[nodiscard]] NodeId pointer_locked_to() const override;
    // Opens an address outside the program (a document's link) where the
    // host can: the desktop's browser, a new tab on the Web. Only http,
    // https and mailto — and, where the host shows a document that has an
    // address of its own (a page: `set_url_opener`'s `relative`), an address
    // without a scheme: one of that document's site, the host's to resolve
    // and follow. False when refused or nothing opens it. Every address
    // asked for is kept, in order (`opened`: what a test reads).
    bool open_url(std::string_view url) override;
    std::uint64_t open_web(std::string_view url, std::function<void(const WebPage&)> changed) override;
    void place_web(std::uint64_t page, Rect bounds, bool shown) override;
    bool command_web(std::uint64_t page, std::string_view command, std::string_view argument) override;
    void close_web(std::uint64_t page) override;
    [[nodiscard]] bool focusable(NodeId node) const override;
    void set_url_opener(std::function<bool(std::string_view)> open, bool relative = false);
    [[nodiscard]] const std::vector<std::string>& opened() const noexcept;
    // A file given to the person (an export: a picture, a document) where
    // the host can: the Web's download, the desktop's Downloads folder;
    // false when nothing takes it. The last files offered are kept, in order
    // (`offered`: what a test reads; at most offered_kept).
    struct OfferedFile {
        std::string name, type, bytes;  // its name, its media type, its contents
    };
    static constexpr std::size_t offered_kept = 16;
    bool offer_file(OfferedFile file);
    void set_file_offer(std::function<bool(const OfferedFile&)> offer);
    [[nodiscard]] const std::deque<OfferedFile>& offered_files() const noexcept;
    // The system's own surfaces where the host has them (W7, D-140): a file
    // chooser, a notification, a tray icon's menu. Each answers false when it
    // is not there after all; what is missing is drawn by the interface
    // instead (the SDK's System), the same on every platform.
    struct FileFilter {
        std::string name;     // "Pictures"
        std::string pattern;  // "png;jpg": extensions, `;`-separated ("*": all)
    };
    struct FileChoice {
        enum class Kind : std::uint8_t { open, save, folder };
        Kind                    kind = Kind::open;
        std::string             title;
        std::vector<FileFilter> filters;
        bool                    many = false;  // open: several files
        std::filesystem::path   start;         // where it begins (default: the working directory)
        std::string             name;          // save: the name offered
    };
    using FilesChosen = std::function<void(std::vector<std::filesystem::path>)>;  // none: cancelled
    struct Notice {
        std::string title, body;
        std::string verb;  // pressed: the application's verb it invokes (none: it only tells)
    };
    struct MenuEntry {
        std::string label;
        std::string verb;  // what choosing it invokes
        bool        checked = false;
    };
    struct NativeSurfaces {
        // `chosen` may be called on another thread: post it (queue()).
        std::function<bool(const FileChoice&, FilesChosen chosen)> choose_files;
        // `pressed`: the person chose the notice (its verb's to run); may be called on another thread.
        std::function<bool(const Notice&, std::function<void()> pressed)> notify;
        std::function<bool(const std::vector<MenuEntry>&, std::string_view tooltip, std::function<void(std::string_view verb)> chosen)> tray;
        // Web pages in the system's own view (D-141), placed over a node: open answers the page's
        // number (0: none here), `changed` may be called on another thread (the runtime posts it).
        std::function<std::uint64_t(std::string_view url, std::function<void(const WebPage&)> changed)> web_open;
        std::function<void(std::uint64_t page, Rect bounds, bool shown)>                             web_place;
        std::function<bool(std::uint64_t page, std::string_view command, std::string_view argument)> web_command;
        std::function<void(std::uint64_t page)>                                                      web_close;
        // A recording the system plays beside the interface (a page's own player: a show's sound, AG8) — `url` as
        // the page names it, from `at` seconds into it at `rate` (0: held there); an empty url stops it. The host
        // keeps it within a frame of that clock until told otherwise; false where it plays none.
        std::function<bool(std::string_view url, double at, double rate)> play_recording;
    };
    void set_native_surfaces(NativeSurfaces surfaces);
    [[nodiscard]] const NativeSurfaces& native_surfaces() const noexcept;
    // What is drawn now as SVG (each node's drawing marked by its path), over
    // `region` (logical pixels; the window when none), where the host can say
    // it in vectors (agent::vector_capture); why not, otherwise.
    [[nodiscard]] std::expected<std::string, ViewFailure> capture_svg(std::optional<Rect> region = {});
    void set_svg_capture(std::function<std::expected<std::string, ViewFailure>(Rect)> capture);
    // What is drawn now as PNG, over `region` (logical pixels; the window
    // when none), drawn by the host's renderer; why not, where it draws none.
    [[nodiscard]] std::expected<std::vector<std::uint8_t>, ViewFailure> capture_png(std::optional<Rect> region = {});
    void set_png_capture(std::function<std::expected<std::vector<std::uint8_t>, ViewFailure>(Rect)> capture);
    // What the application was made from, reloaded at once where it can (a
    // player: its scripts, the modules they import, views, components and
    // themes): what changed on disk, or the files `request` names
    // ({"paths": […]}); {"last": true}, what the last reload did (an
    // automatic one too). The answer: what it reloaded, how long it took, the
    // semantic changes, the problems. The protocol's `reload` adds the pixels
    // and the motion (W2). Why not, where nothing reloads.
    [[nodiscard]] std::expected<Value, ViewFailure> reload_sources(const Value& request);
    void set_source_reloader(std::function<std::expected<Value, ViewFailure>(const Value&)> reloader);
    // The person's own agent (agent connect, D-95), where the host can link
    // one — the Web, through a bridge on the person's machine: link_agent()
    // starts looking for it and answers the pairing code the person gives
    // their agent (the same code while it still looks); empty where the
    // host cannot. The host says how it links, and each state it hears.
    std::string link_agent() override;
    void unlink_agent() override;
    [[nodiscard]] const AgentLink& agent_link() const noexcept override;
    [[nodiscard]] std::uint64_t agent_link_revision() const noexcept;
    // The link as a script reads it (spec §6, agentLink()): {state, code, agent, version, platform, error}, a signal the
    // runtime keeps as each state is heard.
    [[nodiscard]] Signal<Value> agent_link_signal() const;
    struct AgentLinker {
        std::function<std::string()> link;
        std::function<void()>        unlink;
    };
    void set_agent_linker(AgentLinker linker);
    void agent_link_changed(AgentLink link);
    void follow_actions(NodeId node, bool follow) override;
    void point_out(NodeId by, std::string_view path) override;
    [[nodiscard]] const std::string& pointed_out() const noexcept;

    struct Impl;  // defined by the implementation (omui.view:impl)

private:
    void themed(Theme theme);
    friend class PresentationLease;
    [[nodiscard]] bool owns_presentation(const PresentationLease&) const noexcept;
    [[nodiscard]] std::expected<void,PresentationFailure> reserve_presentation_effects(PresentationLease&,std::size_t,std::size_t,std::size_t);
    void release_presentation_effects(PresentationLease&,std::size_t) noexcept;
    [[nodiscard]] std::expected<void,PresentationFailure> publish_presentation(const PresentationLease&,std::span<const hanim::Transform2D>,std::span<const PresentationEffects>);
    void release_presentation(const PresentationLease&) noexcept;
    std::unique_ptr<Impl> impl_;
};

// The pictures a runtime's viewports show, as textures on a host's device (what its GPU frame takes for them,
// `GpuFrameOptions::external`): one drawn on that device is shown as it is; one of pixels is put on a texture of
// its own, again only when its number changes. Each host that draws on a device keeps one; `release` before the
// device goes.
class ShownPictures {
public:
    [[nodiscard]] std::optional<mlibs::rhi::Texture> texture(const Runtime& runtime, mlibs::rhi::Device& device, std::uint64_t number);
    void release(mlibs::rhi::Device& device) noexcept;
    // Why the last picture could not be shown (empty: it was).
    [[nodiscard]] const std::string& failed() const noexcept { return failed_; }

private:
    struct Held {
        std::uint32_t       handle = 0;
        mlibs::rhi::Texture texture;
        std::uint64_t       number = 0;
        std::uint32_t       width = 0, height = 0;
    };
    std::vector<Held> held_;
    std::string       failed_;
};

}  // namespace omui
