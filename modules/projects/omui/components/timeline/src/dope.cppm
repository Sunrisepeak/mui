// omui.ui.timeline:dope — a dope sheet's rows as data: each row a property's keys over time, each key a time and
// whatever else its owner keeps with it (a value, an ease), carried along unchanged. Moving and scaling the chosen
// keys' times, each row kept in time order, and the addresses the moved keys have after it. No picture and no
// input: what the dope sheet edits and what a test checks.
export module omui.ui.timeline:dope;

import std;
import omui.core;

export namespace omui::dope {

struct Key {
    double at = 0;  // seconds
    Value  rest;    // its other members, as given ({ value, ease }); written back as they came
};

struct Row {
    std::string      id, name;
    bool             locked = false;  // shown, its keys not chosen or moved
    std::vector<Key> keys;            // in time order
};

using Rows = std::vector<Row>;

// [{ id, name?, locked?, keys: [{ at, … }] }]: the rows, or the first thing wrong with its place
// ("rows[1].keys[2].at: …"). A missing or repeated id, a time not a finite number of 0 or more, keys out of order
// are problems.
[[nodiscard]] std::expected<Rows, std::string> read(const Value& rows);
// The same as a Value (what `edited` hands out); `read(write(r)) == r`.
[[nodiscard]] Value write(const Rows& rows);

// A key: its row's id and its index there (`<row>.k<i>`).
struct Address {
    std::string row;
    std::size_t key = 0;
    bool operator==(const Address&) const = default;
};
[[nodiscard]] std::optional<Address> parse_address(std::string_view text);
[[nodiscard]] std::string            address_of(const Address& address);
// The addresses that name keys the rows have, without repeats, in row order then time order.
[[nodiscard]] std::vector<Address> valid(const Rows& rows, std::span<const Address> chosen);

// What an edit of the chosen keys' times leaves: the rows, and where the chosen keys are in them now.
struct Moved {
    Rows                 rows;
    std::vector<Address> chosen;
};
// The chosen keys moved by `by` seconds: as a block, so none goes before 0 (the block stops there); each row's keys
// put back in time order, a moved key after an unmoved one at the same time.
[[nodiscard]] Moved moved(const Rows& rows, std::span<const Address> chosen, double by);
// One key moved alone (none before 0), the rows put back in time order as `moved` does: `chosen` in what is left are the
// followed keys, where they are now — what was chosen stays chosen, whatever the moved key passed.
[[nodiscard]] Moved moved_alone(const Rows& rows, const Address& key, double by, std::span<const Address> followed);
// The chosen keys' times scaled about `about`: about + (at − about) × factor, none before 0; rows in time order.
[[nodiscard]] Moved scaled(const Rows& rows, std::span<const Address> chosen, double factor, double about);
// The keys between two times (both included) on the rows from `first` to `last` (their indices), locked rows left out.
[[nodiscard]] std::vector<Address> within(const Rows& rows, double from, double to, std::size_t first, std::size_t last);

// The nearest frame at `rate` frames a second; `rate` of 0 or less: the time itself.
[[nodiscard]] double snap(double seconds, double rate) noexcept;
// The earliest and latest of the chosen keys' times (none chosen: nothing).
[[nodiscard]] std::optional<std::pair<double, double>> span_of(const Rows& rows, std::span<const Address> chosen);

}  // namespace omui::dope
