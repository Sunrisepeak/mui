// omui.ui.curve:model — curves as data: keys with the easing to the next key, their addresses, the
// Bézier controls of an easing and where they lie. No picture and no input: what the editor edits, what
// an application's easing picker reads, and what a test checks.
//
// A curve is a run of keys; each key holds a time, a value and the easing (hanim's `Ease`, whose text is
// "out_cubic" or "cubic-bezier(0.2, 0, 0, 1)") of the stretch from it to the next key. The value between two
// keys is the first's plus the difference to the second's, eased by how far along the time is. An easing
// of a cubic Bézier has two controls, in the stretch's own square: x is how far along the time (0 to 1),
// y how far along the change (free: it overshoots).
export module omui.ui.curve:model;

import std;
import omui.core;
import hanim.core;

export namespace omui::curve {

struct Key {
    double      at = 0, value = 0;
    hanim::Ease ease = hanim::ease::linear;  // from this key to the next (unused on the last)
    friend bool operator==(const Key& a, const Key& b) noexcept { return a.at == b.at && a.value == b.value && a.ease == b.ease; }
};

struct Curve {
    std::string      id;
    std::string      name;
    std::string      color;   // a theme token or #rrggbb; empty: by its order
    bool             locked = false;
    std::vector<Key> keys;    // by time, two at least
    friend bool operator==(const Curve& a, const Curve& b) noexcept {
        return a.id == b.id && a.name == b.name && a.color == b.color && a.locked == b.locked && a.keys == b.keys;
    }
};

struct Vec {
    double x = 0, y = 0;
};

// ── As data ──
// [{ id, name?, color?, locked?, keys: [{ at, value, ease? }] }]: the curves, or the first thing wrong, with its place
// ("curves[1].keys[2].ease: …"). Keys out of order, a missing id, an id twice, fewer than two keys and an easing hanim
// does not read are problems.
[[nodiscard]] std::expected<std::vector<Curve>, std::string> read(const Value& curves);
// The same as a Value (what `edited` hands out and `curves` holds); `read(write(c)) == c`.
[[nodiscard]] Value write(std::span<const Curve> curves);

// ── Addresses ──
// `id` (the curve), `id.k1` (its second key), `id.h1.2` (the second control of the easing after its second key).
struct Address {
    enum class Kind : std::uint8_t { curve, key, handle };
    Kind        kind = Kind::curve;
    std::string curve;
    std::size_t key = 0;
    int         handle = 0;  // 1 or 2
    friend bool operator==(const Address& a, const Address& b) noexcept { return a.kind == b.kind && a.curve == b.curve && a.key == b.key && a.handle == b.handle; }
};
[[nodiscard]] std::optional<Address> parse_address(std::string_view text);
[[nodiscard]] std::string            address_of(const Address& address);
[[nodiscard]] std::string            key_address(std::string_view curve, std::size_t key);
[[nodiscard]] std::string            handle_address(std::string_view curve, std::size_t key, int handle);

// ── The Bézier controls of an easing ──
// x1, y1, x2, y2 when the easing is a cubic Bézier.
[[nodiscard]] std::optional<std::array<double, 4>> bezier_of(const hanim::Ease& ease) noexcept;
// A cubic Bézier that leaves and arrives as `ease` does (its slopes at 0 and 1): an easing already a Bézier is itself.
[[nodiscard]] hanim::Ease fit_bezier(const hanim::Ease& ease) noexcept;
// The easing with one control (1 or 2) at x, y of its square; x stays within 0 to 1 (a Bézier of time must go forward).
// An easing that is not a Bézier is fitted to one first.
[[nodiscard]] hanim::Ease with_handle(const hanim::Ease& ease, int handle, double x, double y) noexcept;
// Where a control lies in the curves' units: the stretch from `from` to `to`, the control's place in its square. None
// when the easing is not a Bézier.
[[nodiscard]] std::optional<Vec> handle_position(const Key& from, const Key& to, int handle) noexcept;
// The control's place in its square for a position in the curves' units; none when the stretch has no time or no
// change to measure it against.
[[nodiscard]] std::optional<Vec> handle_square(const Key& from, const Key& to, Vec position) noexcept;

// A cubic Bézier easing cut at a fraction of its time: the easing up to there and the easing after it, each in its own
// square, so that the two draw the line the one drew; and the eased progress at the cut (where the new key's value
// lies). None for an easing that is not a cubic Bézier, a cut at either end or a stretch whose progress is 0 or 1 there.
struct Split {
    hanim::Ease before, after;
    double      progress = 0;
};
[[nodiscard]] std::optional<Split> split_bezier(const hanim::Ease& ease, double along) noexcept;

// ── Reading a curve ──
// Its value at a time: the first key's before it, the last's after it.
[[nodiscard]] double value_at(const Curve& curve, double time) noexcept;
// The least and the greatest time and value of what a curve draws: its keys and the controls of its easings.
struct Extent {
    Vec low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec high{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    void include(Vec point) noexcept;
    [[nodiscard]] bool empty() const noexcept { return low.x > high.x; }
};
[[nodiscard]] Extent extent_of(const Curve& curve) noexcept;

// ── Snapping ──
// The nearest multiple of `step`; `step` of 0 or less: the value itself.
[[nodiscard]] double snap(double value, double step) noexcept;
// Round numbers for a grid across `span` units with about `count` lines (1, 2, 5 × 10ⁿ).
[[nodiscard]] double grid_step(double span, int count = 6) noexcept;

}  // namespace omui::curve
