// omui.ui.manipulate:items — boxes as data: what `items` holds and what `edited` hands out.
export module omui.ui.manipulate:items;

import std;
import omui.core;
import :geometry;

export namespace omui::manipulate {

// [{ id, name?, x, y, width, height, locked? }]: the boxes, or the first thing wrong, with its place
// ("items[2].width: …"). An id is letters, digits, `_`, `-` and `.` (at most 48) and is used once; a size is not
// negative; the numbers are finite.
[[nodiscard]] std::expected<std::vector<Item>, std::string> read_items(const Value& items);
// The same as a Value; `read_items(write_items(i)) == i` by boxes.
[[nodiscard]] Value write_items(std::span<const Item> items);
// One box as the data of a change: { id, x, y, width, height }.
[[nodiscard]] Value write_change(std::string_view id, const Box& box);
[[nodiscard]] Value write_changes(std::span<const Change> changes);

}  // namespace omui::manipulate
