// omui.ui.timeline:lanes — stretches of time on rows: what `tracks` and `timeline_editor` draw and take by hand,
// once. Rows with a head each, spans on them, markers, a playhead, where others are; a ruler whose ticks go with the
// zoom. A hand selects, moves, drags either end (or stretches), seeks and zooms; what it did is told, not done: the
// owner of the data does it. Times in seconds.
export module omui.ui.timeline:lanes;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

export namespace omui::lanes {

struct Row {
    std::string id, label, kind;
    bool        muted = false;
    std::string icon;  // drawn at its head in the kind's colour, by the style's name for it ("": a bar of that colour)
};

struct Span {
    std::string         id, label, kind;
    std::size_t         row = 0;
    double              start = 0, length = 0;
    // What of it a hand may do; none: it is shown and selected only.
    bool                moves = false, begins = false, ends = false, stretches = false, changes_row = false;
    bool                muted = false;
    double              fade_in = 0, fade_out = 0;  // ramps drawn across its corners
    std::vector<double> keys;                       // moments marked in it, from its start
};

struct Marker {
    double                     at = 0;
    std::optional<std::size_t> row;  // none: the whole's, on the ruler
    std::string                name;
};

// Where another participant is: on a span or a row, in their ink; holding it (claimed), or only there.
struct Other {
    std::string                who;
    std::size_t                hue = 0;
    std::optional<std::size_t> span, row;
    double                     from = 0, to = 0;  // on a row: the stretch
    bool                       holds = false;
};

struct Model {
    std::vector<Row>    rows;
    std::vector<Span>   spans;
    std::vector<Marker> markers;  // in time order
    std::vector<Other>  others;
    double              rate = 30;  // frames a second, at least 1
    float               row_height = 46;
};

// What of it is seen.
struct View {
    double start = 0;   // the time at the left edge of the rows
    double zoom = 120;  // pixels a second
    double time = 0;    // the playhead
};

// The layout, in the node's coordinates: the ruler's height, a row's where none is asked for, the heads' width, how near a span's end the
// pointer drags it, how near a moment a dragged one snaps to it.
inline constexpr float ruler = 26, row_height = 46, header = 112, edge = 6, snap_reach = 6;
inline constexpr double zoom_least = 0.01, zoom_most = 4000;  // a day's work in the width of a window, a frame wider than a hand
// Of a time a view or a ruler is drawn for, in seconds, and of frames a second.
inline constexpr double time_most = 1e9, rate_most = 1000;

// A view as it is drawn: whatever it was given (a zoom of 0, a start that is no number), one a frame can be drawn of.
[[nodiscard]] View in_range(View view) noexcept;

[[nodiscard]] float x_of(const View& view, double seconds) noexcept;
[[nodiscard]] double time_at(const View& view, float x) noexcept;
[[nodiscard]] double to_frame(const Model& model, double seconds) noexcept;
[[nodiscard]] std::optional<std::size_t> row_at(const Model& model, float y) noexcept;
// The span at a point: the last drawn there, with 2 pixels to spare at each end.
[[nodiscard]] std::optional<std::size_t> span_at(const Model& model, const View& view, Point at) noexcept;

// The moment a dragged edge comes to: an end of a span not dragged, the playhead or a marker within reach, else the
// nearest frame. `line`: the moment it snapped to, when it was one of those.
struct Snapped {
    double                time = 0;
    std::optional<double> line;
};
[[nodiscard]] Snapped snapped(const Model& model, const View& view, double seconds, std::span<const std::size_t> dragged) noexcept;

enum class Grip : std::uint8_t { none, whole, begin, end, playhead, box };

// A hand at work.
struct Gesture {
    Grip                     grip = Grip::none;
    std::size_t              span = 0;  // the one held
    std::vector<std::size_t> spans;     // all that move with it
    Point                    from{}, at{};
    double                   shift = 0;     // how far the held edge has gone
    std::size_t              to_row = 0;    // where the held one is now
    bool                     stretch = false, moved = false;
    std::optional<double>    line;          // the moment snapped to
    double                   from_time = 0;  // the playhead where its drag began: put back if the drag is taken away
};

// A span as the gesture under way shows it.
struct Placed {
    double      start = 0, length = 0;
    std::size_t row = 0;
};
[[nodiscard]] Placed placed(const Model& model, const Gesture& gesture, std::size_t span) noexcept;
// A span's box: as it is drawn and as a reader is told it.
[[nodiscard]] Rect box_in(const Model& model, const View& view, const Placed& where) noexcept;

// What the pointer did, for the owner to carry out.
struct Done {
    bool consumed = false;     // the event was the sheet's
    bool repaint = false;
    bool capture = false, release = false;
    std::optional<double>                   sought;    // the playhead put here (a frame's time)
    std::optional<std::vector<std::size_t>> selected;  // the spans now chosen
    // A gesture ended that changes something: its kind, the spans, how far, and the row the held one came to.
    std::optional<Gesture> committed;
};
// `chosen`: the spans chosen now; `several`: more than one may be (Shift, a box); `free`: the key that leaves
// snapping off is held.
[[nodiscard]] Done pointer(const Model& model, const View& view, Gesture& gesture, std::span<const std::size_t> chosen, const PointerEvent& event, Point local,
                           bool several);
// A wheel or a trackpad over the time axis, as they move a canvas (omui.ui.canvas's `Camera::wheel`), along time
// alone: a mouse's wheel and Ctrl zoom about the pointer, nearer as it is turned away; a trackpad's sideways movement
// goes along. False: not the axis's (a trackpad moved up or down, left to what holds the rows).
bool wheel(View& view, const WheelEvent& event, Point local) noexcept;

// The labels the drawing keeps.
struct Labels {
    std::vector<parts::Label> spans, rows, seconds;
    parts::Label              moment;  // the playhead's, in the corner
    std::vector<parts::Icon>  icons;
};
void paint(PaintContext& ctx, const Model& model, const View& view, const Gesture& gesture, std::span<const std::size_t> chosen, std::optional<std::size_t> hovered,
           Labels& labels);

}  // namespace omui::lanes
