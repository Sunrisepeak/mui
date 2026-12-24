module omui.ui.manipulate;

import std;
import omui.core;

namespace omui::manipulate {

namespace {

[[nodiscard]] std::optional<double> finite(const Value* value) {
    if (!value || !value->is_number() || !std::isfinite(value->as_double())) return std::nullopt;
    return value->as_double();
}

}  // namespace

std::expected<std::vector<Item>, std::string> read_items(const Value& items) {
    std::vector<Item> out;
    if (items.is_null()) return out;
    const Value::List* list = items.list();
    if (!list) return std::unexpected("items: a list of boxes is wanted");
    for (std::size_t index = 0; index < list->size(); ++index) {
        const Value& one = (*list)[index];
        const std::string where = std::format("items[{}]", index);
        if (!one.map()) return std::unexpected(where + ": a box is a map {id, x, y, width, height}");
        Item item;
        const Value* id = one.get("id");
        item.id = id ? std::string(id->as_string()) : std::string{};
        if (item.id.empty() || item.id.size() > 48 ||
            !std::ranges::all_of(item.id, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '_' || letter == '-' || letter == '.'; }))
            return std::unexpected(where + ".id: an id is letters, digits, `_`, `-` and `.` (at most 48), the last part of the box's address");
        if (std::ranges::any_of(out, [&](const Item& before) { return before.id == item.id; })) return std::unexpected(where + std::format(".id: `{}` is the id of another box", item.id));
        const auto x = finite(one.get("x")), y = finite(one.get("y")), width = finite(one.get("width")), height = finite(one.get("height"));
        if (!x || !y || !width || !height) return std::unexpected(where + ": a box has finite numbers x, y, width and height");
        if (*width < 0 || *height < 0) return std::unexpected(where + ": a box's width and height are not negative");
        item.box = {*x, *y, *width, *height};
        if (const Value* name = one.get("name")) item.name = std::string(name->as_string());
        if (const Value* locked = one.get("locked")) item.locked = locked->as_bool(false);
        out.push_back(std::move(item));
    }
    return out;
}

Value write_items(std::span<const Item> items) {
    Value::List list;
    for (const Item& item : items) {
        Value one;
        one.set("id", item.id);
        if (!item.name.empty()) one.set("name", item.name);
        one.set("x", item.box.x).set("y", item.box.y).set("width", item.box.width).set("height", item.box.height);
        if (item.locked) one.set("locked", true);
        list.push_back(std::move(one));
    }
    return Value(std::move(list));
}

Value write_change(std::string_view id, const Box& box) {
    return Value{}.set("id", std::string(id)).set("x", box.x).set("y", box.y).set("width", box.width).set("height", box.height);
}

Value write_changes(std::span<const Change> changes) {
    Value::List list;
    for (const Change& change : changes) list.push_back(write_change(change.id, change.box));
    return Value(std::move(list));
}

}  // namespace omui::manipulate
