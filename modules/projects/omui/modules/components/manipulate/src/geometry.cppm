// omui.ui.manipulate:geometry — the arithmetic of direct manipulation, without a picture or an input: the
// handles of a box and what dragging one makes, the snapping of a moving or resized box to the lines
// around it (the edges and centres of other boxes, a frame's, guides, a grid) with the guides that show it, aligning
// and distributing boxes, and what a marquee takes. Boxes are in whatever units the caller draws in (the
// component's pixels, a scene's); distances to snap across are in the same ones.
export module omui.ui.manipulate:geometry;

import std;

export namespace omui::manipulate {

struct Vec {
    double x = 0, y = 0;
    // Written out: GCC 16.1 crashes on a defaulted comparison here once an importer uses it.
    friend bool operator==(const Vec& a, const Vec& b) noexcept { return a.x == b.x && a.y == b.y; }
};

struct Box {
    double x = 0, y = 0, width = 0, height = 0;
    [[nodiscard]] double right() const noexcept { return x + width; }
    [[nodiscard]] double bottom() const noexcept { return y + height; }
    [[nodiscard]] double centre_x() const noexcept { return x + width / 2; }
    [[nodiscard]] double centre_y() const noexcept { return y + height / 2; }
    [[nodiscard]] bool contains(Vec point) const noexcept { return point.x >= x && point.x <= right() && point.y >= y && point.y <= bottom(); }
    [[nodiscard]] bool intersects(const Box& other) const noexcept {
        return x <= other.right() && other.x <= right() && y <= other.bottom() && other.y <= bottom();
    }
    [[nodiscard]] bool encloses(const Box& other) const noexcept {
        return other.x >= x && other.y >= y && other.right() <= right() && other.bottom() <= bottom();
    }
    friend bool operator==(const Box& a, const Box& b) noexcept { return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height; }
};

// What a box is: an id the editor knows it by, its place, and whether it may move at all.
struct Item {
    std::string id;
    std::string name;
    Box         box;
    bool        locked = false;
};

// The union of boxes; an empty box at the origin for none.
[[nodiscard]] Box union_of(std::span<const Box> boxes) noexcept;
[[nodiscard]] Box union_of(std::span<const Item> items) noexcept;

// ── Handles ──
// `move` is the box itself; the eight others are on its edges and corners.
enum class Handle : std::uint8_t { move, top_left, top, top_right, right, bottom_right, bottom, bottom_left, left };
inline constexpr std::array<Handle, 8> edge_handles{Handle::top_left, Handle::top, Handle::top_right, Handle::right,
                                                    Handle::bottom_right, Handle::bottom, Handle::bottom_left, Handle::left};
[[nodiscard]] std::string_view name(Handle handle) noexcept;  // "top_left"
[[nodiscard]] std::optional<Handle> parse_handle(std::string_view text) noexcept;
// Where a handle is on a box (`move`: its centre).
[[nodiscard]] Vec handle_point(const Box& box, Handle handle) noexcept;
// Which edges a handle moves.
struct Edges {
    bool left = false, top = false, right = false, bottom = false;
};
[[nodiscard]] Edges edges_of(Handle handle) noexcept;

struct ResizeOptions {
    bool keep_ratio = false;   // a corner keeps the box's proportions; a side scales both ways about the opposite side
    bool from_centre = false;  // the opposite edges move as far the other way: the centre stays
    double min_width = 1, min_height = 1;
};
// The box a handle dragged by `delta` makes. Dragged past the opposite edge the box flips (it is never negative); a
// size below the minimum is the minimum, the dragged edge giving way.
[[nodiscard]] Box resize(const Box& from, Handle handle, Vec delta, ResizeOptions options = {}) noexcept;

// ── Snapping ──
enum class Axis : std::uint8_t { x, y };  // x: a vertical line (at a place along x); y: a horizontal one

// A line a box may meet, and how far along its own axis it runs where it comes from (so a guide is drawn between).
struct Line {
    Axis        axis = Axis::x;
    double      at = 0;
    double      from = 0, to = 0;
    std::string source;        // the id of the item it is an edge or centre of; "frame"; "guide"
    friend bool operator==(const Line& a, const Line& b) noexcept { return a.axis == b.axis && a.at == b.at && a.from == b.from && a.to == b.to && a.source == b.source; }
};

struct Targets {
    std::vector<Line> lines;
    double            grid_x = 0, grid_y = 0;  // a spacing: the box's own left and top meet its multiples; 0: none
    // The edges and centres of other items, of the frame (if any) and the guides ({axis, at}).
    static Targets of(std::span<const Item> others, const Box* frame = nullptr, std::span<const Line> guides = {}, double grid_x = 0, double grid_y = 0);
};

// A line the snapped box now lies on, drawn from where it begins to where it ends (the box's side, the source's).
struct Guide {
    Axis   axis = Axis::x;
    double at = 0, from = 0, to = 0;
    friend bool operator==(const Guide& a, const Guide& b) noexcept { return a.axis == b.axis && a.at == b.at && a.from == b.from && a.to == b.to; }
};

struct Snapped {
    Box                box;
    std::vector<Guide> guides;
    bool               snapped_x = false, snapped_y = false;
};

// A box moved to `proposed`: its left, centre and right meet the lines along x, its top, middle and bottom those
// along y, the nearest within `distance` winning on each axis; then the grid for its left and top where no line did.
[[nodiscard]] Snapped snap_move(const Box& proposed, const Targets& targets, double distance);
// A box resized to `proposed` by dragging `handle`: only the edges the handle moves meet lines (and the grid), the
// others stay; the box is rebuilt from the edges.
[[nodiscard]] Snapped snap_resize(const Box& proposed, Handle handle, const Targets& targets, double distance);

// ── Align and distribute ──
enum class Align : std::uint8_t { left, centre_x, right, top, centre_y, bottom };
[[nodiscard]] std::string_view name(Align align) noexcept;  // "left", "centre_x"
[[nodiscard]] std::optional<Align> parse_align(std::string_view text) noexcept;

struct Change {
    std::string id;
    Box         box;
    friend bool operator==(const Change& a, const Change& b) noexcept { return a.id == b.id && a.box == b.box; }
};

// Each unlocked item's box moved so that its edge (or centre) is at the one of `to`; the items that already are, and
// the locked ones, are not in the answer. The box `to` is the frame's, or the union of the items when none is given.
[[nodiscard]] std::vector<Change> align(std::span<const Item> items, Align edge, const Box* to = nullptr);

// How distribute spaces them: the gaps between boxes equal, or their centres.
enum class Spread : std::uint8_t { gaps, centres };
// The items along an axis (x: left to right), the first and last where they are, the ones between spaced evenly. Three
// items at least; the locked ones keep their places and stay among the others in the order. By the order along the
// axis, so what the caller listed first does not matter.
[[nodiscard]] std::expected<std::vector<Change>, std::string> distribute(std::span<const Item> items, Axis axis, Spread spread = Spread::gaps);

// ── Marquee ──
enum class Marquee : std::uint8_t { touch, contain };
// The ids of the items a marquee takes: those it touches, or only those it wholly encloses; in the items' order.
[[nodiscard]] std::vector<std::string> inside(std::span<const Item> items, const Box& marquee, Marquee mode = Marquee::touch);
// A box from two corners, whichever way the drag went.
[[nodiscard]] Box between(Vec a, Vec b) noexcept;

}  // namespace omui::manipulate
