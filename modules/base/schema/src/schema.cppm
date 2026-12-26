// mlibs.schema — a structure declared once and read by everything that keeps, sends, compares or checks its values
// (D-388). A component's fields are declared in TypeScript (`<name>.schema.xdef.ts`, the kind `schema@1`); its
// generator (`schema-gen`, mlibs.schema.tool) writes a plain C++ struct laid out without padding, a table of its
// fields, and its TypeScript declarations. This package is what a reader takes: the table's form, a value to and from
// JSON with each problem at its pointer, a field's check (a parameter of an action), the fields two values differ in,
// and a schema read from its snapshot when a program has no generated C++.
//
//     game::Health health;                                           // generated: plain, trivially copyable
//     auto json = schema::to_json(game::Health_info, schema::bytes_of(health));
//     if (auto problem = schema::from_json(game::Health_info, node, schema::bytes_of(health))) …
//
// Fields are laid out by alignment, largest first, declaration order among equals: nothing is padded between them,
// and the tail to the alignment is an explicit, zeroed array, so a value's bytes are its content and a copy, a hash or
// a comparison of them is one of the value.
export module mlibs.schema;

import std;
import mlibs.json;

export namespace mlibs::schema {

// A field's type: scalars, vectors of float (lanes of f32), an entity's id (u64), and a choice among words (stored as
// its index: u8, or u16 past 256 words).
enum class Type : std::uint8_t { boolean, u8, i8, u16, i16, u32, i32, u64, i64, f32, f64, vec2, vec3, vec4, quat, id, choice };

[[nodiscard]] std::string_view name_of(Type type) noexcept;
[[nodiscard]] std::optional<Type> type_named(std::string_view name) noexcept;
// A field's bytes, alignment and lanes (`choices`: the words of a choice).
[[nodiscard]] std::uint32_t size_of(Type type, std::size_t choices = 0) noexcept;
[[nodiscard]] std::uint32_t align_of(Type type, std::size_t choices = 0) noexcept;
[[nodiscard]] std::uint32_t lanes_of(Type type) noexcept;

inline constexpr double unbounded = std::numeric_limits<double>::infinity();

struct FieldInfo {
    std::string_view name;
    Type type = Type::f32;
    std::uint32_t offset = 0;
    std::string_view unit, doc;
    double minimum = -unbounded, maximum = unbounded;  // within the type's own range; for each lane
    std::array<double, 4> fallback{};                  // its default, lane by lane (a choice: the word's index)
    std::span<const std::string_view> choices;         // a choice's words
};

struct ComponentInfo {
    std::string_view name, doc;
    std::uint32_t size = 0, align = 1;
    std::span<const FieldInfo> fields;  // in the order they were declared
};

// A value's bytes (a generated struct is trivially copyable).
template <class T>
    requires std::is_trivially_copyable_v<T>
[[nodiscard]] std::span<std::byte> bytes_of(T& value) noexcept {
    return std::as_writable_bytes(std::span(&value, 1));
}
template <class T>
    requires std::is_trivially_copyable_v<T>
[[nodiscard]] std::span<const std::byte> bytes_of(const T& value) noexcept {
    return std::as_bytes(std::span(&value, 1));
}

// What is wrong with a value, where (the JSON pointer of the field, below `at`).
struct Problem {
    std::string pointer, text;
};

// Each field's default written into `bytes` (the component's size), the tail zeroed.
void fill_defaults(const ComponentInfo& component, std::span<std::byte> bytes) noexcept;
// A value as JSON: an object of its fields in their declared order; a vector an array; a choice its word.
[[nodiscard]] std::string to_json(const ComponentInfo& component, std::span<const std::byte> bytes);
// `object` read into `bytes`: a field it lacks keeps what the bytes hold; a member no field has, a value of another
// type, one out of range or past the type is a problem at its pointer (`at` + `/field`), and nothing is written.
[[nodiscard]] std::optional<Problem> from_json(const ComponentInfo& component, const mlibs::json::Node& object, std::span<std::byte> bytes,
                                               std::string_view at = "");
// Why `value` is not a value of the field (an action's parameter checked before it runs); nothing when it is.
[[nodiscard]] std::optional<std::string> check(const FieldInfo& field, const mlibs::json::Node& value);
// The fields whose bytes differ, in their declared order.
[[nodiscard]] std::vector<std::string_view> changed(const ComponentInfo& component, std::span<const std::byte> before,
                                                    std::span<const std::byte> after);

// A field as it is declared, before it is laid out.
struct Declared {
    std::string name, unit, doc;
    Type type = Type::f32;
    double minimum = -unbounded, maximum = unbounded;
    std::array<double, 4> fallback{};
    std::vector<std::string> choices;
};

// A schema read from its snapshot (`{"$format":"schema@1","schema":{…}}`), laid out, its components viewed as the
// generated tables are. Movable, not copyable: the views point into it.
class Schema {
public:
    struct Component {
        std::string name, doc;
        std::vector<Declared> fields;
    };

    // Error: every problem, each with its pointer (`/schema/components/Health/fields/current/max`).
    [[nodiscard]] static std::expected<Schema, std::vector<std::string>> read(std::string_view snapshot, std::string_view file);

    Schema(Schema&&) noexcept = default;
    Schema& operator=(Schema&&) noexcept = default;
    Schema(const Schema&) = delete;
    Schema& operator=(const Schema&) = delete;

    [[nodiscard]] std::string_view module() const noexcept { return module_; }
    [[nodiscard]] std::string_view name_space() const noexcept { return namespace_; }
    [[nodiscard]] std::string_view generated() const noexcept { return generated_; }
    [[nodiscard]] std::span<const ComponentInfo> components() const noexcept { return views_; }
    [[nodiscard]] const ComponentInfo* find(std::string_view name) const noexcept;

    // The generated C++ partition `<module>:schema` (each component a struct and its `<Name>_info`) and its TypeScript
    // declarations. A reader without the C++ reads the snapshot (`read`): the layout is the same.
    [[nodiscard]] std::string emit_cpp(std::string_view source_name) const;
    [[nodiscard]] std::string emit_declarations() const;

private:
    Schema() = default;
    void lay_out();

    std::string module_, namespace_, generated_;
    std::vector<Component> declared_;
    std::vector<std::vector<FieldInfo>> fields_;
    std::vector<std::vector<std::vector<std::string_view>>> choice_words_;
    std::vector<ComponentInfo> views_;
};

}  // namespace mlibs::schema
