// omui.ui.base:parts — what the base components share: colour mixing,
// the keyboard focus ring, and labels that shape their text once. No motion:
// a component draws its state; how a change moves is its slots' (universal
// motion, D-93), the same for every component.
//
// Exported: theme and component packages build on the same parts.
export module omui.ui.base:parts;

import std;
import omui.core;
import omui.view;

export namespace omui::parts {

[[nodiscard]] constexpr Color mix(Color a, Color b, float t) noexcept {
    const float u = 1 - t;
    return {a.r * u + b.r * t, a.g * u + b.g * t, a.b * u + b.b * t, a.a * u + b.a * t};
}

// A node's own id: the last segment of its path.
[[nodiscard]] std::string segment(const Services& services, NodeId node);

// A view box's text ("x y width height"): none unless four numbers, the width and the height above zero.
[[nodiscard]] std::optional<Rect> view_box(std::string_view text) noexcept;
// A view box laid into `into` as a path lays its data: its ratio kept, centred.
[[nodiscard]] mlibs::geom::Affine fitted(const Rect& view_box, const Rect& into) noexcept;
// SVG path data as a path to draw (a path's shape, an icon); none where it does not parse or draws nothing.
[[nodiscard]] std::optional<mrender::Path> shape_of(std::string_view data);

// An icon as a control draws it: one of the style's by its name (Theme::icon), else SVG path data in a 24-unit square,
// parsed once a change.
class Icon {
public:
    // What `text` names here. False: it is neither (a character, a word: its control's to write), or nothing.
    bool set(const Theme& theme, std::string_view text);
    [[nodiscard]] bool drawn() const noexcept { return path_.has_value(); }
    // Into `square`, its ratio kept.
    void paint(PaintContext& ctx, const Rect& square, Color color) const;

private:
    std::string                  of_;
    std::optional<mrender::Path> path_;
    float                        width_ = 0;  // stroked so many units wide; 0: filled
};

// A part's box as the semantic tree states bounds: in the window (the node's own box, then the part in it).
[[nodiscard]] spec::Rect in_window(const Rect& node, const Rect& part) noexcept;
// Bounds as a popup answers them for one of its parts (`get_prop("at:…")`): four numbers, of a box in the window.
[[nodiscard]] Value bounds_value(const Rect& box);
// … and read back into the semantic tree: none where the answer is not four numbers.
[[nodiscard]] std::optional<spec::Rect> stated_bounds(const Value& answered);

// A press a component takes: a touch or a pen, or the mouse's left button.
[[nodiscard]] bool primary(const PointerEvent& p) noexcept;
// Which of `places` holds `at`, the last where they lie over each other; -1 where none does.
[[nodiscard]] int under(std::span<const Rect> places, Point at) noexcept;
// What the pointer is over, kept in `hover` and painted again when it changes: `over`, or -1 once the pointer has left.
int hovered(EventContext& ctx, const PointerEvent& p, int over, int& hover);
// The entry a list's keys go to from `index` of `count` (above zero): Down the next and Up the one before, round the
// ends; Home the first and End the last.
[[nodiscard]] std::size_t stepped(Key key, std::size_t index, std::size_t count) noexcept;

// What a choice from a list says of itself: its name, the value among the options, whether the list is open.
void choice_semantics(spec::SemanticNode& node, std::string_view label, const std::string& value, std::span<const std::string> options, bool expanded);

// A small downward chevron (selects, menus), centred on `c`.
void chevron(PaintContext& ctx, Point c, float size, Color color);

// The ring keyboard focus draws around a control (theme token `focus`).
void focus_ring(PaintContext& ctx, const Rect& r, const CornerRadii& radii);

// Where an agent acts (agent presence, C2): four corners round `box`, each
// arm `arm` long — the one mark of an agent's attention, wherever it is
// drawn (the presence over a page, the promo's agent, a game's intent).
void agent_corners(mrender::DisplayList& list, const Rect& box, Color ink, float arm, float width = 2);

// A pointed head to the left or the right, centred on `c` (a breadcrumb's trail, a calendar's months).
void arrowhead(PaintContext& ctx, Point c, bool right, Color color);

// An overlay's surface, the whole of the node: its shadow ("lg", faded to `shadow_opacity`), its ground and its border,
// the corners the theme's `corner`, `fallback` where it names none.
void raised(PaintContext& ctx, std::string_view corner, float fallback, float shadow_opacity = 1);

// A small ×, centred on `c` (a close or a remove button).
void cross(PaintContext& ctx, Point c, float size, Color color);

// A check mark, `size` wide, centred on `c` (a chosen chip, a step done).
void check_mark(PaintContext& ctx, Point c, float size, Color color, float width = 1.75f);

// The theme's shadow `token` (sm, md, lg) under a box.
void shadow(PaintContext& ctx, std::string_view token, const Rect& box, const CornerRadii& r);

// A control's depth, from the theme: its shadow `token` ("control",
// "thumb"), as the state it is in has it — "<token>:pressed" tighter,
// "<token>:hovered" lifted — when the theme names that; `fallback` (the
// control's own) when the theme names none; tinted by `object`, the colour
// of what casts it.
void depth(PaintContext& ctx, std::string_view token, const Rect& box, const CornerRadii& radii, bool hovered, bool pressed,
           std::optional<ShadowToken> fallback = std::nullopt, Color object = Color::transparent());

// A pressed control is this much smaller, about its centre (the component checklist's B4: buttons, checkboxes).
inline constexpr float press_scale = 0.03f;

// While it lives, what is drawn is scaled about `box`'s centre by 1 − press_scale × `pressed` (0 … 1, a little past
// either end as a spring overshoots); undone when it goes. Nothing is pushed when nothing is pressed.
class Pressed {
public:
    Pressed(PaintContext& ctx, const Rect& box, float pressed);
    ~Pressed();
    Pressed(const Pressed&) = delete;
    Pressed& operator=(const Pressed&) = delete;

private:
    PaintContext& ctx_;
    bool          pushed_ = false;
};

// How far something dragged `past` its end (signed, px) is shown past it: damped, approaching but never reaching
// `limit` (a rubber band, as iOS draws an overscroll; the component checklist's B4). Continuous, odd, and 1 : 1 at
// first: limit × (1 − 1 / (1 + |past| / limit)).
[[nodiscard]] float rubber_band(float past, float limit) noexcept;

// Where a dragged thumb is drawn, between steps: at `raw` (a fraction of the track), pulled to `snapped` (the step
// the value is on) the more the nearer it is — held at a tick, following the pointer between (magnetic, B4).
// `half` is half a step as a fraction; the value itself is always `snapped`.
[[nodiscard]] double magnetic(double raw, double snapped, double half) noexcept;

// How a drag that changed a value ends, one rule for every component that drags (D-419): released, what it changed is
// one action of the history (`kept`); taken away (cancel: a scroll taking a touch, a person taking over another's
// gesture), the value is put back as it was at the press (`back`, which tells of the change once where the drag had
// told) and nothing is recorded. A drag that changed nothing is neither.
template <class T, std::invocable Back, std::invocable Kept>
void end_drag(const PointerEvent& e, const T& at_press, const T& now, Back&& back, Kept&& kept) {
    if (now == at_press) return;
    if (e.kind == PointerKind::cancel) std::forward<Back>(back)();
    else std::forward<Kept>(kept)();
}

// One line (or a wrapped block) of text in a theme text style, shaped when
// its text, style, colour or width changes and not otherwise.
class Label {
public:
    void set_text(std::string text);
    void set_style(std::string token);
    // At most this many lines at the width it is measured at, the last ending in "…" (0: as many as it takes).
    void set_max_lines(int lines);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }
    [[nodiscard]] Size measure(Services& services, Color color, float max_width = std::numeric_limits<float>::infinity());
    // Its widest unbreakable piece (a word): narrower than this, it would break inside one.
    [[nodiscard]] float min_content(Services& services, Color color);
    [[nodiscard]] float baseline(Services& services, Color color);
    void paint(PaintContext& ctx, Point origin, Color color);
    // Its lines as last painted, for a node at `node_at` in the window: what a component says of its text
    // (`text_lines`), so the page's own text over a canvas stands on the words drawn. None before it was painted.
    [[nodiscard]] std::vector<TextLineBox> lines(Point node_at) const;

private:
    mlibs::text::Paragraph& shaped(Services& services, Color color, float width);

    std::string                       text_;
    std::string                       style_ = "label";
    int                               max_lines_ = 0;
    std::optional<mlibs::text::Paragraph> paragraph_;
    Color                             color_{};
    float                             width_ = -1;
    bool                              dirty_ = true;
    std::optional<Point>              painted_at_;  // in its node, where it was last painted
};

// An element's own words given to the languages the interface speaks, once: `messages` by a language's tag, each
// `messages@1`; what does not read is logged. True: what a static at the first use keeps.
bool give_words(std::string_view of, std::initializer_list<std::pair<std::string_view, std::string_view>> messages);
// A line of caption words from `at` (what a command said, a surface's problem in its corner).
void caption(PaintContext& ctx, const std::string& words, Point at, Color color);

// A key held with none of Control, Alt and Meta: a surface's own key, not a command's.
[[nodiscard]] bool plain(const KeyEvent& key) noexcept;
// The key pressed down that `e` is; none where it is no key, or one let go.
[[nodiscard]] const KeyEvent* key_down(const InputEvent& e) noexcept;
// Tab on a surface steps through what it holds (Shift back), Control and Alt held being another's: the step, +1 or -1;
// none for another key.
[[nodiscard]] std::optional<int> tab_step(const KeyEvent& key) noexcept;
// The way an arrow key moves something in a view's coordinates (y down), a step of one; none for another key.
[[nodiscard]] std::optional<Point> arrow_direction(Key key) noexcept;

// A command palette: a field on top, the commands listed under it in the room kept for them, what the last said under those.
inline constexpr float command_row = 34, command_rows = 8, said_row = 22;
void palette_style(mlibs::layout::Style& s, bool open, float width, std::size_t commands, bool said);
// Its surface and the line over its commands; where the first of them begins.
float palette_surface(PaintContext& ctx, std::size_t commands, bool said);
// One command in the list: lit where it is the chosen one (a part of the picture, `role` and `reference`), its title on
// one line, cut before what is `beside` it at the row's end (that one's width).
void command_entry(PaintContext& ctx, const Rect& row, bool chosen, std::string_view role, std::string_view reference, Label& title, float beside = 0);
// Up and Down in the palette's field, stopping at the ends: whether `key` was one of them.
bool move_choice(std::string_view key, std::size_t& chosen, std::size_t count) noexcept;

}  // namespace omui::parts
