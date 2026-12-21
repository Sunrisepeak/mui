// mlibs.schema — a value to and from JSON, a field's check, the fields two values differ in, a schema read from its
// snapshot and laid out, and what its generator writes (see schema.cppm).
module mlibs.schema;

import std;
import mlibs.json;

namespace mlibs::schema {

namespace {

struct TypeRow {
    Type type;
    std::string_view name, cpp;
    std::uint32_t size, align, lanes;
    double low, high;  // the type's own range (a float's: none)
};

constexpr double i64_high = 9223372036854775807.0;

constexpr std::array<TypeRow, 17> types{{
    {Type::boolean, "bool", "bool", 1, 1, 1, 0, 1},
    {Type::u8, "u8", "std::uint8_t", 1, 1, 1, 0, 255},
    {Type::i8, "i8", "std::int8_t", 1, 1, 1, -128, 127},
    {Type::u16, "u16", "std::uint16_t", 2, 2, 1, 0, 65535},
    {Type::i16, "i16", "std::int16_t", 2, 2, 1, -32768, 32767},
    {Type::u32, "u32", "std::uint32_t", 4, 4, 1, 0, 4294967295.0},
    {Type::i32, "i32", "std::int32_t", 4, 4, 1, -2147483648.0, 2147483647.0},
    {Type::u64, "u64", "std::uint64_t", 8, 8, 1, 0, i64_high},
    {Type::i64, "i64", "std::int64_t", 8, 8, 1, -i64_high, i64_high},
    {Type::f32, "f32", "float", 4, 4, 1, -unbounded, unbounded},
    {Type::f64, "f64", "double", 8, 8, 1, -unbounded, unbounded},
    {Type::vec2, "vec2", "std::array<float, 2>", 8, 4, 2, -unbounded, unbounded},
    {Type::vec3, "vec3", "std::array<float, 3>", 12, 4, 3, -unbounded, unbounded},
    {Type::vec4, "vec4", "std::array<float, 4>", 16, 4, 4, -unbounded, unbounded},
    {Type::quat, "quat", "std::array<float, 4>", 16, 4, 4, -1, 1},
    {Type::id, "id", "std::uint64_t", 8, 8, 1, 0, i64_high},
    {Type::choice, "choice", "std::uint8_t", 1, 1, 1, 0, 255},
}};

const TypeRow& row(Type type) noexcept { return types[static_cast<std::size_t>(type)]; }

bool is_float(Type type) noexcept {
    return type == Type::f32 || type == Type::f64 || type == Type::vec2 || type == Type::vec3 || type == Type::vec4 || type == Type::quat;
}

std::string_view cpp_of(const FieldInfo& field) {
    if (field.type == Type::choice && field.choices.size() > 256) return "std::uint16_t";
    return row(field.type).cpp;
}

// One lane of a field's value, as a double.
double lane(const FieldInfo& field, std::span<const std::byte> bytes, std::uint32_t index) {
    const std::byte* at = bytes.data() + field.offset;
    const auto read = [&]<class T>(std::type_identity<T>) {
        T value{};
        std::memcpy(&value, at + index * sizeof(T), sizeof(T));
        return static_cast<double>(value);
    };
    switch (field.type) {
        case Type::boolean: return read(std::type_identity<std::uint8_t>{}) != 0 ? 1 : 0;
        case Type::u8: return read(std::type_identity<std::uint8_t>{});
        case Type::i8: return read(std::type_identity<std::int8_t>{});
        case Type::u16: return read(std::type_identity<std::uint16_t>{});
        case Type::i16: return read(std::type_identity<std::int16_t>{});
        case Type::u32: return read(std::type_identity<std::uint32_t>{});
        case Type::i32: return read(std::type_identity<std::int32_t>{});
        case Type::u64:
        case Type::id: return read(std::type_identity<std::uint64_t>{});
        case Type::i64: return read(std::type_identity<std::int64_t>{});
        case Type::f64: return read(std::type_identity<double>{});
        case Type::choice: return field.choices.size() > 256 ? read(std::type_identity<std::uint16_t>{}) : read(std::type_identity<std::uint8_t>{});
        default: return read(std::type_identity<float>{});
    }
}

void put(const FieldInfo& field, std::span<std::byte> bytes, std::uint32_t index, double value) {
    std::byte* at = bytes.data() + field.offset;
    const auto write = [&]<class T>(T converted) { std::memcpy(at + index * sizeof(T), &converted, sizeof(T)); };
    switch (field.type) {
        case Type::boolean: write(static_cast<std::uint8_t>(value != 0 ? 1 : 0)); break;
        case Type::u8: write(static_cast<std::uint8_t>(value)); break;
        case Type::i8: write(static_cast<std::int8_t>(value)); break;
        case Type::u16: write(static_cast<std::uint16_t>(value)); break;
        case Type::i16: write(static_cast<std::int16_t>(value)); break;
        case Type::u32: write(static_cast<std::uint32_t>(value)); break;
        case Type::i32: write(static_cast<std::int32_t>(value)); break;
        case Type::u64:
        case Type::id: write(static_cast<std::uint64_t>(value)); break;
        case Type::i64: write(static_cast<std::int64_t>(value)); break;
        case Type::f64: write(value); break;
        case Type::choice:
            if (field.choices.size() > 256) write(static_cast<std::uint16_t>(value));
            else write(static_cast<std::uint8_t>(value));
            break;
        default: write(static_cast<float>(value)); break;
    }
}

std::string number_text(double value, Type type) {
    if (!is_float(type)) return std::format("{}", static_cast<std::int64_t>(value));
    if (type != Type::f64) return std::format("{}", static_cast<float>(value));
    return std::format("{}", value);
}

std::string quoted(std::string_view text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') out += '\\';
        if (letter == '\n') {
            out += "\\n";
            continue;
        }
        out += letter;
    }
    return out + "\"";
}

// A lane's value from JSON, checked against the field's type and range.
std::expected<double, std::string> lane_of(const FieldInfo& field, const mlibs::json::Node& value) {
    const TypeRow& type = row(field.type);
    if (field.type == Type::boolean) {
        const auto truth = value.boolean();
        if (!truth) return std::unexpected(std::string("is not a boolean"));
        return *truth ? 1.0 : 0.0;
    }
    if (field.type == Type::choice) {
        const auto word = value.text();
        if (!word) return std::unexpected(std::format("is not one of its words ({})", field.choices.size()));
        const auto found = std::ranges::find(field.choices, std::string_view(*word));
        if (found == field.choices.end()) return std::unexpected(std::format("`{}` is not one of its words", *word));
        return static_cast<double>(found - field.choices.begin());
    }
    const auto number = value.number();
    if (!number || !std::isfinite(*number)) return std::unexpected(std::string("is not a finite number"));
    if (!is_float(field.type) && !value.is_integer()) return std::unexpected(std::format("is not a whole number ({})", type.name));
    if (*number < type.low || *number > type.high) return std::unexpected(std::format("{} is past what a {} holds", *number, type.name));
    if (*number < field.minimum) return std::unexpected(std::format("{} is below its least, {}", *number, field.minimum));
    if (*number > field.maximum) return std::unexpected(std::format("{} is above its most, {}", *number, field.maximum));
    return *number;
}

std::expected<std::array<double, 4>, std::string> lanes_from(const FieldInfo& field, const mlibs::json::Node& value) {
    std::array<double, 4> out{};
    const std::uint32_t lanes = row(field.type).lanes;
    if (lanes == 1) {
        auto one = lane_of(field, value);
        if (!one) return std::unexpected(one.error());
        out[0] = *one;
        return out;
    }
    if (!value.is_array() || value.size() != lanes) return std::unexpected(std::format("is not {} numbers ({})", lanes, row(field.type).name));
    for (std::uint32_t index = 0; index < lanes; ++index) {
        auto one = lane_of(field, value[index]);
        if (!one) return std::unexpected(std::format("[{}] {}", index, one.error()));
        out[index] = *one;
    }
    return out;
}

}  // namespace

std::string_view name_of(Type type) noexcept { return row(type).name; }

std::optional<Type> type_named(std::string_view name) noexcept {
    for (const TypeRow& one : types)
        if (one.name == name) return one.type;
    return std::nullopt;
}

std::uint32_t size_of(Type type, std::size_t choices) noexcept { return type == Type::choice && choices > 256 ? 2 : row(type).size; }
std::uint32_t align_of(Type type, std::size_t choices) noexcept { return type == Type::choice && choices > 256 ? 2 : row(type).align; }
std::uint32_t lanes_of(Type type) noexcept { return row(type).lanes; }

void fill_defaults(const ComponentInfo& component, std::span<std::byte> bytes) noexcept {
    std::ranges::fill(bytes.first(std::min<std::size_t>(bytes.size(), component.size)), std::byte{0});
    for (const FieldInfo& field : component.fields)
        for (std::uint32_t index = 0; index < row(field.type).lanes; ++index) put(field, bytes, index, field.fallback[index]);
}

std::string to_json(const ComponentInfo& component, std::span<const std::byte> bytes) {
    std::string out = "{";
    for (const FieldInfo& field : component.fields) {
        if (out.size() > 1) out += ',';
        out += quoted(field.name) + ':';
        const std::uint32_t lanes = row(field.type).lanes;
        if (field.type == Type::boolean) {
            out += lane(field, bytes, 0) != 0 ? "true" : "false";
        } else if (field.type == Type::choice) {
            const auto index = static_cast<std::size_t>(lane(field, bytes, 0));
            out += index < field.choices.size() ? quoted(field.choices[index]) : std::string("null");
        } else if (lanes == 1) {
            out += number_text(lane(field, bytes, 0), field.type);
        } else {
            out += '[';
            for (std::uint32_t index = 0; index < lanes; ++index) out += (index ? "," : "") + number_text(lane(field, bytes, index), field.type);
            out += ']';
        }
    }
    return out + "}";
}

std::optional<Problem> from_json(const ComponentInfo& component, const mlibs::json::Node& object, std::span<std::byte> bytes, std::string_view at) {
    if (!object.is_object()) return Problem{std::string(at), std::format("a {} is an object of its fields", component.name)};
    std::vector<std::pair<const FieldInfo*, std::array<double, 4>>> read;
    for (const auto& [name, value] : object.members()) {
        const auto field = std::ranges::find(component.fields, std::string_view(name), &FieldInfo::name);
        const std::string pointer = std::format("{}/{}", at, name);
        if (field == component.fields.end()) {
            std::string known;
            for (const FieldInfo& one : component.fields) known += (known.empty() ? "" : ", ") + std::string(one.name);
            return Problem{pointer, std::format("{} has no field `{}` (its fields: {})", component.name, name, known)};
        }
        auto lanes = lanes_from(*field, value);
        if (!lanes) return Problem{pointer, std::format("{} {}", name, lanes.error())};
        read.emplace_back(&*field, *lanes);
    }
    for (const auto& [field, lanes] : read)
        for (std::uint32_t index = 0; index < row(field->type).lanes; ++index) put(*field, bytes, index, lanes[index]);
    return std::nullopt;
}

std::optional<std::string> check(const FieldInfo& field, const mlibs::json::Node& value) {
    auto lanes = lanes_from(field, value);
    if (!lanes) return std::format("{} {}", field.name, lanes.error());
    return std::nullopt;
}

std::vector<std::string_view> changed(const ComponentInfo& component, std::span<const std::byte> before, std::span<const std::byte> after) {
    std::vector<std::string_view> out;
    for (const FieldInfo& field : component.fields) {
        const std::size_t size = size_of(field.type, field.choices.size());
        if (!std::ranges::equal(before.subspan(field.offset, size), after.subspan(field.offset, size))) out.push_back(field.name);
    }
    return out;
}

// ---- Schema ------------------------------------------------------------------------------------------------------

std::expected<Schema, std::vector<std::string>> Schema::read(std::string_view snapshot, std::string_view file) {
    auto document = mlibs::json::Document::parse(snapshot, std::string(file));
    if (!document) return std::unexpected(std::vector<std::string>{document.error().text()});
    std::vector<std::string> problems;
    const auto root = document->root();
    if (const auto format = root["$format"].text(); format && *format != "schema@1")
        problems.push_back(std::format("{}: /$format is `{}`; this reads schema@1", file, *format));
    const auto value = root["schema"] ? root["schema"] : root;
    Schema schema;
    schema.module_ = value["module"].text().value_or("");
    schema.namespace_ = value["namespace"].text().value_or("");
    schema.generated_ = value["generated"].text().value_or("src");
    const auto components = value["components"];
    if (!components.is_object() || components.size() == 0) problems.push_back(std::format("{}: /schema/components: no component declared", file));
    for (const auto& [name, component] : components.members()) {
        const std::string at = std::format("{}: /schema/components/{}", file, name);
        Component declared{name, component["doc"].text().value_or(""), {}};
        if (!component["fields"].is_object() || component["fields"].size() == 0) problems.push_back(std::format("{}/fields: no field declared", at));
        for (const auto& [field_name, field] : component["fields"].members()) {
            const std::string where = std::format("{}/fields/{}", at, field_name);
            Declared one;
            one.name = field_name;
            const auto type_name = field.is_string() ? field.text() : field["type"].text();
            const auto type = type_name ? type_named(*type_name) : std::nullopt;
            if (!type) {
                problems.push_back(std::format("{}: `{}` is no type (bool, u8 … i64, f32, f64, vec2, vec3, vec4, quat, id, choice)", where,
                                               type_name.value_or("?")));
                continue;
            }
            one.type = *type;
            if (field.is_object()) {
                one.unit = field["unit"].text().value_or("");
                one.doc = field["doc"].text().value_or("");
                if (field["min"]) one.minimum = field["min"].number().value_or(-unbounded);
                if (field["max"]) one.maximum = field["max"].number().value_or(unbounded);
                for (const auto& word : field["values"].items()) one.choices.push_back(word.text().value_or(""));
            }
            if (one.type == Type::choice && one.choices.empty()) problems.push_back(std::format("{}: a choice names its words (`values`)", where));
            if (one.minimum > one.maximum) problems.push_back(std::format("{}: its least is above its most", where));
            if (field.is_object() && field["default"]) {
                FieldInfo probe{one.name, one.type, 0, {}, {}, one.minimum, one.maximum, {}, {}};
                std::vector<std::string_view> words(one.choices.begin(), one.choices.end());
                probe.choices = words;
                auto lanes = lanes_from(probe, field["default"]);
                if (!lanes) problems.push_back(std::format("{}/default: {}", where, lanes.error()));
                else one.fallback = *lanes;
            } else if (one.minimum > 0 && one.minimum != unbounded) {
                one.fallback.fill(one.minimum);  // a default within its range
            }
            declared.fields.push_back(std::move(one));
        }
        schema.declared_.push_back(std::move(declared));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    schema.lay_out();
    return schema;
}

void Schema::lay_out() {
    fields_.clear();
    choice_words_.clear();
    views_.clear();
    fields_.reserve(declared_.size());
    choice_words_.reserve(declared_.size());
    for (const Component& component : declared_) {
        auto& words = choice_words_.emplace_back();
        words.reserve(component.fields.size());
        for (const Declared& field : component.fields) words.emplace_back(field.choices.begin(), field.choices.end());
        // Largest alignment first, declaration order among equals: no padding between fields.
        std::vector<std::size_t> order(component.fields.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::stable_sort(order, std::greater{}, [&](std::size_t index) {
            return align_of(component.fields[index].type, component.fields[index].choices.size());
        });
        std::vector<std::uint32_t> offsets(component.fields.size());
        std::uint32_t at = 0, align = 1;
        for (const std::size_t index : order) {
            const Declared& field = component.fields[index];
            offsets[index] = at;
            at += size_of(field.type, field.choices.size());
            align = std::max(align, align_of(field.type, field.choices.size()));
        }
        auto& infos = fields_.emplace_back();
        infos.reserve(component.fields.size());
        for (std::size_t index = 0; index < component.fields.size(); ++index) {
            const Declared& field = component.fields[index];
            infos.push_back({field.name, field.type, offsets[index], field.unit, field.doc, field.minimum, field.maximum, field.fallback, words[index]});
        }
        const std::uint32_t size = (at + align - 1) / align * align;
        views_.push_back({component.name, component.doc, std::max<std::uint32_t>(size, align), align, infos});
    }
}

const ComponentInfo* Schema::find(std::string_view name) const noexcept {
    const auto found = std::ranges::find(views_, name, &ComponentInfo::name);
    return found == views_.end() ? nullptr : &*found;
}

namespace {

std::string number_literal(double value) {
    if (value == unbounded) return "mlibs::schema::unbounded";
    if (value == -unbounded) return "-mlibs::schema::unbounded";
    std::string text = std::format("{}", value);
    if (!text.contains('.') && !text.contains('e') && !text.contains("inf")) text += ".0";
    return text;
}

std::string cpp_string(std::string_view text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') out += '\\';
        out += letter;
    }
    return out + "\"";
}

}  // namespace

std::string Schema::emit_cpp(std::string_view source_name) const {
    std::string out = std::format(
        "// Generated by schema-gen from {} (mlibs.schema, D-388): do not edit; change the declaration and generate again.\n"
        "// Fields are laid out by alignment, largest first: nothing is padded between them, and the tail is an explicit,\n"
        "// zeroed array, so a value's bytes are its content.\n"
        "export module {}:schema;\n\nimport std;\nimport mlibs.schema;\n\nexport namespace {} {{\n",
        source_name, module_, namespace_);
    for (std::size_t component = 0; component < views_.size(); ++component) {
        const ComponentInfo& info = views_[component];
        if (!info.doc.empty()) out += std::format("\n// {}\n", info.doc);
        else out += '\n';
        out += std::format("struct {} {{\n", info.name);
        std::vector<const FieldInfo*> laid(info.fields.size());
        std::ranges::transform(info.fields, laid.begin(), [](const FieldInfo& field) { return &field; });
        std::ranges::stable_sort(laid, std::less{}, &FieldInfo::offset);
        std::uint32_t end = 0;
        for (const FieldInfo* field : laid) {
            std::string initial;
            const std::uint32_t lanes = lanes_of(field->type);
            const auto literal = [&](double value) {
                if (field->type == Type::boolean) return std::string(value != 0 ? "true" : "false");
                if (field->type == Type::f32 || lanes > 1) return std::format("{}f", number_literal(value));
                if (field->type == Type::f64) return number_literal(value);
                return std::format("{}", static_cast<std::int64_t>(value));
            };
            if (lanes == 1) {
                initial = literal(field->fallback[0]);
            } else {
                for (std::uint32_t lane = 0; lane < lanes; ++lane) initial += (lane ? ", " : "") + literal(field->fallback[lane]);
                initial = "{" + initial + "}";
            }
            std::string comment;
            if (!field->unit.empty()) comment = field->unit;
            if (!field->doc.empty()) comment += (comment.empty() ? "" : "; ") + std::string(field->doc);
            out += std::format("    {} {} = {};{}\n", cpp_of(*field), field->name, initial, comment.empty() ? "" : "  // " + comment);
            end = field->offset + size_of(field->type, field->choices.size());
        }
        if (info.size > end) out += std::format("    std::array<std::byte, {}> padding_{{}};\n", info.size - end);
        out += "};\n";
        out += std::format("static_assert(sizeof({}) == {} && alignof({}) == {} && std::is_trivially_copyable_v<{}>);\n", info.name, info.size,
                           info.name, info.align, info.name);
        // Its table.
        for (const FieldInfo& field : info.fields) {
            if (field.choices.empty()) continue;
            std::string words;
            for (const std::string_view word : field.choices) words += (words.empty() ? "" : ", ") + cpp_string(word);
            out += std::format("inline constexpr std::array<std::string_view, {}> {}_{}_values{{{}}};\n", field.choices.size(), info.name, field.name, words);
        }
        out += std::format("inline constexpr std::array<mlibs::schema::FieldInfo, {}> {}_fields{{{{\n", info.fields.size(), info.name);
        for (const FieldInfo& field : info.fields) {
            std::string fallback;
            for (const double value : field.fallback) fallback += (fallback.empty() ? "" : ", ") + number_literal(value);
            out += std::format("    {{{}, mlibs::schema::Type::{}, {}, {}, {}, {}, {}, {{{}}}, {}}},\n", cpp_string(field.name),
                               field.type == Type::boolean ? std::string("boolean") : field.type == Type::choice ? std::string("choice") : std::string(name_of(field.type)),
                               field.offset, cpp_string(field.unit), cpp_string(field.doc), number_literal(field.minimum),
                               number_literal(field.maximum), fallback,
                               field.choices.empty() ? std::string("{}") : std::format("{}_{}_values", info.name, field.name));
        }
        out += "}};\n";
        out += std::format("inline constexpr mlibs::schema::ComponentInfo {}_info{{{}, {}, {}, {}, {}_fields}};\n", info.name, cpp_string(info.name),
                           cpp_string(info.doc), info.size, info.align, info.name);
    }
    out += std::format("\n// Every component of {}, in the order declared.\ninline constexpr std::array<const mlibs::schema::ComponentInfo*, {}> components{{",
                       module_, views_.size());
    for (std::size_t index = 0; index < views_.size(); ++index) out += std::format("{}&{}_info", index ? ", " : "", views_[index].name);
    out += std::format("}};\n\n}}  // namespace {}\n", namespace_);
    return out;
}

std::string Schema::emit_declarations() const {
    std::string out = "// Generated by schema-gen (mlibs.schema): a component's value as TypeScript reads and writes it.\n";
    for (const ComponentInfo& info : views_) {
        if (!info.doc.empty()) out += std::format("/** {} */\n", info.doc);
        out += std::format("export interface {} {{\n", info.name);
        for (const FieldInfo& field : info.fields) {
            std::string type = "number";
            if (field.type == Type::boolean) type = "boolean";
            else if (field.type == Type::choice) {
                type.clear();
                for (const std::string_view word : field.choices) type += (type.empty() ? "" : " | ") + quoted(word);
            } else if (lanes_of(field.type) > 1) {
                type = "[";
                for (std::uint32_t lane = 0; lane < lanes_of(field.type); ++lane) type += lane ? ", number" : "number";
                type += "]";
            }
            std::string note;
            if (!field.unit.empty()) note = field.unit;
            if (!field.doc.empty()) note += (note.empty() ? "" : "; ") + std::string(field.doc);
            if (!note.empty()) out += std::format("    /** {} */\n", note);
            out += std::format("    {}?: {};\n", field.name, type);
        }
        out += "}\n";
    }
    return out;
}

}  // namespace mlibs::schema
