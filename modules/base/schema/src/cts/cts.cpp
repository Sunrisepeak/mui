// mlibs.schema.cts — the round trip a table promises (see cts.cppm).
module mlibs.schema.cts;

import std;
import mlibs.cts;
import mlibs.json;
import mlibs.schema;

namespace mlibs::schema::cts {

namespace {

using mlibs::cts::Check;
using mlibs::cts::Level;

std::vector<std::byte> defaults_of(const ComponentInfo& component) {
    std::vector<std::byte> bytes(component.size);
    fill_defaults(component, bytes);
    return bytes;
}

// The bounds a field holds: its own where it says them, else its type's (a whole number's range); none for a float
// without bounds of its own, a boolean, an id or a choice.
std::optional<std::pair<double, double>> bounds_of(const FieldInfo& field) {
    const auto own = [&](double least, double most) {
        return std::pair{std::isfinite(field.minimum) ? std::max(field.minimum, least) : least, std::isfinite(field.maximum) ? std::min(field.maximum, most) : most};
    };
    switch (field.type) {
        case Type::u8: return own(0, 255);
        case Type::i8: return own(-128, 127);
        case Type::u16: return own(0, 65535);
        case Type::i16: return own(-32768, 32767);
        case Type::u32: return own(0, 4294967295.0);
        case Type::i32: return own(-2147483648.0, 2147483647.0);
        case Type::f64:
            if (!std::isfinite(field.minimum) && !std::isfinite(field.maximum)) return std::nullopt;
            return own(-std::numeric_limits<double>::max(), std::numeric_limits<double>::max());
        case Type::f32:
        case Type::vec2:
        case Type::vec3:
        case Type::vec4:
            if (!std::isfinite(field.minimum) && !std::isfinite(field.maximum)) return std::nullopt;
            return own(-static_cast<double>(std::numeric_limits<float>::max()), static_cast<double>(std::numeric_limits<float>::max()));
        default: return std::nullopt;
    }
}

// A value of the field at `number`, as JSON (a vector: every lane).
std::string value_text(const FieldInfo& field, double number) {
    const std::string one = std::format("{}", number);
    switch (field.type) {
        case Type::vec2: return std::format("[{0},{0}]", one);
        case Type::vec3: return std::format("[{0},{0},{0}]", one);
        case Type::vec4: return std::format("[{0},{0},{0},{0}]", one);
        default: return one;
    }
}

// A value of another type than the field's.
std::string wrong_text(const FieldInfo& field) {
    switch (field.type) {
        case Type::boolean: return "3";
        case Type::choice: return R"("no-such-word")";
        default: return R"("a word")";
    }
}

std::optional<Problem> read_into(const ComponentInfo& component, std::string_view text, std::span<std::byte> bytes) {
    const auto document = mlibs::json::Document::parse(text, "value");
    if (!document) return Problem{"", document.error().text()};
    return from_json(component, document->root(), bytes, "");
}

}  // namespace

void declare_roundtrip(std::span<const ComponentInfo> components, mlibs::cts::Against who, std::source_location at) {
    mlibs::cts::against(
        std::move(who),
        [components, at] {
            const std::string of(roundtrip_contract);
            mlibs::cts::declare({.id = "schema.defaults.roundtrip", .contract = of, .level = Level::exact, .body = [components](Check& check) {
                                     for (const ComponentInfo& component : components) {
                                         const auto defaults = defaults_of(component);
                                         const std::string text = to_json(component, defaults);
                                         std::vector<std::byte> again(component.size);
                                         const auto problem = read_into(component, text, again);
                                         check.that(!problem, std::format("`{}`'s defaults read back ({})", component.name, problem ? problem->text : ""));
                                         check.that(again == defaults, std::format("`{}`: its defaults as JSON and back, the same bytes", component.name));
                                         check.equal(to_json(component, again), text, std::format("`{}`: and the same JSON", component.name));
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "schema.fields.bounds", .contract = of, .level = Level::exact, .body = [components](Check& check) {
                                     for (const ComponentInfo& component : components)
                                         for (const FieldInfo& field : component.fields) {
                                             const auto bounds = bounds_of(field);
                                             if (!bounds) continue;
                                             auto bytes = defaults_of(component);
                                             const auto kept = bytes;
                                             for (const double edge : {bounds->first, bounds->second}) {
                                                 const auto taken = read_into(component, std::format(R"({{"{}":{}}})", field.name, value_text(field, edge)), bytes);
                                                 check.that(!taken, std::format("`{}.{}` takes {} ({})", component.name, field.name, edge, taken ? taken->text : ""));
                                             }
                                             bytes = kept;
                                             // Past its own bound where it says one (or a whole number's type), else under its least.
                                             const bool above = std::isfinite(field.maximum) || (field.type != Type::f32 && field.type != Type::f64 && field.type != Type::vec2 &&
                                                                                                  field.type != Type::vec3 && field.type != Type::vec4);
                                             const double past = above ? bounds->second + std::max(1.0, std::abs(bounds->second)) : bounds->first - std::max(1.0, std::abs(bounds->first));
                                             const auto refused = read_into(component, std::format(R"({{"{}":{}}})", field.name, value_text(field, past)), bytes);
                                             check.that(refused && refused->pointer.starts_with(std::format("/{}", field.name)),
                                                        std::format("`{}.{}` refuses {} at its pointer", component.name, field.name, past));
                                             check.that(bytes == kept, std::format("`{}.{}`: refused, nothing written", component.name, field.name));
                                         }
                                 }},
                                at);
            mlibs::cts::declare({.id = "schema.member.unknown", .contract = of, .level = Level::exact, .body = [components](Check& check) {
                                     for (const ComponentInfo& component : components) {
                                         auto bytes = defaults_of(component);
                                         const auto kept = bytes;
                                         const auto refused = read_into(component, R"({"no_such_field":1})", bytes);
                                         check.that(refused && refused->pointer == "/no_such_field", std::format("`{}`: a member no field has, at its pointer", component.name));
                                         check.that(bytes == kept, std::format("`{}`: nothing written", component.name));
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "schema.fields.changed", .contract = of, .level = Level::exact, .body = [components](Check& check) {
                                     for (const ComponentInfo& component : components)
                                         for (const FieldInfo& field : component.fields) {
                                             if (field.type == Type::boolean || field.type == Type::choice || field.type == Type::id || field.type == Type::quat) continue;
                                             const auto before = defaults_of(component);
                                             auto after = before;
                                             const auto bounds = bounds_of(field).value_or(std::pair{-1e6, 1e6});
                                             const double other = before.empty() ? 1 : (bounds.first <= 1 && 1 <= bounds.second && field.fallback[0] != 1 ? 1 : bounds.first);
                                             if (read_into(component, std::format(R"({{"{}":{}}})", field.name, value_text(field, other)), after)) continue;
                                             const auto differ = changed(component, before, after);
                                             check.that(differ == std::vector<std::string_view>{field.name} || (differ.empty() && after == before),
                                                        std::format("`{}.{}` set: the one field changed", component.name, field.name));
                                         }
                                 }},
                                at);
            mlibs::cts::declare({.id = "schema.check.typed", .contract = of, .level = Level::exact, .body = [components](Check& check) {
                                     for (const ComponentInfo& component : components) {
                                         const auto defaults = defaults_of(component);
                                         const auto values = mlibs::json::Document::parse(to_json(component, defaults), "defaults");
                                         if (!check.that(values.has_value(), std::format("`{}`'s defaults are JSON", component.name))) continue;
                                         for (const FieldInfo& field : component.fields) {
                                             const auto own = schema::check(field, values->root()[field.name]);
                                             check.that(!own, std::format("`{}.{}` checks its default ({})", component.name, field.name, own.value_or("")));
                                             const auto wrong = mlibs::json::Document::parse(wrong_text(field), "wrong");
                                             check.that(schema::check(field, wrong->root()).has_value(), std::format("`{}.{}` refuses {}", component.name, field.name, wrong_text(field)));
                                         }
                                     }
                                 }},
                                at);
        },
        at);
}

}  // namespace mlibs::schema::cts
