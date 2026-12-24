// omui.ui.base:fields — the widget of each property type (fields.cppm).
module omui.ui.base;

import std;
import omui.core;
import omui.view;

namespace omui {

namespace {

// A number as JSON writes it: the shortest text that reads back the same.
std::string number_json(double number, bool integer) {
    if (!std::isfinite(number)) return "null";
    return integer ? std::format("{}", static_cast<std::int64_t>(std::llround(number))) : std::format("{}", number);
}

std::string json_string(std::string_view text) {
    std::string out;
    spec::append_json_string(out, text);
    return out;
}

// A number input of one value: what number, integer, duration and each vector component are.
NumberInputOptions number_of(const FieldOptions& options, std::string id, std::string label, double value, bool integer, std::function<void(double)> committed) {
    const bool whole = integer;
    NumberInputOptions input{.id = std::move(id), .label = std::move(label)};
    input.disabled = options.disabled;
    input.value = value;
    input.step = integer ? 1.0 : options.type == "duration" ? 0.05 : options.type == "rotation" ? 1.0 : 0.1;
    input.digits = integer ? 0 : 3;
    input.zeros = false;
    if (options.minimum) input.min = *options.minimum;
    if (options.maximum) input.max = *options.maximum;
    if (!options.unit.empty()) input.suffix = options.unit;
    else if (options.type == "duration") input.suffix = std::string("s");
    else if (options.type == "rotation") input.suffix = std::string("°");
    input.on_committed = std::move(committed);
    if (options.on_editing) input.on_changed = [editing = options.on_editing, whole](double number) { editing(number_json(number, whole)); };
    return input;
}

// The type a member of an object is edited as, read from its value.
std::string type_of(const Value& value) {
    using enum Value::Type;
    switch (value.type()) {
        case boolean: return "boolean";
        case integer:
        case real: return "number";
        case text: {
            const std::string_view said = value.as_string();
            const bool hex = said.starts_with('#') && (said.size() == 7 || said.size() == 9) && said.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string_view::npos;
            return hex ? "color" : "text";
        }
        case list: {
            const bool numbers = value.list()->size() >= 2 && value.list()->size() <= 4 &&
                                 std::ranges::all_of(*value.list(), [](const Value& one) { return one.type() == integer || one.type() == real; });
            return numbers ? "vector" : "list";
        }
        default: return "json";
    }
}

constexpr std::size_t most_members = 16;  // an object of more is its text

// An object edited by its members, a row each: a change of one sends the whole object.
Element members_of(const FieldOptions& options, const Value& value, bool unset, const std::function<void(std::string)>& changed) {
    const auto whole = [value](const std::string& name, const std::string& json) {
        Value out = value;
        if (auto member = parse_json(json)) out.set(name, std::move(*member));
        return out.json();
    };
    std::vector<Element> rows;
    for (std::size_t index = 0; index < value.map()->size(); ++index) {
        const auto& [name, member] = (*value.map())[index];
        const bool plain = std::ranges::all_of(name, [](unsigned char letter) { return std::isalnum(letter) || letter == '_' || letter == '-'; });
        FieldOptions one{.id = std::format("{}.{}", options.id, plain && !name.empty() ? name : std::to_string(index)), .type = type_of(member), .value = unset ? std::string("null") : member.json(),
                         .fallback = unset ? member.json() : std::string(), .values = {}, .unit = {}, .minimum = {}, .maximum = {}, .label = std::format("{} {}", options.label, name), .disabled = options.disabled,
                         .on_changed = [changed, whole, name](std::string json) { changed(whole(name, json)); }, .on_editing = {}};
        if (options.on_editing) one.on_editing = [editing = options.on_editing, whole, name](std::string json) { editing(whole(name, json)); };
        const bool under = one.type == "vector" || one.type == "list" || one.type == "json";
        Element called = text({.text = name, .style = "caption", .color = "text_muted", .max_lines = 1});
        Element held = box({.min_width = 0, .grow = 1}, {field(std::move(one))});
        if (under) rows.push_back(column({.min_width = 0, .gap = 4, .align = "stretch"}, {std::move(called), std::move(held)}));
        else rows.push_back(row({.gap = 8, .align = "center"}, {box({.width = mlibs::layout::pct(30), .shrink = 0.0f}, {std::move(called)}), std::move(held)}));
    }
    return column({.id = options.id, .min_width = 0, .padding = Insets{0, 0, 0, 10}, .gap = 4, .align = "stretch", .label = options.label}, std::move(rows));
}

}  // namespace

std::string component_name(std::size_t index, std::size_t size) {
    constexpr std::array<std::string_view, 4> names{"x", "y", "z", "w"};
    return size <= names.size() ? std::string(names[index]) : std::to_string(index);
}

Element field(FieldOptions options, std::source_location where) {
    (void)where;
    const auto parsed = parse_json(options.value);
    const bool unset = (!parsed || parsed->is_null()) && !options.fallback.empty();
    const std::string& given = unset ? options.fallback : options.value;
    const auto read = unset ? parse_json(given) : parsed;
    const Value value = read ? *read : Value{};
    const std::string& type = options.type;
    const auto changed = options.on_changed ? options.on_changed : [](std::string) {};

    if (type == "number" || type == "integer" || type == "duration") {
        const bool integer = type == "integer";
        NumberInputOptions input = number_of(options, options.id, options.label, value.as_double(0), integer, [changed, integer](double number) { changed(number_json(number, integer)); });
        input.unset = unset, input.min_width = 0;
        return number_input(std::move(input));
    }
    if (type == "boolean") {
        ToggleOptions toggled{.id = options.id};
        toggled.checked = value.as_bool(false);
        toggled.disabled = options.disabled;
        toggled.label = options.label;
        toggled.on_changed = [changed](bool on) { changed(on ? "true" : "false"); };
        return toggle(std::move(toggled));
    }
    if (type == "color" && (value.is_null() || value.type() == Value::Type::text)) {
        ColorPickerOptions picked{.id = options.id};
        picked.disabled = options.disabled;
        picked.label = options.label;
        picked.value = std::string(value.as_string());  // none yet: none shown
        picked.on_changed = [changed](std::string hex) { changed(json_string(hex)); };
        return color_picker(std::move(picked));
    }
    if ((type == "choice" || type == "ease") && !options.values.empty()) {
        SelectOptions chosen{.id = options.id};
        chosen.disabled = options.disabled;
        chosen.label = options.label;
        chosen.options = options.values;
        chosen.value = std::string(value.as_string());
        chosen.on_changed = [changed](std::string word) { changed(json_string(word)); };
        Element out = select(std::move(chosen));
        out.prop("min_width", Source(Value(0.0)));  // as narrow as the panel a field is in
        return out;
    }
    if (type == "reference") {
        ComboboxOptions chosen{.id = options.id};
        chosen.disabled = options.disabled;
        chosen.label = options.label;
        chosen.options = options.values;
        chosen.free = options.values.empty();  // nothing offered: an address typed
        chosen.value = std::string(value.as_string());
        chosen.on_changed = [changed](std::string address) { changed(json_string(address)); };
        Element out = combobox(std::move(chosen));
        out.prop("min_width", Source(Value(0.0)));  // as narrow as the panel a field is in
        return out;
    }
    if ((type == "vector" || type == "rotation") && value.list() && !value.list()->empty()) {
        // A number input a component, sharing the width there is; a change of one sends the whole vector.
        auto components = std::make_shared<std::vector<double>>();
        for (const Value& component : *value.list()) components->push_back(component.as_double(0));
        std::vector<Element> inputs;
        for (std::size_t index = 0; index < components->size(); ++index) {
            const std::string name = component_name(index, components->size());
            NumberInputOptions input = number_of(options, std::format("{}.{}", options.id, name), std::format("{} {}", options.label, name), (*components)[index], false,
                                                 [changed, components, index](double number) {
                                                     (*components)[index] = number;
                                                     std::string out = "[";
                                                     for (std::size_t each = 0; each < components->size(); ++each) out += (each ? "," : "") + number_json((*components)[each], false);
                                                     changed(out + "]");
                                                 });
            // (Four numbers of a rotation are a quaternion's: no angles.)
            if (type == "rotation" && components->size() == 4) input.suffix = options.unit, input.step = 0.01;
            input.prefix = name, input.buttons = false, input.unset = unset, input.min_width = 0, input.grow = 1;
            inputs.push_back(number_input(std::move(input)));
        }
        return row({.id = options.id, .width = mlibs::layout::pct(100), .gap = 4, .label = options.label}, std::move(inputs));
    }
    if (type == "text" && (value.is_null() || value.type() == Value::Type::text)) {
        TextBoxOptions typed{.id = options.id};
        typed.disabled = options.disabled;
        typed.label = options.label;
        typed.text = std::string(value.as_string());
        typed.on_submitted = [changed](std::string text) { changed(json_string(text)); };
        return text_box(std::move(typed));
    }
    if (type == "json" && value.map() && !value.map()->empty() && value.map()->size() <= most_members) return members_of(options, value, unset, changed);
    // A list, other JSON, or a value of another shape than its type: its JSON as text, sent when it parses.
    TextBoxOptions typed{.id = options.id};
    typed.disabled = options.disabled;
    typed.label = options.label;
    typed.text = value.is_null() ? std::string() : given;  // none yet: an empty field, not the word null
    typed.on_submitted = [changed](std::string text) {
        if (parse_json(text)) changed(std::move(text));
    };
    return text_box(std::move(typed));
}

}  // namespace omui
