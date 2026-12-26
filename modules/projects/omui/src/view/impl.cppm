// omui.view:impl — the runtime's internals, shared by its implementation
// units (runtime, tree, props, frame, input, act); exported to no one.
module omui.view:impl;

import std;
import :error;
import omui.core;
import meng.agent;
import mlibs.layout;
import mlibs.rhi;
import hanim.core;
import hanim.effect;
import hanim.engine;
import mlibs.hash;
import mlibs.pipeline;
import mrender.vector;
import mrender.raster;
import mlibs.text;
import hanim.visual;
import mlibs.compose;
import :element;
import :glyphs;
import :theme;
import :model;
import :component;
import :runtime;
import :unshown;
import mrender.text;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::memory::SlotMap;
}

namespace omui {

// The pixel effects this program has: mrender's, installed at their slot by the program's root where it draws pixels
// (omui::run, the pixel hosts), or none — a terminal names no effect, and carries none. Absent, a node's effect is
// left out (Runtime::Impl::effect_state says so, once).
[[nodiscard]] inline const mrender::EffectInfo* effect_info(mrender::EffectRef ref) {
    const mrender::EffectRegistry* effects = mrender::installed_effects();
    return effects ? effects->info(ref) : nullptr;
}
[[nodiscard]] inline std::optional<mrender::EffectRef> find_effect(std::string_view name) {
    const mrender::EffectRegistry* effects = mrender::installed_effects();
    return effects ? effects->find(name) : std::nullopt;
}
[[nodiscard]] inline std::vector<float> effect_params(mrender::EffectRef ref, std::span<const std::pair<std::string_view, float>> values = {}) {
    const mrender::EffectRegistry* effects = mrender::installed_effects();
    return effects ? effects->params(ref, values) : std::vector<float>{};
}
[[nodiscard]] inline std::uint64_t effect_generation(mrender::EffectRef ref) {
    const mrender::EffectRegistry* effects = mrender::installed_effects();
    return effects ? effects->generation(ref) : 0;
}

// The table universal motion takes drawings apart, makes, draws and catches morphs through, and reads their text's
// glyphs by (hanim.visual's, mrender.text's glyph cache): installed at `morphs_slot` by install_morphs (motion.cpp), so
// a program whose root installs none (a terminal) carries none of it. Called per changed root and per frame of a
// morph, never per pixel.
struct Morphs {
    hanim::visual::Matter (*extract)(const mrender::DisplayList& source, std::size_t begin, std::size_t end,
                                     const hanim::visual::Resolver& resolver) = nullptr;
    std::shared_ptr<const hanim::visual::Morph> (*make)(hanim::visual::Matter from, hanim::visual::Matter to, hanim::visual::Options options,
                                                        double start) = nullptr;
    void (*draw)(const hanim::visual::Morph& morph, double t, mrender::DisplayList& out, const hanim::visual::NestedDraw& nested,
                 const mrender::PushLayer* live) = nullptr;
    hanim::visual::Matter (*snapshot)(const hanim::visual::Morph& morph, double t, const hanim::visual::NestedDraw& nested,
                                      const hanim::visual::SnapshotContext& context) = nullptr;
    // The glyphs a morph's text is read by: a source over the runtime's fonts, emptied when they change.
    std::unique_ptr<mrender::GlyphSource> (*glyphs)(mlibs::text::FontCollection& fonts) = nullptr;
    void (*clear)(mrender::GlyphSource& glyphs) = nullptr;
    std::optional<Rect> (*glyph_ink_bounds)(const mrender::DrawGlyphs& run, const Affine& transform, mrender::GlyphSource& source) = nullptr;
    std::optional<mrender::Path> (*glyph_outline)(const mrender::DrawGlyphs& run, std::size_t glyph, mrender::GlyphSource& source) = nullptr;
    // The frame's pass that moves what drew something else (Runtime::Impl::move_by_morphs), and the choice of a node's
    // motion for a slot by the theme's rules and its own `motion` (Runtime::Impl::select_motion): read only through
    // here, so a program that installs no morphs carries neither — nothing moves there, a change shows at once.
    void (*move)(Runtime::Impl& runtime) = nullptr;
    const MotionSpec* (*select)(Runtime::Impl& runtime, NodeId id, std::size_t slot, bool fallback) = nullptr;
    // The frame's pass that projects a presentation's pose and images (hanim's presentation lanes) onto what was drawn
    // (Runtime::Impl::project_presentation): there, a lease is held and never applied.
    void (*project)(Runtime::Impl& runtime) = nullptr;
};

inline constexpr mlibs::compose::Slot<Morphs> morphs_slot{{
    .id = "omui.core.morphs",
    .summary = "universal motion's morphs: a changed drawing moving from what was on screen to what is drawn now (D-93)",
    .absent = "install them at the program's root: omui::install_morphs() (omui::run installs them with omui.sdk's feature "
              "`morphs`, in every world that draws pixels; the headless host where none is); without them a change shows at once, "
              "and a presentation's lease is not drawn"}};

// The table installed at `morphs_slot`, or null: absent. Kept once found.
[[nodiscard]] const Morphs* installed_morphs() noexcept;

struct RegionState;

// One child position of a node: a node, or a region of positions.
struct ChildSlot {
    NodeId                       node;
    std::shared_ptr<RegionState> region;
};

// Children rebuilt when what their builder reads changes. The builder runs
// inside a watch; its elements wait in `pending` until the frame boundary,
// where they are reconciled with the nodes by key.
struct RegionState {
    NodeId                  parent;
    std::shared_ptr<Region> region;
    std::vector<ChildSlot>  slots;
    std::vector<Element>    pending;
    bool                    dirty = false;
    bool                    building = true;  // the watch's first run: elements are taken at once
    Watch                   watch;
};

// The scalar parts of a node's look, by index: the animation channels of
// transitions drive them directly.
enum class Field : std::uint8_t {
    opacity, translate_x, translate_y, scale, rotation, radius, border_width,
    background_r, background_g, background_b, background_a,
    border_r, border_g, border_b, border_a,
    count_,
};
inline constexpr std::size_t field_count = static_cast<std::size_t>(Field::count_);
inline constexpr std::uint32_t background_bits = 0xfu << static_cast<unsigned>(Field::background_r);
inline constexpr std::uint32_t border_bits = 0xfu << static_cast<unsigned>(Field::border_r);

// A colour as the lanes it animates in (OKLab premultiplied by alpha, alpha), and back.
[[nodiscard]] inline std::array<float, 4> color_lanes(const Color& c) noexcept {
    const auto l = hanim::lanes<hanim::Rgba>::to(hanim::Rgba{c.r, c.g, c.b, c.a});
    return {static_cast<float>(l[0]), static_cast<float>(l[1]), static_cast<float>(l[2]), static_cast<float>(l[3])};
}
[[nodiscard]] inline Color lanes_color(const float* f) noexcept {
    const hanim::Rgba c = hanim::lanes<hanim::Rgba>::from({f[0], f[1], f[2], f[3]});
    return {c.r, c.g, c.b, c.a};
}

struct Visual {
    std::array<float, field_count> f{1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    std::optional<CornerRadii>     radii;   // per-corner radii (not animated)
    std::string                    shadow;  // a theme shadow token
    bool                           clip = false;
    bool                           visible = true;
    bool                           hit = true;  // pointer_events: none → false (the node and its subtree)
    bool                           hit_self = true;  // pointer_events: children → false (what is inside takes it, the node not: a layer over another)

    float&       operator[](Field x) noexcept { return f[static_cast<std::size_t>(x)]; }
    float        operator[](Field x) const noexcept { return f[static_cast<std::size_t>(x)]; }
    // The colours' channels in `f` are anim's lanes (OKLab premultiplied by
    // alpha, then alpha), so a transition travels through OKLab (D-60). What
    // is painted is the exact colour that was set while nothing moves, and the
    // lanes' colour in between.
    Color background_color = Color::transparent(), background_target = Color::transparent();
    Color border_color = Color::transparent(), border_target = Color::transparent();
    [[nodiscard]] Color background() const noexcept { return background_color; }
    [[nodiscard]] Color border() const noexcept { return border_color; }
    [[nodiscard]] CornerRadii corners(Size s) const noexcept {
        return (radii ? *radii : CornerRadii::all((*this)[Field::radius])).fitted(s);
    }
};

// The runtime's animated values (D-126): each a lane of the host's one hanim
// Engine in its interactive mode — a node's field, a property's lane, a
// scroll offset — named by the node it belongs to, what it is and its lane,
// and moved on the runtime's own clock (the verbs and reads say when).
class DrivenLanes {
public:
    using Lane = std::optional<hanim::Drive<double>>;
    static constexpr auto channel = hanim::ch::define<double>("ui.lane");

    DrivenLanes() : engine_(*hanim::Engine::make()) {}
    DrivenLanes(const DrivenLanes&) = delete;
    DrivenLanes& operator=(const DrivenLanes&) = delete;

    [[nodiscard]] hanim::Engine& engine() noexcept { return engine_; }
    [[nodiscard]] static hanim::DriveKey key(NodeId node, std::string_view what, unsigned lane) noexcept {
        return mlibs::hash::Fnv1a{}.u64(node.index).u64(node.generation).str(what).u64(lane).value();
    }
    [[nodiscard]] Lane hold(hanim::DriveKey key, double value) {
        auto d = engine_.drive(key, channel);
        if (!d) return std::nullopt;
        static_cast<void>(d->jump(value));
        return *d;
    }
    [[nodiscard]] bool valid(const Lane& c) const noexcept { return c && c->settled().has_value(); }
    // Its value at `t` (its target when motion is reduced).
    [[nodiscard]] double value(const Lane& c, seconds t, const hanim::Policy& policy = {}) const noexcept {
        if (!c) return 0;
        if (policy.reduce_motion) return target(c);
        return c->value(t).value_or(0);
    }
    [[nodiscard]] double target(const Lane& c) const noexcept { return c ? c->target().value_or(0) : 0; }
    [[nodiscard]] bool settled(const Lane& c, seconds t) const noexcept { return !c || c->settled(t).value_or(true); }
    void tween_to(Lane& c, seconds start, double to, seconds duration, hanim::Ease ease) { if (c) static_cast<void>(c->tween_to(to, duration, ease, start)); }
    void spring_to(Lane& c, seconds start, double to, hanim::SpringParams params) { if (c) static_cast<void>(c->spring_to(to, params, start)); }
    void glide(Lane& c, seconds start, double velocity) { if (c) static_cast<void>(c->glide(velocity, {}, start)); }
    void jump(Lane& c, double value) { if (c) static_cast<void>(c->jump(value)); }
    void remove(Lane& c) {
        if (c) static_cast<void>(c->release());
        c.reset();
    }

private:
    hanim::Engine engine_;
};

struct Node {
    // Move-only, and said so: its watches cannot be copied. Without this a
    // standard library whose std::map move may throw (MSVC's) makes
    // vector<optional<Node>> copy on growth and instantiates a copy of them.
    Node() = default;
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;
    Node(Node&&) = default;
    Node& operator=(Node&&) = default;
    ~Node() = default;

    const ComponentType* type = nullptr;
    void*                instance = nullptr;
    std::string          segment;       // explicit id or structural (S-8)
    bool                 explicit_id = false;
    std::string          key;
    NodeId               parent;
    // Cached by placement for overlay nodes only. A boundary is a view
    // property, never a component-specific overlay convention.
    NodeId               overlay_boundary;
    Rect                 overlay_area;
    Size                 overlay_measured;
    float                overlay_stacked = 0;
    std::optional<Point> overlay_origin;  // where it opens from, a fraction of its bounds (its anchor's middle, or the point)
    std::vector<ChildSlot> slots;
    std::vector<NodeId>  children;      // the slots flattened
    mlibs::layout::NodeId       layout = mlibs::layout::no_node;

    std::map<std::string, Value, std::less<>>      props;     // the current value of every set property
    std::vector<std::string>                       element_props;  // the names its element set
    std::map<std::string, Source, std::less<>>     sources;   // where bound properties come from
    std::map<std::string, Watch, std::less<>>      bindings;
    std::vector<std::pair<std::string, Handler>>   handlers;
    std::function<std::optional<Rect>(const Showing&)> shows;  // Element::shows
    std::function<std::vector<DomainPlace>(const NodeIn&)> places;  // Element::places
    std::function<std::vector<Rect>(const NodeIn&)> written;        // Element::written
    std::map<std::string, Transition, std::less<>> transitions;

    Visual               visual;
    std::array<DrivenLanes::Lane, field_count> channels{};
    std::uint32_t        moving = 0;    // bit per field: its channel is still moving
    // Any other property in transition (D-60): layout properties, a
    // component's numbers and colours. Each frame applies its value.
    struct PropAnimation {
        enum class Kind : std::uint8_t { number, integer, percent, color, list };
        std::string                       name;
        Kind                              kind = Kind::number;
        std::uint8_t                      lanes = 1;
        std::array<DrivenLanes::Lane, 4> channels{};
        Value                             target;
        bool                              resting = false;  // settled: kept, so seeking back in time replays it
    };
    std::vector<PropAnimation> prop_animations;
    // Its text's glyph motion (D-68): a pure function of the time since `start`.
    struct GlyphMotionState {
        GlyphMotion motion;
        seconds     start{0};
        seconds     ends{std::numeric_limits<double>::infinity()};  // known after its first paint
    };
    std::optional<GlyphMotionState> glyph_motion;
    // Its pixel effect (D-68): the node's whole drawing in an effect layer.
    // Named scalar animation is prepared by hanim.effect. The legacy
    // duration-only form binds the ordinary `progress` parameter.
    struct PixelEffectState {
        mrender::EffectRef  effect;
        std::vector<float> params;
        struct Animation {
            hanim::PreparedEffects plan;
            std::vector<std::size_t> params;
            std::vector<float> samples;
        };
        std::unique_ptr<Animation> animation; // static/unused effects own no plan or sample buffers
        bool               appearance = false; // retained when the control is disabled
        seconds            start{0};
        std::optional<seconds> duration;
        seconds            delay{0};
        hanim::Ease         ease = hanim::ease::standard;
        bool               reverse = false;
        [[nodiscard]] bool animates(std::size_t index) const noexcept {
            return animation && std::ranges::find(animation->params, index) != animation->params.end();
        }
        // A style's rules for a state (`button:pressed`, `:hovered`, `:focused`): the params while the node is in it,
        // eased to and back over `transition` from wherever they were — a press the glass answers, not a cut.
        struct Variant {
            std::uint8_t       state = 0;  // 1 pressed, 2 hovered, 3 focused (the first that holds wins)
            std::vector<float> params;
        };
        std::vector<Variant> variants;
        std::vector<float>   rest, from;     // the params at rest; where the last change began
        std::uint8_t         shown = 0;      // the state it goes to (0: rest)
        seconds              changed{-1e9};  // when
        seconds              transition{0.3};
        hanim::Ease          transition_ease = hanim::ease::out_back;
    };
    std::optional<PixelEffectState> pixel_effect;
    std::vector<PixelEffectState>   more_effects;   // a list's: each over the one before (`pixel_effect = [noise, neon]`)
    std::optional<PixelEffectState> styled_effect;  // what the style's rules give its type or role
    PixelEffectState     stood_in;                   // what stands in for its effect below the effect's tiers (paint's, a frame's)
    [[nodiscard]] bool effect_moving(seconds now, bool motion_enabled = true) const noexcept {
        if (!motion_enabled) return false;
        auto moving = [&](const PixelEffectState& fx) { return fx.duration && now - fx.start < *fx.duration + fx.delay; };
        return (pixel_effect && moving(*pixel_effect)) || std::ranges::any_of(more_effects, moving) ||
               (styled_effect && (moving(*styled_effect) || (!styled_effect->variants.empty() && now - styled_effect->changed < styled_effect->transition)));
    }
    [[nodiscard]] bool glyphs_moving(seconds now) const noexcept { return glyph_motion && now - glyph_motion->start < glyph_motion->ends; }
    [[nodiscard]] bool props_moving() const noexcept {
        return std::ranges::any_of(prop_animations, [](const PropAnimation& a) { return !a.resting; });
    }
    NodeState            state;
    std::optional<bool>  focusable;
    bool                 shown = false; // painted once: later changes may animate

    Rect                 frame;         // relative to the parent's border box (layout)
    Rect                 bounds;        // window coordinates, without visual transforms
    Rect                 screen;        // window coordinates, through the visual transforms as set (screen_bounds)
    // What its drawing and its descendants' can cover, in its own box's coordinates (the bounds pass): the box, with
    // what is drawn past it (a focus ring, a shadow, an effect's declared reach), and its children's unless it clips.
    // Nothing where that cannot be said (a pose, a morph, glyph motion, an effect moving or without a declared reach):
    // a clipping ancestor then draws it wherever it is (N5).
    std::optional<Rect>  reach;
    std::uint64_t        left_out = 0;  // the paint that left it out under a clip (N5; Impl::paints), 0: none
    Point                content_offset;
    Affine               local;         // parent → node: its frame and visual transforms
    Affine               world;         // node → window before whole-drawing morphs
    // Collected from post-motion NodeFrame metadata, never inferred from ink.
    std::uint64_t        presented_epoch = 0;
    Rect                 presented_bounds, presented_visible;
    Affine               presented_world;
    std::optional<Affine> presented_inverse;
    int                  presented_clip = -1;
    struct Presentation {
        hanim::Transform2D pose;
        std::array<std::uint64_t,5> writers{};
        Point anchor{.5f,.5f};
        bool has_frame=false,applied=false;
        std::optional<PresentationError> error;
        struct ImageLayer {mrender::EffectRef effect;std::uint64_t generation;std::size_t offset,count;};
        struct Images {
            std::vector<ImageLayer> layers;
            std::vector<float> parameters;
            std::size_t layer_limit=0,parameter_limit=0;
        };
        std::unique_ptr<Images> images; // unused image channels own no arrays
        [[nodiscard]] bool attached() const noexcept {return std::ranges::any_of(writers,[](auto token){return token!=0;});}
    } presentation;
    bool projected_anchor=false,live_anchor_placement=false;
    std::source_location where;
    std::uint32_t        built_at = 0;  // where a script built it: an index of Impl::built_places; 0 is none
    std::uint32_t        index = 0;     // display-list node marker; 0 is none
    std::uint32_t        scope = 0;     // its theme scope (Impl::scopes); 0: the runtime's theme
    std::shared_ptr<RegionState> composed;  // a composite component's own children
    // Universal motion (D-93): what its update slot holds — from its `motion`
    // property, its scope's rules, the defaults; `motion_gen` says against
    // which it was resolved — what it drew last (a hash, its nested roots'
    // ranges left out: they move themselves) and its morph under way.
    std::array<std::vector<MotionSpec>, motion_slots.size()> slot_motions;  // candidates, by slot (motion_slots)
    double                                ambient_since = -1;  // its ambient motion's start: when it was first drawn with one
    std::uint32_t                         motion_gen = 0;
    std::uint32_t                         changes = 0;  // its properties written (a count): an update, not a state
    // What it was drawn with last: its subtree's changes and interaction states, its children (which slot a change is).
    std::uint64_t                         drawn_changes = 0, drawn_states = 0;
    bool                                  drawn_held = false;  // at the last drawing, the pointer held a press in it (`default.press`)
    std::vector<NodeId>                   drawn_children;
    // Its morph's own time (a handle's: paused, sought, reversed, slowed): local = at_local + (now − at) × rate.
    struct MotionClock {
        double at = 0, at_local = 0, rate = 1;
        bool   paused = false, held = false;  // held: a handle has it (kept when it rests)
        [[nodiscard]] double local(double now) const noexcept { return paused ? at_local : at_local + (now - at) * rate; }
    };
    MotionClock                           clock;
    bool                                  exiting = false, exit_begun = false;  // removed, leaving by its exit slot's motion
    bool                                  ghost = false;  // no longer drawn (hidden), its last drawing vanishing by its morph
    std::uint64_t                         constraint_epoch = 0;
    std::uint64_t                         drawn_hash = 0;
    double                                changed_at = -1e9;  // when its drawing last changed (runtime seconds)
    bool                                  drawn = false;
    std::shared_ptr<const hanim::visual::Morph>  morph;
    // Its morph comes from nothing (+1: appearing) or goes to nothing (−1: vanishing), else 0: what it draws outside
    // its own drawing on the same timeline (a modal overlay's scrim, B5).
    std::int8_t                           morph_presence = 0;
};

// A change a node asks for, in the order the frame handles them.
enum Dirty : std::uint8_t { dirty_none = 0, dirty_paint = 1, dirty_layout = 2, dirty_semantics = 4, dirty_tree = 8 };

// The last frames' statistics: a fixed ring, so recording a frame allocates
// nothing (and tools read it oldest first).
struct FrameRing {
    static constexpr std::size_t capacity = 240;
    std::array<FrameStats, capacity> items{};
    std::size_t                      head = 0;   // the oldest
    std::size_t                      count = 0;

    void push(const FrameStats& f) noexcept {
        items[(head + count) % capacity] = f;
        if (count < capacity) ++count;
        else head = (head + 1) % capacity;
    }
    [[nodiscard]] bool empty() const noexcept { return count == 0; }
    [[nodiscard]] std::size_t size() const noexcept { return count; }
    [[nodiscard]] const FrameStats& operator[](std::size_t i) const noexcept { return items[(head + i) % capacity]; }
    [[nodiscard]] const FrameStats& back() const noexcept { return (*this)[count - 1]; }
};

// What the person did, kept for their agents (D-472; record.cpp): in order, each numbered, with how far each
// participant has been told.
struct PersonBook {
    struct Deed {
        std::uint64_t number = 0;
        bool          unanswered = false;
        PersonDeed    deed;
    };
    // A press from its pointer's down to its up: what it landed on, said at its release.
    struct Press {
        std::uint64_t down = 0, up = 0;  // the input events' causes (up 0: held still)
        std::string   node;              // by its nearest node with an id
        std::string   built;
        bool          control = false;   // what looks like a control
        bool          refused = false;   // nothing took it
        bool          left = false;      // let go outside it
    };
    struct Still {
        Point  at;
        double since = 0;
        bool   told = false;
    };
    std::deque<Deed>     deeds;
    std::uint64_t        last = 0, forgotten = 0;  // the newest number; up to where no one is told
    std::uint64_t        journal_read = 0;         // the id of the journal's last entry read
    std::optional<Press> press;
    std::optional<Still> still;  // where the pointer stopped
    std::optional<Size>  size;   // the window's, as last seen
    bool                 taken_over = false;
    std::tuple<NodeId, std::size_t, NodeId, std::size_t> selected{};
    std::map<std::string, std::uint64_t, std::less<>>    told;  // a participant → the last number told

    void add(PersonDeed deed, bool unanswered = false);
};

// What `Runtime::frame_pacing` and `slow_frames` answer from: written once a frame shown, of a fixed size, read when asked.
struct FrameWatch {
    static constexpr std::size_t kept = 2400, slowest_kept = 16;
    struct Slow {
        std::uint64_t        number = 0, cause = 0;
        seconds              at{0};
        double               interval_ms = 0, cost_ms = -1, device_ms = -1;
        std::size_t          missed = 0;
        std::array<char, 40> reason{};
        FrameStats           stats;
        [[nodiscard]] double slowness() const noexcept { return std::max(interval_ms, cost_ms); }
    };
    std::array<float, kept>          intervals{};  // milliseconds, a ring
    std::size_t                      next = 0, count = 0;
    std::array<Slow, slowest_kept>   slowest{};
    std::size_t                      slow_count = 0;
    std::uint64_t                    shown = 0, stretches = 0;
    double                           longest_at_start = 0;
    std::size_t                      missed_at_start = 0;
    std::optional<seconds>           last, stretch;  // the frame before; when the stretch it is in began (none: frames were not wanted)
    bool                             told = true;    // the frame run last was shown
    bool                             full = false;   // it asked for the next at the display's own rate

    // Whether frames asked for every `every` seconds are held to each refresh of the display.
    [[nodiscard]] static bool at_full(double every, double refresh) noexcept { return every > 0 && refresh > 0 && every * refresh < 1.1; }
    // A frame is run: after one that showed nothing (nothing in it was to be shown) no interval is measured, and a
    // stretch that asked for no more is over.
    void begin() noexcept;
    // `every`: seconds between the frames asked for as this one is shown (0: none is wanted after it); `refresh`: the display's.
    void push(Slow frame, double every, double refresh) noexcept;
};

struct Runtime::Impl {
    Runtime&                              self;
    RuntimeOptions                        options;
    Theme                                 theme;
    std::unique_ptr<mlibs::text::FontCollection> own_fonts;
    mlibs::text::FontCollection*                 fonts = nullptr;
    std::unique_ptr<mrender::GlyphSource>           motion_glyphs;  // made by the morphs' table (Morphs::glyphs)
    std::mutex                              motion_glyph_mutex;
    mrender::ImageStore                    images;
    hanim::Clock                           clock;
    bool                                   complete_frames = false;
    bool                                   draws_unseen = false;  // nothing left out of a frame for being out of sight
    bool                                   on_device = false;
    PictureReader                          picture_reader;  // the host's own way to a picture (set_picture_reader)
    DrivenLanes                            anims;
    mlibs::layout::Engine                        layout;
    Verbs                                 verbs;
    std::shared_ptr<AgentAccess>           access;
    UiQueue                               queue;
    SlotMap<Node, NodeTag>                nodes;
    std::vector<NodeId>                   by_index;   // node index → handle (0 unused)
    std::vector<std::uint32_t>            free_indices;
    std::vector<NodeId>                   by_layout;  // layout node → node
    NodeId                                root;
    std::vector<std::pair<std::string, NodeId>> mounted;  // slot → node
    std::map<std::string, Insets, std::less<>>  slot_insets;  // set_slot_insets
    CornerRadii                                 window_corners{};  // set_window_corners
    // The window within what its frame keeps round it (a shadow): where overlays are, and what a scrim darkens.
    [[nodiscard]] Rect inside_frame() const {
        const Insets kept = self.slot_insets("main");
        const float over = std::min(kept.left, kept.top);  // (the rest at the top is the title bar's, which an overlay may cover)
        return {kept.left, over, std::max(0.0f, size.width - kept.horizontal()), std::max(0.0f, size.height - over - kept.bottom)};
    }
    // Outlets (Services::outlet): by name, what a slot region shows; the
    // views mounted under a name, kept to move between the top level and an
    // outlet as regions that claim the name come and go.
    std::map<std::string, Signal<std::optional<Element>>, std::less<>> outlets;
    std::map<std::string, Element, std::less<>>                       mounted_views;
    std::set<std::string, std::less<>>                                in_outlet;
    // Moves views between the top level and the outlets that claim them.
    void reconcile_outlets();
    mrender::DisplayList                   list;
    std::unordered_map<std::string, NodeId> path_index;
    bool                                  paths_dirty = true;
    // Something takes gamepad input (a component that says so, a `gamepad_*` handler): once true, it stays.
    bool                                  gamepads_wanted = false;
    void note_gamepads(const ComponentType& type, const std::vector<std::pair<std::string, Handler>>& handlers) {
        if (gamepads_wanted) return;
        gamepads_wanted = type.gamepads || std::ranges::any_of(handlers, [](const auto& handler) { return handler.first.starts_with("gamepad_"); });
    }

    std::uint8_t                          dirty = dirty_paint | dirty_layout | dirty_semantics | dirty_tree;
    bool                                  frame_requested = true;  // one more after this one, whatever changed
    bool                                  fonts_wanted = false;  // Runtime::want_fonts, until the host takes it
    std::uint64_t                         constraint_epoch = 0;
    std::vector<NodeId>                   constraint_boundaries;
    std::vector<std::weak_ptr<RegionState>> dirty_regions;
    std::vector<NodeId>                   animating;  // nodes with moving channels
    std::vector<NodeId>                   removing;   // nodes playing their exit transition (S-4)
    std::vector<NodeId>                   fresh;      // created since the last frame ended
    std::vector<NodeId>                   overlays;   // overlay nodes, bottom to top
    std::vector<NodeId>                   watchers;   // nodes whose type has laid_out()
    std::vector<NodeId>                   watching;   // the bounds stage's copy of them (kept: no allocation a frame)
    // Who asked for what goes on: a participant other than the person (its actions, and the timers they leave).
    struct Asker {
        Actor                               actor;
        std::shared_ptr<const AgentSession> session;
    };
    // A modal overlay, whose focus it took — the person's (none), or that of the participant who opened it — and where
    // that focus was.
    struct Trapped {
        NodeId                       modal;
        NodeId                       before;
        std::shared_ptr<const Asker> whose;
        NodeId                       persons_before = {};  // where the person was, who moved into another's with a key
    };
    std::vector<Trapped> modal_focus;
    // The participant who last did what may have opened one (an action, a press or a key of its own); none: the person.
    std::shared_ptr<const Asker> modal_asker;
    std::map<std::string, std::unique_ptr<Model>, std::less<>> models;  // a modal overlay, and the focus before it opened
    Size                                  size;
    float                                 scale = 1;
    bool                                  reduce_motion = false;
    bool                                  dark_preferred = false;
    std::function<Theme(bool)>            theme_by_preference;  // the theme follows the preference by it
    bool                                  reduce_transparency = false;
    bool                                  agent_players = false;
    std::vector<meng::agent::Subject*>   subjects;  // beside the interface, for agents (Services::add_subject)
    Runtime::KernelBooks                 kernel_books{std::make_shared<meng::agent::Facts>(), std::make_shared<meng::agent::Changes>(),
                                                      std::make_shared<meng::agent::Claims>(), nullptr, nullptr, std::make_shared<meng::agent::Annotations>(), nullptr, nullptr, std::make_shared<meng::agent::Presence>(), std::make_shared<meng::agent::Acts>()};
    struct ShownPicture {
        std::uint32_t                                                 handle = 0;
        std::function<std::optional<mrender::raster::ImageView>()>    pixels;   // or
        std::function<std::optional<mlibs::rhi::Texture>()>           texture;  // on the host's device
    };
    std::vector<ShownPicture>             pictures;  // drawn elsewhere, shown here (Services::add_picture)
    std::uint32_t                         next_picture = 1;
    mlibs::rhi::Device*                   device = nullptr;  // the host's, where it draws on one (Runtime::set_device)

    // input (D-419): each participant has a pointer and a focus of its own. The system's devices' — the person at the
    // machine, or who drives them — are always there, with the system's input method, cursor shape and tooltips; another
    // participant's, its virtual devices', appear with its first input. `dispatching` is the one whose event is being
    // delivered; outside a dispatch, the system's.
    // The text selection: where it began and where it reaches (a node, a byte offset in its text), and each node's part
    // of it, in document order.
    struct TextSelection {
        NodeId      anchor_node, focus_node;
        std::size_t anchor = 0, focus = 0;
        bool        dragging = false;
    };
    struct ParticipantInput {
        Actor         actor{"person", "user", {}};  // whose input it last took (the system's: the person, or who drives it)
        Point         pointer;
        bool          pointer_inside = false;  // the pointer in the window
        Modifiers     mods;                    // as its last event had them
        NodeId        capture, pressed;
        NodeId        file_over;  // what files dragged from the system are over now
        NodeId        locked;     // the node the pointer is kept to
        bool          held = false;  // a pointer is held
        std::optional<Point> shift;  // a press on what a change has not shown yet: from where it is seen to where it is
        std::uint64_t press = 0;     // the press under way, or the last one (pointer_gesture)
        Point         pressed_at;    // where the press began: moved further than a click's slop, it was a drag
        std::uint64_t long_press = 0;  // the timer by which a touch held still asks for a context menu
        // Each finger's press is its own: the one whose event came last is in the fields above, the others held are here.
        struct Finger {
            std::uint32_t pointer = 0;
            NodeId        capture, pressed;
            std::uint64_t press = 0;
            Point         pressed_at;
        };
        std::uint32_t       finger = 0;  // whose the fields above are
        std::vector<Finger> fingers;
        std::vector<NodeId> hover_chain;  // the hovered node and its ancestors
        std::vector<NodeId> hover_room;   // where a move's chain is made: most moves stay over what they were over
        NodeId        focus;
        std::vector<NodeId> before_focus;  // what the keyboard was at before it, nearest first: where it goes on from once that is gone
        bool          focus_visible = false;
        Key           swallowed = Key::unknown;  // the key that only moved into another's dialog: nothing until it is up
        TextSelection selection;
        std::vector<std::pair<NodeId, std::pair<std::size_t, std::size_t>>> selected;
        NodeId        typed;  // the node it last typed into, and when
        double        typed_at = -1e9;
        std::optional<Rect> text_input;  // where its caret is, in `text_input_node` (the input method's: the system's)
        NodeId        text_input_node;
        // Another participant's than the system's: the session its input came in (ended, it is gone), and when it last
        // gave input (idle for `participant_idle`, it is gone).
        std::shared_ptr<const AgentSession> session;
        double        last_input = 0;
        // What the book of presence was last told of it (publish_presence), so that only a change is written.
        struct Written {
            NodeId       under, focus;
            Point        place;
            std::uint8_t doing = 0;  // 0 nothing, 1 press, 2 drag
        } written;
    };
    static constexpr double participant_idle = 60;  // seconds without input before another participant's is let go
    ParticipantInput     system_input;
    std::vector<std::unique_ptr<ParticipantInput>> others;  // the other participants', in the order they came
    ParticipantInput*    dispatching = &system_input;
    std::uint64_t        idle_timer = 0;  // while there are others: the next time one of them could be idle
    // The participant whose input an event is: the system's where it is the person's or its devices' (input_from);
    // else the actor's own virtual devices' — none while it has given no input (`arrive`).
    [[nodiscard]] ParticipantInput* participant(const Actor* actor);
    // Whose focus moves (D-419): the one whose input is being delivered; outside input, the asker's — an agent's action,
    // or a timer it left — and the person's otherwise. Another participant is here from its first focus on.
    bool                         delivering = false;  // an input event is being delivered
    std::shared_ptr<const Asker> timer_asker;         // who left the timer running now
    [[nodiscard]] const Actor* asker() const;         // none: the person, or the application itself
    [[nodiscard]] std::shared_ptr<const Asker> asked_by() const;
    [[nodiscard]] ParticipantInput* focus_owner(bool arrives);  // none: one not here yet, and not to arrive
    void as_owner(ParticipantInput& who, mlibs::memory::FunctionRef<void()> run);  // focus and its like are theirs while it runs
    void note_opener();  // what was just done may open a modal: whose focus it takes
    ParticipantInput& arrive(const Actor& actor, std::shared_ptr<const AgentSession> session);
    void expire_participants();                  // the ended and the idle let go
    void depart(ParticipantInput& participant);  // what it presses or drags cancelled, its hover and focus left
    void watch_idle();
    void as_participant(ParticipantInput& who, mlibs::memory::FunctionRef<void()> run);  // as its own input would be handled
    void unpress();                            // the dispatching participant's press let go
    [[nodiscard]] NodeId keyed_to() const;     // where its keys and text go
    // The dialog in front that another participant opened, while the person's focus is still behind it (D-419).
    [[nodiscard]] NodeId anothers_dialog() const;
    // Their keys do not answer it unasked, nor press what is behind it: whether the event was kept for that.
    [[nodiscard]] bool before_anothers_dialog(const InputEvent& e);
    void enter_dialog(NodeId modal);  // the focus moved into it: to its first control that takes nothing back
    void blur_everywhere(NodeId id);           // whoever focuses it (disabled)
    [[nodiscard]] bool moves_anothers(NodeId id) const;  // scrolling to it would move what another holds
    [[nodiscard]] Value heard(Value args) const;  // a handler's arguments: `virtual` where the devices are
    // What the participants together do to a node (NodeState is their union).
    [[nodiscard]] bool others_hover(NodeId id, const ParticipantInput& but) const;
    [[nodiscard]] bool others_press(NodeId id, const ParticipantInput& but) const;
    [[nodiscard]] bool others_focus(NodeId id, const ParticipantInput& but) const;
    [[nodiscard]] const ParticipantInput* pressing(NodeId id) const;  // who holds a press in it, the system's first
    [[nodiscard]] bool captured(NodeId id) const;                     // a drag of anyone's is in it
    // The kernel's book of presence (meng.agent:presence) is told where each participant is, the one place: once a
    // frame, what changed, while anyone reads it.
    void publish_presence();
    void publish(ParticipantInput& participant);
    std::uint64_t        presses = 0;  // pointer presses so far, everyone's (pointer_gesture)
    bool                 taken_over = false;  // the person has taken over from every agent (S-14)
    std::vector<AgentNote> agent_notes;      // one an actor (Runtime::note), oldest first
    meng::agent::Claims   held_claims;      // D-160: who holds which part while designing it — the agent kernel's book, on this runtime's clock
    // The web pages open (D-141), by the host's number: whom to tell of a change (gone once closed).
    std::map<std::uint64_t, std::function<void(const WebPage&)>> web_pages;
    // One control, one participant at a time (D-419, S-14). A participant holds the control its press or drag is in
    // while it presses, and the one it typed into within the last second. The control is the nearest node at or around
    // the pressed one that takes input (the root, never): a button, not its label; a canvas that took the pointer, not
    // the box inside it. What another does at that control, inside it, or — pointer and wheel, which move what is
    // inside, and actions — around it, waits (`conflict`); the person's input takes over what an agent holds.
    struct Hold {
        ParticipantInput* by = nullptr;
        NodeId            control;
        std::string_view  doing;
        double            retry_after = 0;
    };
    [[nodiscard]] bool takes_input(NodeId id) const;
    [[nodiscard]] NodeId control_of(NodeId id) const;
    [[nodiscard]] bool shown_whole(NodeId id) const;  // it and everything it is in
    // A hold of someone else than `asker` that `target` meets: itself, around it, or (`around`) inside it.
    [[nodiscard]] std::optional<Hold> held_against(NodeId target, const Actor& asker, bool around, std::string_view item = {}) const;
    // Whether an event of the dispatching participant's may reach `node` (bubbling stops at another's hold).
    [[nodiscard]] bool blocked(NodeId node, bool pointer) const;
    // Before the dispatching participant's input takes effect on `target`: a person takes over an agent's hold;
    // another's otherwise refuses it (told, journalled). Whether it goes on.
    [[nodiscard]] bool contest(NodeId target, bool around);
    // `person` takes what `holder` holds: its gesture cancelled, so that what it changed is put back, and it is told.
    void take_over_from(ParticipantInput& holder, const Actor& person);
    void notice(InputNotice notice);
    std::deque<InputNotice> notices;  // the latest few, until asked for
    // While the person has taken over (S-14): an agent's (or any remote)
    // change refused, `conflict` without retry_after; reading stays open.
    [[nodiscard]] std::optional<Envelope> held_by_person(const Invocation& call, Effect effect, std::string_view what) const;
    // An agent's change to a node another holds (D-160): refused, `conflict`, with the claim.
    [[nodiscard]] std::optional<Envelope> held_by_claim(const Invocation& call, Effect effect, std::string_view path, std::string_view what) const;
    // What another keeps a change from: it is being operated (a press, a drag, typing — of one item, that item, where
    // its component says which are held), the person has taken over, or another agent has claimed it (S-14, D-419,
    // D-160). For a node, and for an item of `id` (`item` its key).
    [[nodiscard]] std::optional<Envelope> kept_from(NodeId id, std::string_view item, Effect effect, const Invocation& call, std::string_view what) const;
    [[nodiscard]] static bool same_participant(const Actor& a, const Actor& b);  // by kind and name
    // Another than `asker` with a press inside `node`, whose place scrolling it would move under their hand.
    [[nodiscard]] const ParticipantInput* pressing_inside(NodeId node, const Actor& asker) const;
    // Why an agent may not scroll `from` or anything around it now: someone else drags something it holds (S-14).
    [[nodiscard]] std::optional<Envelope> kept_in_place(NodeId from, const Invocation& call, std::string_view what) const;
    // A node gone (or going): nothing any participant focuses, captures, presses or hovers points at it.
    void forget(NodeId id);
    void take_up(std::uint32_t pointer);
    void let_go();
    void unfocus(NodeId id);
    [[nodiscard]] bool leaving(NodeId id) const;  // it, or something around it, is being removed
    void                       select(NodeId anchor_node, std::size_t anchor, NodeId focus_node, std::size_t focus);
    void                       clear_selection();
    [[nodiscard]] std::optional<std::size_t> text_offset_at(NodeId node, Point window) const;
    std::vector<NodeId>  pointer_watchers;            // drawn again as the system's pointer moves
    std::string          clipboard;
    std::function<std::string()>            clipboard_read;
    std::function<void(std::string_view)>   clipboard_write;
    std::function<bool(std::string_view)>   url_opener;
    bool                                    url_relative = false;  // the host resolves an address without a scheme
    std::function<bool(bool)>               pointer_lock;  // the host's (Runtime::set_pointer_lock)
    void unlock();
    Runtime::NativeSurfaces                 native_surfaces;
    std::vector<std::string>                opened;
    std::function<bool(const Runtime::OfferedFile&)> file_offer;
    std::deque<Runtime::OfferedFile>        offered_files;
    std::function<std::expected<std::string, ViewFailure>(Rect)> svg_capture;
    std::function<std::expected<std::vector<std::uint8_t>, ViewFailure>(Rect)> png_capture;
    std::function<std::expected<Value, ViewFailure>(const Value&)> source_reloader;
    // The person's own agent (Runtime::link_agent): the host's way to link, what it last heard.
    Runtime::AgentLinker                    agent_linker;
    AgentLink                               agent_link;
    Signal<Value>                           agent_link_value{Value{}.set("state", "unavailable")};
    std::uint64_t                           agent_link_revision = 0;
    std::vector<NodeId>                     action_followers;  // Services::follow_actions
    std::vector<NodeId>                     presence_followers;  // Services::follow_presence
    std::uint64_t                           presence_drawn = 0;  // the book's revision they were last drawn for
    std::string                             pointed_out;       // Services::point_out
    NodeId                                  pointed_by;
    std::map<std::string, std::vector<std::string>, std::less<>> checks_kept;  // Runtime::keep_checks

    std::uint64_t        semantic_revision = 1;
    std::uint64_t        semantic_content_revision = 1;  // the same, not for where nodes are (Runtime::semantic_content_revision)
    std::uint64_t        next_token = 1;
    struct RuntimeHandler {
        std::uint64_t token;
        NodeId        node;
        std::string   event;
        Handler       fn;
    };
    std::vector<RuntimeHandler> runtime_handlers;
    struct Timer {
        seconds               due;
        std::uint64_t         token;
        std::function<void()> fn;
        bool                  ambient = false;  // goes on by itself: no work a run waits for
        std::shared_ptr<const Asker> asker;    // who left it (none: the person, or the application itself)
    };
    std::vector<Timer>          timers;
    // The nodes an ambient motion moved in the last paint (a breath), and the ambient timer that draws them again:
    // hosts wake for it, a settle does not wait for it (spec M-7).
    std::vector<NodeId>         breathing;
    std::uint64_t               breath_timer = 0;
    std::vector<ActionEntry>    journal;
    // The interaction recorder (D-148): its level, what it keeps (a ring of
    // `record_capacity`), the input events numbered, the one being dispatched.
    // Live Design's presentation: until when, and its recipes by slot (update, enter, exit).
    double                      design_until = -1;
    bool                        design_changes = false;  // its changes spring at its pace too (present_design's)
    std::vector<std::string>    design_apart;            // slots whose views keep their own motion (set_slot_presented)
    std::array<MotionSpec, 3>   design_slots;
    MotionSpec                  design_grow;  // what a design step adds that holds others: it grows (W14 step 4)
    Runtime::DesignPresentation design_presentation;
    // Places a design changed and not yet shown (omui.view:unshown; showing.cpp).
    struct HeldPlace {
        NodeId      node;
        Rect        was;  // where it was on screen before the change
        std::string who, words;
        ChangeKind  kind = ChangeKind::looks;
        Rect        drawn = was;  // where it is in the picture now (collect_presentation)
        double      made = 0;     // when it was changed
    };
    std::optional<Runtime::Followed>                      following, held_by;  // whose change; whose is held
    bool                                                  hold_armed = false, holding = false;  // a change followed: the next frame's
    Unshown                                               unshown;
    std::deque<Runtime::ShownPlace>                       shown_places;  // not asked for yet (take_shown_places)
    std::optional<Runtime::OnePlace>                      changed_one;  // the last design change, where it is of one place
    std::map<std::string, HeldPlace, std::less<>>         held_places;  // by path: waiting, or playing
    struct NamedPlace {
        Runtime::Followed by;
        std::string       words;
        std::uint32_t     step = 0;
    };
    std::map<std::string, NamedPlace, std::less<>>        named_places;  // by path
    std::vector<std::pair<NodeId, Rect>>                  screens_before;  // by node index, before the change
    std::vector<NodeId>                                   started;         // the morphs this pass started
    mrender::DisplayList                                  complete;        // the drawing without what is held
    std::pair<std::size_t, std::size_t>                   complete_history{};  // … and its history's range
    // The picture held still (still.cpp): what stands live over it, what is left out of it.
    struct Still {
        NodeId                              owner;          // gone, the picture is let go
        struct Named {
            std::string name;  // a node's path, or its end
            NodeId      node;
        };
        std::vector<Named>                  live, hidden;
        seconds                             asked{0};
        bool                                held = false;   // the picture taken
        bool                                shown = false;  // `list` is the picture with what is live over it, `under` the application's
        mrender::DisplayList                picture, under;
        Affine                              view{};         // the picture's place in the window
        std::pair<std::size_t, std::size_t> history{};      // of `under`
        std::vector<StillPlace>             places;
    };
    std::unique_ptr<Still> still;
    [[nodiscard]] const mrender::DisplayList& live_list() const noexcept;  // what the application draws, shown or not
    void show_still();                                      // a frame's end: the picture in the drawing's place
    void leave_still();                                     // … and out of it, before the next is drawn
    void find_named();                                      // the nodes named, where one was made again
    [[nodiscard]] bool named_in(NodeId id, const std::vector<Still::Named>& names) const;
    void copy(const mrender::DisplayList& from, mrender::DisplayList& into, bool live) const;
    void advance_showing();                                 // each frame: what is needed, what starts
    [[nodiscard]] std::vector<double> one_after_another(const ShowNow& show) const;  // seconds after the first, by place
    void show_together();                                   // which places would lie over each other apart
    void release_due(double t);                             // what starts at `t` moves from then
    void find_drawn();                                      // where each held place is in the picture
    [[nodiscard]] std::optional<Point> press_shift(Point window) const;  // to the newest place of what is drawn there
    void need_at(Point window, Need how);                   // the deepest waiting place there
    [[nodiscard]] std::optional<NodeId> held_at(Point window) const;  // the element drawn there, not the newest
    std::function<void(bool)>   around;  // around_frames
    RecordLevel                 record_level = RecordLevel::errors;
    std::deque<InteractionRecord> recorded;
    std::size_t                 record_capacity = 4096;
    std::uint64_t               causes = 0, cause = 0;
    void record(RecordLevel least, std::string_view kind, NodeId node, std::string text, std::optional<Point> position = std::nullopt);
    void record_input(const InputEvent& event);
    // The person's deeds (PersonBook): an input event of theirs, before it is dispatched; what was recorded of the
    // press under way; what came of the events before now; where the pointer has stayed put.
    PersonBook                  person_book;
    void person_input(const InputEvent& event);
    void person_record(std::string_view kind, NodeId node, std::string_view text);
    void person_observe();
    void person_rested();
    void person_pressed(NodeId node);
    void person_released(const std::vector<const ActionEntry*>& did);
    [[nodiscard]] PersonDeed person_act(const ActionEntry& entry);
    [[nodiscard]] NodeId     with_id(NodeId node) const;  // the nearest of it and its ancestors with an id of its own
    // Every frame at full: its shown time and its input (input_scenario), the last 2^20.
    struct RecordedFrame {
        double                  at = 0;
        std::vector<InputEvent> events;
    };
    std::deque<RecordedFrame>   input_log;
    // Where scripts built nodes (`file:line:column`), each written once; a
    // node holds its index (0: none).
    std::vector<std::string>                       built_places{std::string()};
    std::unordered_map<std::string, std::uint32_t> built_index;
    [[nodiscard]] std::uint32_t intern_built_at(const std::string& place) {
        if (place.empty()) return 0;
        const auto [it, added] = built_index.try_emplace(place, static_cast<std::uint32_t>(built_places.size()));
        if (added) built_places.push_back(place);
        return it->second;
    }
    int                         previews = 0;        // begin_preview depth: journal off, motion off
    MotionLevel                 preview_motion = MotionLevel::full;  // the level a preview put aside
    // An action journaled (its id the next one, journal_next): its followers told.
    void journal_add(std::string path, std::string_view action, const Invocation& call, int exit_code);
    [[nodiscard]] std::uint64_t journal_next() const noexcept { return journal.empty() ? 1 : journal.back().id + 1; }
    void actions_changed();
    FrameStats                  stats;
    FrameRing                   history;
    ShownFrames                 shown;     // the frames the host showed (frame_shown)
    FrameWatch                  watch;     // … how evenly, and the slowest
    std::string                 renderer;  // who draws them, as the host says
    // Who gives the input being handled when it is not the person at the
    // machine (set_input_actor): what it does is theirs, and decided as
    // their requests over the bus are (S-10, S-11).
    std::optional<Actor>        input_actor;
    std::optional<Invocation>   input_call;
    InputFrom                   input_from = InputFrom::virtual_devices;
    std::optional<double>       person_input_at;  // when the person's own devices last said anything (now())
    std::shared_ptr<const AgentSession> input_session;
    InvocationContext         invocation_context;
    [[nodiscard]] const Invocation& attributed(const Invocation& call, Invocation& copy, std::string_view operation = "act") const {
        const Invocation* parent = invocation_context.current() ? invocation_context.current() : input_call ? &*input_call : nullptr;
        return bind_invocation(call, copy, access, parent, operation);
    }
    // When the last drawn frames were drawn (real time), a ring: the frame
    // rate, up to 512 a second, with no allocation per frame.
    std::array<std::chrono::steady_clock::time_point, 512> drawn{};
    std::size_t                                           drawn_next = 0;
    // Frame demand (D-70): the components' leases, the last input that
    // moves something, and what the last frame found.
    std::vector<std::pair<std::uint64_t, FrameDemand>>    leases;
    std::uint64_t                                         next_lease = 1;
    seconds                                               input_until{-1};  // on the runtime's clock: a virtual one is deterministic
    FrameDemand                                           demand;
    double                                                display_hz = 0;
    std::shared_ptr<const int>                            life = std::make_shared<const int>(0);  // leases see it expire
    // A style's effects by window, type or role (D-69), and the cross-fade
    // from the frame before a change.
    std::vector<EffectRule>                               effect_rules;
    std::optional<mrender::DisplayList>                    fading;
    seconds                                               fade_start{0}, fade_length{0};
    std::optional<Rect>                                   fade_clip;  // a scope's cross-fade: its area only
    // Theme scopes (Runtime::set_scope): [0] is unused (the runtime's own
    // theme and rules); a removed scope keeps its slot, nameless.
    struct Scope {
        std::string             name;
        Theme                   theme;
        std::vector<EffectRule> rules;
        Theme                   opaque;  // its theme with less transparency asked for (see opaque_theme)
        std::function<Theme(bool)> by_preference;  // its theme follows the person's preference by it
    };
    // Components' own motions said in a paint (Services::moving): this paint's, and the nodes flagged by the last.
    std::vector<NodeId> moving_said, moving_flagged;
    Theme opaque_theme;  // the theme, every translucent surface made solid (as it looks over the background): reduced transparency
    void make_opaque();  // after the theme, a scope's or the setting changes
    std::vector<Scope> scopes = std::vector<Scope>(1);
    // The theme Services::theme() answers with: the scope of the node whose
    // hook is running (ThemeUse), else the runtime's.
    mutable const Theme* current_theme = nullptr;
    struct ThemeUse {
        const Theme*& slot;
        const Theme*  saved;
        ThemeUse(const Theme*& s, const Theme* t) noexcept : slot(s), saved(s) { slot = t; }
        ~ThemeUse() { slot = saved; }
        ThemeUse(const ThemeUse&) = delete;
        ThemeUse& operator=(const ThemeUse&) = delete;
    };
    [[nodiscard]] const Theme& theme_of(NodeId id) const;
    [[nodiscard]] const std::vector<EffectRule>& rules_of(NodeId id) const;
    // Around a node's hooks: what it asks the services for is its scope's theme.
    [[nodiscard]] ThemeUse use_theme(NodeId id) const { return ThemeUse(current_theme, &theme_of(id)); }
    [[nodiscard]] std::uint32_t scope_named(std::string_view name) const noexcept;
    // The node joins the scope its theme_scope property names (or its
    // parent's), and its subtree with it; a node whose scope changed — or all
    // of `restyle_scope`'s — is styled again.
    void rescope(NodeId id, std::uint32_t inherited, std::uint32_t restyle_scope = 0);
    void restyle(NodeId id);
    [[nodiscard]] bool scope_root(NodeId id) const;
    // The frame as a pipeline of stage plugins (stages.cpp, D-66).
    mlibs::pipeline::Registry                 registry;
    std::optional<mlibs::pipeline::Pipeline>  frames;
    mlibs::pipeline::Resources                resources;
    FrameTree                          tree_token;
    FrameLayout                        layout_token;
    FrameBounds                        bounds_token;
    std::uint8_t                       todo = 0;           // what the bounds stage found dirty
    bool                               dirty_taken = false;  // a bounds stage took `dirty` this frame
    bool                               bounds_ran = false;
    bool                               repainted = false;
    bool                               placed = true;      // the pipeline computes bounds (H1 and up)
    void register_stages();
    void build_pipeline();
    std::vector<std::pair<NodeId, seconds>> flashes;  // debug: nodes that changed, and when
    // Universal motion (motion.cpp): the last frame's drawing, after its
    // morphs (what a change moves from), and who drew each marker in it; a
    // scratch list the morphs are drawn into; what invalidates the nodes'
    // resolved slots; the nodes with a morph under way.
    mrender::DisplayList                         previous_list, morph_scratch;
    // The morphs this program has (`morphs_slot`; a terminal's: none, and a change shows at once): read when a frame's
    // motion runs. A node has a morph only where they are.
    const Morphs*                                morphs = nullptr;
    // The projection is a presentation result. Automatic state morphs retain
    // the unprojected source, so a published offset cannot be animated twice.
    mrender::DisplayList                         presentation_source;
    bool                                        presentation_source_valid=false;
    std::pair<std::size_t,std::size_t>            presentation_source_history{};
    std::uint64_t                               next_presentation_token=1;
    bool                                       presentation_used=false;
    std::vector<NodeId>                         presentation_owners;
    void project_presentation();
    [[nodiscard]] std::optional<Rect> projected_target_bounds(NodeId) const;
    // An item a component states inside its node, at its place in the layout: where it is in the window, as the node itself
    // is stated (on a canvas looked at from afar, moved by a transform).
    void place_item(NodeId holder, spec::SemanticNode& item) const;
    [[nodiscard]] std::optional<Affine> projected_target_world(NodeId) const;
    struct ProjectionRange {
        std::uint32_t marker=0;
        std::size_t begin=0,end=0,depth=0;
        Affine delta;
        bool frame=false;
        std::size_t image_count=0;
    };
    std::vector<ProjectionRange> projection_ranges;
    std::vector<std::pair<std::uint32_t,std::size_t>> projection_nodes;
    std::vector<Affine> projection_transforms;
    std::vector<std::size_t> projection_for_node;
    // Theme history keeps renderer node markers (pixel ownership), but is not
    // a second current tree. Half-open ranges exclude it from motion identity
    // indexing, including the previous frame used for retargeting and exits.
    std::pair<std::size_t, std::size_t>          history_range{}, previous_history_range{}, emitted_history_range{};
    std::vector<NodeId>                         drawn_by;
    std::uint32_t                               motion_gen = 1;
    std::vector<NodeId>                         morphing;
    MotionLevel                                 motion_level = MotionLevel::full;
    std::string                                 motion_choice;   // the person's, among what a slot offers (Runtime::set_motion_choice)
    std::string                                 route;           // Runtime::set_route
    std::uint64_t                               route_revision = 0;
    // Performance tiers (D-94): the adaptation now, and the frame-budget governor (mlibs.pipeline's, general:
    // here its ladders are motion — full, reduced, off — then effects, a tier at a time).
    Adaptation                                  adaptation;
    bool                                        governing = false;
    mlibs::pipeline::Governor                   governor{{"motion", 2}, {"effects", 4}};
    void govern(double ms);
    [[nodiscard]] MotionLevel motion_now() const noexcept {
        return static_cast<MotionLevel>(std::max(static_cast<int>(motion_level), static_cast<int>(adaptation.motion)));
    }
    [[nodiscard]] mlibs::pipeline::Tier effects_now() const noexcept { return std::min(adaptation.tier, adaptation.effects); }
    std::vector<std::pair<std::size_t, std::size_t>> marker_ranges;  // this frame's, by marker
    std::vector<std::uint8_t>                   marker_flags;   // 1: a root, 2: moves by itself
    std::vector<std::size_t>                    marker_wrapper; // its wrapper's PushLayer in `list` this frame (npos: none)
    std::vector<std::size_t>                    marker_stack;
    struct PresentationClip {
        int parent = -1;
        Affine world;
        std::optional<Affine> inverse;
        Rect bounds;
        std::optional<mrender::PushClipRect> rect;
        std::optional<mrender::PushClipPath> path;
    };
    std::uint64_t presentation_epoch = 0;
    std::vector<PresentationClip> presentation_clips;
    std::size_t presentation_clip_count = 0;
    std::vector<Affine> presentation_transforms;
    std::vector<int> presentation_clip_stack;
    std::vector<float> presentation_opacity;
    mutable std::vector<mrender::raster::Verb> presentation_path_verbs;
    mutable mrender::raster::Polygons presentation_path_polygons;
    mutable mrender::raster::Rasterizer presentation_path_rasterizer;
    mutable mrender::raster::Coverage presentation_path_coverage;
    void collect_presentation();
    [[nodiscard]] bool presentation_contains(const Node& node, Point window) const;
    // The frame's motion stage: the morphs' pass where they are installed, then the presentation projected.
    void run_motion();
    void move_by_morphs();  // reached through Morphs::move only
    [[nodiscard]] bool motions_moving() const;
    [[nodiscard]] bool motion_moving(NodeId id) const;
    // A slot's motion (0 update, 1 enter, 2 exit), when it holds one: none where no morphs are installed.
    // What a slot holds now: of its candidates, the person's choice, else the first that fits the device; a slot
    // holding nothing of its own (state, reorder, replace) falls back to the update slot's when `fallback`.
    [[nodiscard]] const MotionSpec* slot_motion(NodeId id, std::size_t slot, bool fallback = true);
    [[nodiscard]] const MotionSpec* select_motion(NodeId id, std::size_t slot, bool fallback);  // through Morphs::select
    // Whether a design edit's presentation moves the node: not where its top-level slot keeps its own motion.
    [[nodiscard]] bool presented(NodeId id);
    [[nodiscard]] const MotionSpec* update_motion(NodeId id) { return slot_motion(id, 0); }
    // Whether a change of its drawing is moved at all (any slot but enter and exit holds a morph).
    [[nodiscard]] bool moves_on_change(NodeId id) {
        return slot_motion(id, 0) || slot_motion(id, 3, false) || slot_motion(id, 4, false) || slot_motion(id, 5, false);
    }
    // Whether the node says of itself that what it draws shows at once (`motion: "none"`): it does inside whatever moves
    // around it, too — a picture of a design is never between two.
    [[nodiscard]] bool shows_at_once(NodeId id) {
        if (update_motion(id)) return false;
        const Node& node = at(id);
        return !node.slot_motions[0].empty() && node.slot_motions[0].front().kind == MotionSpec::Kind::none && node.props.contains("motion");
    }
    void emit_motion_range(std::size_t begin, std::size_t end, mrender::DisplayList& out, double t);
    seconds                     last_slow_log{-1e9};  // slow frames are logged at most once a second

    explicit Impl(Runtime& r) : self(r) {}

    Node&       at(NodeId id) { return *nodes.get(id); }
    const Node& at(NodeId id) const { return *nodes.get(id); }
    bool        alive(NodeId id) const { return nodes.contains(id); }
    // The time the application sees: the host's, or the host's mapped by
    // the time controls (paused, slowed, stepped, sought) once a tool uses them.
    struct TimeControl {
        bool                   controlled = false;
        bool                   paused = false;
        double                 rate = 1;
        seconds                host_last{0};
        seconds                shown{0};
        seconds                step{0};
        std::optional<seconds> seek;
    };
    TimeControl time_control;
    seconds     now() const { return time_control.controlled ? time_control.shown : clock.now(); }
    void        take_time_control();
    void        apply_time_control();
    void        retime();  // every live channel re-evaluated at now()
    void        tell_retimed();  // components that animate on their own: the time moved, paused or went on
    // Something changed. The frame under way shows it where its bounds stage is still to come; what is left after it
    // (painting asked) is what the next frame is wanted for (`Runtime::frame`).
    void        touch(std::uint8_t what) {
        dirty |= what;
        if (what & (dirty_semantics | dirty_tree)) ++semantic_revision, ++semantic_content_revision;
    }

    // tree (tree.cpp)
    NodeId create(Element& e, NodeId parent);
    // A pixel effect as a property or a rule writes it ({name, params…, duration…}).
    std::optional<Node::PixelEffectState> effect_state(const Value& value, std::string_view where, const Theme* theme = nullptr);
    void apply_rules(NodeId id);
    void   destroy(NodeId id);
    std::vector<ChildSlot> reconcile(NodeId parent, std::vector<ChildSlot> old, std::vector<Element>& elements);
    void   run_region(const std::shared_ptr<RegionState>& region);
    void   destroy_slot(ChildSlot& slot);
    void   enter(NodeId id);
    void   replace_pending(RegionState& region, std::vector<Element> made);
    void   reconcile_region(RegionState& region);
    void   reconcile_regions();
    void   update_from(NodeId id, Element& e);
    void   flatten(NodeId id);
    // Each child's segment of its path; the paths are found again when a segment changed or a child joined or left.
    void   assign_segments(NodeId parent, bool joined_or_left = true);
    void   rebuild_paths();
    void   start_removal(NodeId id);
    [[nodiscard]] bool has_left(NodeId id) const;
    void   finish_removals();

    // properties (props.cpp)
    // Sets a property; when a transition covers it and both ends interpolate,
    // starts (or retargets) the transition instead, and frames apply it.
    void apply(NodeId id, std::string_view name, const Value& value);
    void apply_now(NodeId id, std::string_view name, const Value& value);
    bool animate_prop(NodeId id, std::string_view name, const Value& value);
    void step_props(NodeId id, seconds t, const hanim::Policy& policy);
    void stop_prop(NodeId id, std::string_view name);
    [[nodiscard]] const Transition* transition_for(const Node& n, std::string_view prop) const;
    void set_source(NodeId id, const std::string& name, const Source& source);
    void clear_prop(NodeId id, std::string_view name);
    void sync_style(NodeId id);
    void resolve_visual(NodeId id);
    void animate_field(NodeId id, std::string_view prop, Field field, float target);

    // frames (frame.cpp)
    void   run_timers();
    void   run_animations();
    void   run_layout();
    void   compute_bounds(NodeId id, Point origin, const Affine& parent_target, const Affine& parent_world, std::optional<Point> placed = std::nullopt);
    void   place_overlays();
    [[nodiscard]] bool windows_own(NodeId id) const;  // an overlay of the window's own (Placement::window)
    void   trap_focus();
    [[nodiscard]] bool placed_in(const Node& n) const;  // laid out: displayed as set, and not left out where its row folds
    [[nodiscard]] bool displayed(NodeId id) const;
    [[nodiscard]] NodeId way_to(NodeId left_out) const;
    [[nodiscard]] NodeId topmost_modal() const;
    [[nodiscard]] bool contains(NodeId ancestor, NodeId id) const;
    void   paint();
    // `shown`: what can be seen of the node, in its coordinates (N5: what its drawing cannot reach is left out); nothing
    // when that is not known.
    void   paint_node(NodeId id, std::optional<Rect> shown = std::nullopt);
    void   paint_debug();
    NodeId hit(NodeId id, Point window, std::optional<Rect> clip) const;

    // input (input.cpp)
    void   dispatch(const InputEvent& e);
    void   input_frame(const FrameInput& input);
    void   pointer_event(const PointerEvent& e);
    void   wheel_event(const WheelEvent& e);
    void   key_event(const KeyEvent& e);
    [[nodiscard]] bool key_at(NodeId node, const KeyEvent& e);  // one node's: its component, its handlers, its bindings
    bool   key_to(NodeId from, NodeId within, const KeyEvent& e);  // from a node up to `within`, until one takes it
    // A person asks for a context menu at `window` — each platform's gesture for it (a right
    // button, Control and a click on macOS, a touch held, the menu key or Shift+F10); `source`:
    // mouse, touch or key. The event `context` goes to the first that listens, from `target` up.
    void   context_event(NodeId target, Point window, std::string_view source);
    // To the target, then (bubbling) its ancestors until one handles it; `by`
    // is told which did.
    bool   deliver(NodeId target, const InputEvent& e, Point window, bool bubble, NodeId* by = nullptr);
    void   set_hover(NodeId target);
    void   set_focus(NodeId id, bool keyboard);
    [[nodiscard]] bool is_focusable(NodeId id) const;
    [[nodiscard]] std::vector<NodeId> focus_order() const;
    [[nodiscard]] NodeId focusable_ancestor(NodeId id) const;
    [[nodiscard]] NodeId dismissable() const;
    [[nodiscard]] bool pressable(NodeId id) const;  // a press is something to it: it may be activated
    [[nodiscard]] NodeId activatable_ancestor(NodeId id) const;
    // Styles the glyph commands recorded since `first` by the node's glyph motion.
    void restyle_glyphs(NodeId id, std::size_t first);
    std::vector<std::uint32_t> glyph_movers;  // the display-list markers of this paint's nodes with a glyph motion
    // N5: what a node's drawing can cover (Node::reach), and the subtrees this paint left out because their clipping
    // parent shows none of it — still presented where they are (collect_presentation), nothing of them visible.
    [[nodiscard]] std::optional<Rect> reach_of(NodeId id) const;
    std::vector<NodeId> culled, culled_walk;
    std::uint64_t       paints = 0;  // paints so far: which one left a subtree out (Node::left_out)
    // Left out by that paint, it or what it lies in (N5): not drawn then, yet there all along — neither gone nor come.
    [[nodiscard]] bool left_out_by(NodeId id, std::uint64_t paint) const;
    // A person pressing the node itself (pointer or keyboard) is that
    // person's answer to an external action (spec S-2a); irreversible ones ask.
    [[nodiscard]] std::string own_answer(NodeId id, std::string_view action) const;
    bool   key_binding(NodeId id, const KeyEvent& e);

    // actions and semantics (act.cpp)
    void call_handlers(NodeId id, std::string_view event, const Value& args);
    [[nodiscard]] bool has_handler(NodeId id, std::string_view event) const;
    // What performing did, for the history: its effect, whether it ran,
    // and the inverse its implementation gave.
    struct Outcome {
        Effect               effect = Effect::read;
        bool                 ran = false;
        std::vector<Inverse> undo;
    };
    Envelope perform(NodeId id, std::string_view action, const Invocation& call, bool command, Outcome* out = nullptr);
    void     reveal(NodeId id, bool at_start, std::optional<Rect> part = std::nullopt);  // `part` of it, in its coordinates
    Envelope perform_item(NodeId holder, std::string_view key, std::string_view action, const Invocation& call, Outcome* out = nullptr);
    [[nodiscard]] spec::SemanticNode semantics(NodeId id) const;
    [[nodiscard]] Runtime::SemanticGeometry semantic_geometry(NodeId id) const;

    // history and transactions (history.cpp, S-12, S-13)
    struct UndoStep {
        NodeId               node;   // the node, or the holder of an item
        std::string          path;   // its path, should the node be built again
        std::string          key;    // an item's key; empty: the node's own action
        std::string          action;
        Value                args;
        std::vector<Inverse> inverse;
        std::string          label;
        std::uint64_t        entry = 0;  // the journal's entry it was (Services::undoes)
    };
    struct UndoEntry {
        std::string           label;
        std::vector<UndoStep> steps;  // in the order they were performed
        bool                  barrier = false;
        std::string           path;   // a barrier's node
    };
    struct ScopeHistory {
        NodeId                 scope;
        std::vector<UndoEntry> undo, redo;
    };
    struct Transaction {
        std::string           label;
        std::vector<UndoStep> steps;
        NodeId                scope;
        bool                  mixed = false;  // steps in more than one scope: the window's history takes it
        std::string           unrevertible;   // the first step that gave no inverse
        int                   depth = 1;
    };
    std::vector<ScopeHistory>  histories;
    std::uint64_t             history_moves = 0;  // successful undo/redo traversals, including those called by a control
    std::optional<Transaction> transaction;
    int                        replaying = 0;  // undoing, redoing, rolling back: nothing is recorded
    std::string                last_failure;   // the last frame's failed stage, if it failed
    seconds                    last_failure_said{-1e9};
    // The program's inverses of the action being performed (taken_back_by),
    // and whether one is (outside one, they are not kept).
    std::vector<Inverse>       program_inverse;
    int                        acting = 0;
    std::vector<Actor>         actors;  // who performs the actions under way, innermost last (Runtime::acting)
    [[nodiscard]] bool is_scope(NodeId id) const;
    [[nodiscard]] NodeId scope_of(NodeId id) const;
    [[nodiscard]] const ScopeHistory* find_history(NodeId scope) const;
    ScopeHistory& history_of(NodeId scope);
    void record(NodeId scope, UndoStep step, Effect effect);
    // A slot unmounted: the steps done in it, and the barriers it set, go.
    void forget_history(std::string_view slot);
    Envelope history_action(NodeId scope, bool redo, const Invocation& call);
    // Performs the steps' inverses, last step first; answers the steps that
    // take them back again (each inverse's own inverse, else the step).
    // On a failure, what it already took back is put forward again.
    std::expected<std::vector<UndoStep>, Envelope> take_back(const std::vector<UndoStep>& steps, const Invocation& call);
};

// Pointer position in a node's local coordinates.
[[nodiscard]] inline Point local_point(const Node& n, Point window) {
    if (n.presented_inverse) return n.presented_inverse->apply(window);
    if (auto inv = n.world.inverse()) return inv->apply(window);
    return {window.x - n.bounds.x, window.y - n.bounds.y};
}

// "set_value(max)" → {"set_value", ["max"]}; "next" → {"next", []}.
struct KeyTarget {
    std::string              name;
    std::vector<std::string> args;
};
[[nodiscard]] KeyTarget parse_key_target(std::string_view text);

// A transaction holds only what can be taken back (S-13): the refusal of what cannot.
[[nodiscard]] Envelope not_in_transaction(std::string_view what, Effect effect);

// The property names the runtime itself interprets.
[[nodiscard]] bool is_layout_prop(std::string_view name) noexcept;
[[nodiscard]] bool is_visual_prop(std::string_view name) noexcept;

}  // namespace omui
