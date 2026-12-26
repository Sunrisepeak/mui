// mlibs.expr:program — the tree compiled to typed instructions and run in batches (see program.cppm).
module mlibs.expr;

import std;
import mlibs.names;
import :ast;
import :parse;
import :program;

namespace mlibs::expr {

enum class Program::Code : std::uint8_t {
    push_integer, push_real, load, to_real,
    negate_integer, negate_real, invert,
    add_integer, subtract_integer, multiply_integer, divide_integer, remainder_integer,
    add_real, subtract_real, multiply_real, divide_real,
    less_integer, less_equal_integer, greater_integer, greater_equal_integer, equal_integer, not_equal_integer,
    less_real, less_equal_real, greater_real, greater_equal_real, equal_real, not_equal_real,
    both, either, select,
    min_integer, max_integer, min_real, max_real, abs_integer, abs_real, floor_real, ceil_real, round_real, sqrt_real, truncate_real,
    keep, store_integer, store_real,
};

namespace {

using Code = Program::Code;
using Instruction = Program::Instruction;

enum class Type : std::uint8_t { boolean, integer, real };

constexpr std::size_t most_writes = 64;
constexpr std::size_t most_depth = 256;

bool is_integer_kind(Kind kind) noexcept { return kind != Kind::f32 && kind != Kind::f64 && kind != Kind::boolean; }

std::size_t size_of(Kind kind) noexcept {
    switch (kind) {
        case Kind::boolean: case Kind::i8: case Kind::u8: return 1;
        case Kind::i16: case Kind::u16: return 2;
        case Kind::i32: case Kind::u32: case Kind::f32: return 4;
        case Kind::i64: case Kind::u64: case Kind::f64: return 8;
    }
    return 8;
}

// The tree to instructions, each node typed.
class Compiler {
public:
    Compiler(std::span<const Field> fields, std::string_view self, std::vector<Instruction>& code) : fields_(fields), self_(self), code_(code) {}

    std::expected<Type, Diagnostic> compile(const Node& node) {
        switch (node.op) {
            case Op::literal: return literal(node);
            case Op::ref:
            case Op::member: return load(node);
            case Op::neg: {
                auto operand = numeric(*node.args[0]);
                if (!operand) return operand;
                emit(*operand == Type::integer ? Code::negate_integer : Code::negate_real, 0);
                return *operand;
            }
            case Op::not_: {
                auto operand = condition(*node.args[0]);
                if (!operand) return operand;
                emit(Code::invert, 0);
                return Type::boolean;
            }
            case Op::add: case Op::sub: case Op::mul: case Op::div: case Op::mod: return arithmetic(node);
            case Op::lt: case Op::le: case Op::gt: case Op::ge: case Op::eq: case Op::ne: return comparison(node);
            case Op::and_:
            case Op::or_: {
                for (const auto& argument : node.args)
                    if (auto side = condition(*argument); !side) return side;
                emit(node.op == Op::and_ ? Code::both : Code::either, -1);
                return Type::boolean;
            }
            case Op::select: return choice(node);
            case Op::call: return call(node);
            default:
                return refuse(node, std::format("`{}` is not a program's: a program reads numbers and booleans", name(node.op)),
                              "write arithmetic, comparisons, `&&`, `||`, `?:` and the functions min, max, clamp, abs, floor, ceil, round, sqrt, int, double");
        }
    }
    // The value on the stack as a number of `want`'s type (an integer made a double where a double is wanted).
    void convert(Type have, Type want) {
        if (have == Type::integer && want == Type::real) emit(Code::to_real, 0);
    }
    [[nodiscard]] std::optional<std::size_t> field(std::string_view name) const {
        for (std::size_t index = 0; index < fields_.size(); ++index)
            if (fields_[index].name == name) return index;
        return std::nullopt;
    }
    [[nodiscard]] std::string nearest(std::string_view name) const {
        std::vector<std::string_view> all;
        for (const Field& one : fields_) all.push_back(one.name);
        return mlibs::names::nearest(name, all);
    }
    void emit(Code code, int effect, Instruction instruction = {}) {
        instruction.code = code;
        code_.push_back(instruction);
        height_ += effect;
        depth_ = std::max(depth_, static_cast<std::size_t>(std::max(height_, 0)));
    }
    [[nodiscard]] std::size_t depth() const noexcept { return depth_; }
    std::vector<std::string> reads;

    static std::unexpected<Diagnostic> refuse(const Node& node, std::string message, std::string hint = {}) {
        return std::unexpected(Diagnostic{.at = node.at, .line = 0, .column = 0, .message = std::move(message), .hint = std::move(hint)});
    }

private:
    std::expected<Type, Diagnostic> literal(const Node& node) {
        switch (node.value.type()) {
            case Scalar::Type::boolean: emit(Code::push_integer, 1, {.integer = node.value.as_bool() ? 1 : 0}); return Type::boolean;
            case Scalar::Type::integer: emit(Code::push_integer, 1, {.integer = node.value.as_int()}); return Type::integer;
            case Scalar::Type::real: emit(Code::push_real, 1, {.real = node.value.as_double()}); return Type::real;
            default: return refuse(node, "a program reads numbers and booleans, not a string or null");
        }
    }
    std::expected<Type, Diagnostic> load(const Node& node) {
        // A field named with a dot (`crate.y`: a record of records, flattened) is read as written.
        std::string dotted;
        if (node.op == Op::member && node.args[0]->op == Op::ref && node.args[0]->name != self_) {
            dotted = std::format("{}.{}", node.args[0]->name, node.name);
            if (!field(dotted))
                return refuse(node, std::format("`{}` is no field, and `.{}` reads the fields of `{}` ({})", dotted, node.name, self_, nearest(dotted)),
                              std::format("write `{}.{}`", self_, node.name));
        } else if (node.op == Op::member && node.args[0]->op != Op::ref) {
            return refuse(node, std::format("`.{}`: a program reads the fields of `{}`", node.name, self_), std::format("write `{}.{}`", self_, node.name));
        }
        if (node.op == Op::ref && node.name == self_) return refuse(node, std::format("`{}` is the whole value: read one of its fields", self_), std::format("write `{}.<field>`", self_));
        const auto found = field(dotted.empty() ? node.name : dotted);
        if (!found) return refuse(node, std::format("`{}` is no field ({})", node.name, nearest(node.name)));
        const Field& one = fields_[*found];
        reads.push_back(one.name);
        emit(Code::load, 1, {.kind = one.kind, .offset = static_cast<std::uint32_t>(one.offset)});
        if (one.kind == Kind::boolean) return Type::boolean;
        return is_integer_kind(one.kind) ? Type::integer : Type::real;
    }
    std::expected<Type, Diagnostic> numeric(const Node& node) {
        auto type = compile(node);
        if (type && *type == Type::boolean) return refuse(node, "a number is wanted here, not a condition", "compare it, or choose with `?:`");
        return type;
    }
    std::expected<Type, Diagnostic> condition(const Node& node) {
        auto type = compile(node);
        if (type && *type != Type::boolean) return refuse(node, "a condition is wanted here, not a number", "compare it: `x > 0`");
        return type;
    }
    // Two numbers of one type: a double if either is.
    std::expected<Type, Diagnostic> pair(const Node& left, const Node& right) {
        const std::size_t start = code_.size();
        auto one = numeric(left);
        if (!one) return one;
        const std::size_t middle = code_.size();
        auto other = numeric(right);
        if (!other) return other;
        if (*one == *other) return *one;
        if (*one == Type::integer) code_.insert(code_.begin() + static_cast<std::ptrdiff_t>(middle), Instruction{.code = Code::to_real});
        else emit(Code::to_real, 0);
        (void)start;
        return Type::real;
    }
    std::expected<Type, Diagnostic> arithmetic(const Node& node) {
        auto type = pair(*node.args[0], *node.args[1]);
        if (!type) return type;
        const bool integer = *type == Type::integer;
        if (node.op == Op::mod && !integer) return refuse(node, "`%` is an integer's remainder", "make both sides integers with int()");
        static constexpr std::array<std::pair<Op, std::pair<Code, Code>>, 5> codes{{{Op::add, {Code::add_integer, Code::add_real}},
                                                                                    {Op::sub, {Code::subtract_integer, Code::subtract_real}},
                                                                                    {Op::mul, {Code::multiply_integer, Code::multiply_real}},
                                                                                    {Op::div, {Code::divide_integer, Code::divide_real}},
                                                                                    {Op::mod, {Code::remainder_integer, Code::remainder_integer}}}};
        const auto found = std::ranges::find(codes, node.op, &std::pair<Op, std::pair<Code, Code>>::first);
        emit(integer ? found->second.first : found->second.second, -1);
        return *type;
    }
    std::expected<Type, Diagnostic> comparison(const Node& node) {
        const std::size_t start = code_.size();
        auto left = compile(*node.args[0]);
        if (!left) return left;
        if (*left == Type::boolean) {
            if (node.op != Op::eq && node.op != Op::ne) return refuse(node, "conditions are equal or not; only numbers are ordered");
            auto right = condition(*node.args[1]);
            if (!right) return right;
            emit(node.op == Op::eq ? Code::equal_integer : Code::not_equal_integer, -1);
            return Type::boolean;
        }
        code_.resize(start);
        height_ -= 1;
        auto type = pair(*node.args[0], *node.args[1]);
        if (!type) return type;
        const bool integer = *type == Type::integer;
        static constexpr std::array<std::pair<Op, std::pair<Code, Code>>, 6> codes{{{Op::lt, {Code::less_integer, Code::less_real}},
                                                                                    {Op::le, {Code::less_equal_integer, Code::less_equal_real}},
                                                                                    {Op::gt, {Code::greater_integer, Code::greater_real}},
                                                                                    {Op::ge, {Code::greater_equal_integer, Code::greater_equal_real}},
                                                                                    {Op::eq, {Code::equal_integer, Code::equal_real}},
                                                                                    {Op::ne, {Code::not_equal_integer, Code::not_equal_real}}}};
        const auto found = std::ranges::find(codes, node.op, &std::pair<Op, std::pair<Code, Code>>::first);
        emit(integer ? found->second.first : found->second.second, -1);
        return Type::boolean;
    }
    std::expected<Type, Diagnostic> choice(const Node& node) {
        if (auto test = condition(*node.args[0]); !test) return test;
        const std::size_t start = code_.size();
        const int height = height_;
        auto then = compile(*node.args[1]);
        if (!then) return then;
        const std::size_t middle = code_.size();
        auto otherwise = compile(*node.args[2]);
        if (!otherwise) return otherwise;
        if (*then != *otherwise) {
            if (*then == Type::boolean || *otherwise == Type::boolean) return refuse(node, "both branches are numbers, or both conditions");
            if (*then == Type::integer) code_.insert(code_.begin() + static_cast<std::ptrdiff_t>(middle), Instruction{.code = Code::to_real});
            else emit(Code::to_real, 0);
        }
        (void)start, (void)height;
        emit(Code::select, -2);
        return *then == *otherwise ? *then : Type::real;
    }
    std::expected<Type, Diagnostic> call(const Node& node) {
        const auto arguments = [&](std::size_t count) -> std::optional<std::unexpected<Diagnostic>> {
            if (node.args.size() != count) return refuse(node, std::format("`{}` takes {} argument{}", node.name, count, count == 1 ? "" : "s"));
            return std::nullopt;
        };
        if (node.name == "min" || node.name == "max") {
            if (auto wrong = arguments(2)) return *wrong;
            auto type = pair(*node.args[0], *node.args[1]);
            if (!type) return type;
            const bool integer = *type == Type::integer;
            emit(node.name == "min" ? (integer ? Code::min_integer : Code::min_real) : (integer ? Code::max_integer : Code::max_real), -1);
            return *type;
        }
        if (node.name == "clamp") {
            if (auto wrong = arguments(3)) return *wrong;
            // max(x, low) then min(…, high), each pair of one type.
            auto low = pair(*node.args[0], *node.args[1]);
            if (!low) return low;
            emit(*low == Type::integer ? Code::max_integer : Code::max_real, -1);
            const std::size_t middle = code_.size();
            auto high = numeric(*node.args[2]);
            if (!high) return high;
            Type type = *low;
            if (*low != *high) {
                if (*low == Type::integer) code_.insert(code_.begin() + static_cast<std::ptrdiff_t>(middle), Instruction{.code = Code::to_real});
                else emit(Code::to_real, 0);
                type = Type::real;
            }
            emit(type == Type::integer ? Code::min_integer : Code::min_real, -1);
            return type;
        }
        if (node.name == "abs") {
            if (auto wrong = arguments(1)) return *wrong;
            auto type = numeric(*node.args[0]);
            if (!type) return type;
            emit(*type == Type::integer ? Code::abs_integer : Code::abs_real, 0);
            return *type;
        }
        if (node.name == "floor" || node.name == "ceil" || node.name == "round" || node.name == "sqrt" || node.name == "double") {
            if (auto wrong = arguments(1)) return *wrong;
            auto type = numeric(*node.args[0]);
            if (!type) return type;
            convert(*type, Type::real);
            if (node.name == "floor") emit(Code::floor_real, 0);
            else if (node.name == "ceil") emit(Code::ceil_real, 0);
            else if (node.name == "round") emit(Code::round_real, 0);
            else if (node.name == "sqrt") emit(Code::sqrt_real, 0);
            return Type::real;
        }
        if (node.name == "int") {
            if (auto wrong = arguments(1)) return *wrong;
            auto type = numeric(*node.args[0]);
            if (!type) return type;
            if (*type == Type::real) emit(Code::truncate_real, 0);
            return Type::integer;
        }
        static constexpr std::array<std::string_view, 9> machine_dependent{"sin", "cos", "tan", "exp", "log", "pow", "atan", "atan2", "hypot"};
        if (std::ranges::contains(machine_dependent, node.name))
            return refuse(node, std::format("`{}` differs between machines' libraries: a program is the same everywhere", node.name),
                          "precompute a table, or take it from a curve");
        return refuse(node, std::format("`{}` is no function of a program", node.name), "min, max, clamp, abs, floor, ceil, round, sqrt, int, double");
    }

    std::span<const Field> fields_;
    std::string_view self_;
    std::vector<Instruction>& code_;
    int height_ = 0;
    std::size_t depth_ = 0;
};

template <class Number>
Number read_as(const std::byte* at) noexcept {
    Number value;
    std::memcpy(&value, at, sizeof value);
    return value;
}
template <class Number>
void write_as(std::byte* at, Number value) noexcept {
    std::memcpy(at, &value, sizeof value);
}
template <class Number>
Number saturated(std::int64_t value) noexcept {
    if constexpr (std::is_unsigned_v<Number>) {
        if (value < 0) return 0;
        if (static_cast<std::uint64_t>(value) > std::numeric_limits<Number>::max()) return std::numeric_limits<Number>::max();
        return static_cast<Number>(value);
    } else {
        return static_cast<Number>(std::clamp<std::int64_t>(value, std::numeric_limits<Number>::min(), std::numeric_limits<Number>::max()));
    }
}
std::int64_t toward_zero(double value) noexcept {
    if (value != value) return 0;
    if (value >= 9223372036854775807.0) return std::numeric_limits<std::int64_t>::max();
    if (value <= -9223372036854775808.0) return std::numeric_limits<std::int64_t>::min();
    return static_cast<std::int64_t>(value);
}
std::int64_t wrap(std::uint64_t value) noexcept { return static_cast<std::int64_t>(value); }

}  // namespace

std::string_view name_of(Kind kind) noexcept {
    constexpr std::array<std::string_view, 11> names{"bool", "i8", "i16", "i32", "i64", "u8", "u16", "u32", "u64", "f32", "f64"};
    return names[static_cast<std::size_t>(kind)];
}

std::expected<Program, Diagnostic> Program::compile(std::span<const Field> fields, std::span<const Assignment> writes, std::string_view self) {
    Program out;
    if (writes.size() > most_writes)
        return std::unexpected(Diagnostic{.at = 0, .line = 0, .column = 0, .message = std::format("a program writes at most {} fields", most_writes), .hint = "split it in two"});
    Compiler compiler(fields, self, out.code_);
    struct Target {
        std::size_t field;
        Type type;
    };
    std::vector<Target> targets;
    for (std::size_t index = 0; index < writes.size(); ++index) {
        const Assignment& write = writes[index];
        const Node& root = write.value.node();
        const auto found = compiler.field(write.field);
        if (!found) return Compiler::refuse(root, std::format("`{}` is no field to write ({})", write.field, compiler.nearest(write.field)));
        if (std::ranges::contains(targets, *found, &Target::field)) return Compiler::refuse(root, std::format("`{}` is written twice", write.field), "write it once");
        if (root.height > static_cast<std::uint32_t>(max_depth))
            return Compiler::refuse(root, std::format("nested deeper than {} levels", max_depth), "split it into simpler expressions");
        auto type = compiler.compile(root);
        if (!type) return std::unexpected(type.error());
        const Field& field = fields[*found];
        if (field.kind == Kind::boolean && *type != Type::boolean)
            return Compiler::refuse(root, std::format("`{}` is a boolean: it takes a condition", field.name), "compare: `x > 0`");
        if (field.kind != Kind::boolean && *type == Type::boolean)
            return Compiler::refuse(root, std::format("`{}` is a number: it takes a number, not a condition", field.name), "choose with `?:`");
        compiler.emit(Code::keep, -1, {.offset = static_cast<std::uint32_t>(index)});
        targets.push_back({*found, *type});
        out.writes_.push_back(field.name);
    }
    // Every write after every read: the value as it was.
    for (std::size_t index = 0; index < targets.size(); ++index) {
        const Field& field = fields[targets[index].field];
        out.code_.push_back({.code = targets[index].type == Type::real ? Code::store_real : Code::store_integer, .kind = field.kind,
                             .offset = static_cast<std::uint32_t>(field.offset), .integer = static_cast<std::int64_t>(index)});
    }
    if (compiler.depth() > most_depth)
        return std::unexpected(Diagnostic{.at = 0, .line = 0, .column = 0, .message = std::format("a program's stack goes deeper than {}", most_depth), .hint = "split it"});
    out.depth_ = compiler.depth();
    out.temporaries_ = targets.size();
    out.reads_ = std::move(compiler.reads);
    std::ranges::sort(out.reads_);
    out.reads_.erase(std::ranges::unique(out.reads_).begin(), out.reads_.end());
    return out;
}

void Program::run(std::span<std::byte> values, std::size_t stride) const noexcept {
    union Slot {
        std::int64_t integer;
        double real;
    };
    std::array<Slot, most_depth> stack{};
    std::array<Slot, most_writes> kept{};
    if (stride == 0) return;
    const std::size_t count = values.size() / stride;
    for (std::size_t value = 0; value < count; ++value) {
        std::byte* base = values.data() + value * stride;
        std::size_t top = 0;  // the next free slot
        for (const Instruction& instruction : code_) {
            Slot* slots = stack.data();
            switch (instruction.code) {
                case Code::push_integer: slots[top++].integer = instruction.integer; break;
                case Code::push_real: slots[top++].real = instruction.real; break;
                case Code::load: {
                    const std::byte* at = base + instruction.offset;
                    Slot& slot = slots[top++];
                    switch (instruction.kind) {
                        case Kind::boolean: slot.integer = read_as<std::uint8_t>(at) != 0 ? 1 : 0; break;
                        case Kind::i8: slot.integer = read_as<std::int8_t>(at); break;
                        case Kind::i16: slot.integer = read_as<std::int16_t>(at); break;
                        case Kind::i32: slot.integer = read_as<std::int32_t>(at); break;
                        case Kind::i64: slot.integer = read_as<std::int64_t>(at); break;
                        case Kind::u8: slot.integer = read_as<std::uint8_t>(at); break;
                        case Kind::u16: slot.integer = read_as<std::uint16_t>(at); break;
                        case Kind::u32: slot.integer = read_as<std::uint32_t>(at); break;
                        case Kind::u64: slot.integer = wrap(read_as<std::uint64_t>(at)); break;
                        case Kind::f32: slot.real = read_as<float>(at); break;
                        case Kind::f64: slot.real = read_as<double>(at); break;
                    }
                    break;
                }
                case Code::to_real: slots[top - 1].real = static_cast<double>(slots[top - 1].integer); break;
                case Code::negate_integer: slots[top - 1].integer = wrap(0 - static_cast<std::uint64_t>(slots[top - 1].integer)); break;
                case Code::negate_real: slots[top - 1].real = -slots[top - 1].real; break;
                case Code::invert: slots[top - 1].integer = slots[top - 1].integer ? 0 : 1; break;
                case Code::add_integer: --top, slots[top - 1].integer = wrap(static_cast<std::uint64_t>(slots[top - 1].integer) + static_cast<std::uint64_t>(slots[top].integer)); break;
                case Code::subtract_integer: --top, slots[top - 1].integer = wrap(static_cast<std::uint64_t>(slots[top - 1].integer) - static_cast<std::uint64_t>(slots[top].integer)); break;
                case Code::multiply_integer: --top, slots[top - 1].integer = wrap(static_cast<std::uint64_t>(slots[top - 1].integer) * static_cast<std::uint64_t>(slots[top].integer)); break;
                case Code::divide_integer: {
                    --top;
                    const std::int64_t left = slots[top - 1].integer, right = slots[top].integer;
                    slots[top - 1].integer = right == 0 ? 0 : (right == -1 ? wrap(0 - static_cast<std::uint64_t>(left)) : left / right);
                    break;
                }
                case Code::remainder_integer: {
                    --top;
                    const std::int64_t left = slots[top - 1].integer, right = slots[top].integer;
                    slots[top - 1].integer = right == 0 || right == -1 ? 0 : left % right;
                    break;
                }
                case Code::add_real: --top, slots[top - 1].real = slots[top - 1].real + slots[top].real; break;
                case Code::subtract_real: --top, slots[top - 1].real = slots[top - 1].real - slots[top].real; break;
                case Code::multiply_real: --top, slots[top - 1].real = slots[top - 1].real * slots[top].real; break;
                case Code::divide_real: --top, slots[top - 1].real = slots[top - 1].real / slots[top].real; break;
                case Code::less_integer: --top, slots[top - 1].integer = slots[top - 1].integer < slots[top].integer; break;
                case Code::less_equal_integer: --top, slots[top - 1].integer = slots[top - 1].integer <= slots[top].integer; break;
                case Code::greater_integer: --top, slots[top - 1].integer = slots[top - 1].integer > slots[top].integer; break;
                case Code::greater_equal_integer: --top, slots[top - 1].integer = slots[top - 1].integer >= slots[top].integer; break;
                case Code::equal_integer: --top, slots[top - 1].integer = slots[top - 1].integer == slots[top].integer; break;
                case Code::not_equal_integer: --top, slots[top - 1].integer = slots[top - 1].integer != slots[top].integer; break;
                case Code::less_real: --top, slots[top - 1].integer = slots[top - 1].real < slots[top].real; break;
                case Code::less_equal_real: --top, slots[top - 1].integer = slots[top - 1].real <= slots[top].real; break;
                case Code::greater_real: --top, slots[top - 1].integer = slots[top - 1].real > slots[top].real; break;
                case Code::greater_equal_real: --top, slots[top - 1].integer = slots[top - 1].real >= slots[top].real; break;
                case Code::equal_real: --top, slots[top - 1].integer = slots[top - 1].real == slots[top].real; break;
                case Code::not_equal_real: --top, slots[top - 1].integer = slots[top - 1].real != slots[top].real; break;
                case Code::both: --top, slots[top - 1].integer = slots[top - 1].integer && slots[top].integer; break;
                case Code::either: --top, slots[top - 1].integer = slots[top - 1].integer || slots[top].integer; break;
                case Code::select: top -= 2, slots[top - 1] = slots[top - 1].integer ? slots[top] : slots[top + 1]; break;
                case Code::min_integer: --top, slots[top - 1].integer = std::min(slots[top - 1].integer, slots[top].integer); break;
                case Code::max_integer: --top, slots[top - 1].integer = std::max(slots[top - 1].integer, slots[top].integer); break;
                // A NaN on either side is the result: the same choice everywhere.
                case Code::min_real: --top, slots[top - 1].real = slots[top].real != slots[top].real || slots[top].real < slots[top - 1].real ? slots[top].real : slots[top - 1].real; break;
                case Code::max_real: --top, slots[top - 1].real = slots[top].real != slots[top].real || slots[top].real > slots[top - 1].real ? slots[top].real : slots[top - 1].real; break;
                case Code::abs_integer: slots[top - 1].integer = slots[top - 1].integer < 0 ? wrap(0 - static_cast<std::uint64_t>(slots[top - 1].integer)) : slots[top - 1].integer; break;
                case Code::abs_real: slots[top - 1].real = std::fabs(slots[top - 1].real); break;
                case Code::floor_real: slots[top - 1].real = std::floor(slots[top - 1].real); break;
                case Code::ceil_real: slots[top - 1].real = std::ceil(slots[top - 1].real); break;
                case Code::round_real: slots[top - 1].real = std::round(slots[top - 1].real); break;
                case Code::sqrt_real: slots[top - 1].real = std::sqrt(slots[top - 1].real); break;
                case Code::truncate_real: slots[top - 1].integer = toward_zero(slots[top - 1].real); break;
                case Code::keep: kept[instruction.offset] = slots[--top]; break;
                case Code::store_integer:
                case Code::store_real: {
                    std::byte* at = base + instruction.offset;
                    const Slot& slot = kept[static_cast<std::size_t>(instruction.integer)];
                    const bool real = instruction.code == Code::store_real;
                    const std::int64_t integer = real ? toward_zero(slot.real) : slot.integer;
                    switch (instruction.kind) {
                        case Kind::boolean: write_as<std::uint8_t>(at, integer != 0 ? 1 : 0); break;
                        case Kind::i8: write_as(at, saturated<std::int8_t>(integer)); break;
                        case Kind::i16: write_as(at, saturated<std::int16_t>(integer)); break;
                        case Kind::i32: write_as(at, saturated<std::int32_t>(integer)); break;
                        case Kind::i64: write_as(at, integer); break;
                        case Kind::u8: write_as(at, saturated<std::uint8_t>(integer)); break;
                        case Kind::u16: write_as(at, saturated<std::uint16_t>(integer)); break;
                        case Kind::u32: write_as(at, saturated<std::uint32_t>(integer)); break;
                        case Kind::u64: write_as(at, saturated<std::uint64_t>(integer)); break;
                        case Kind::f32: write_as(at, static_cast<float>(real ? slot.real : static_cast<double>(slot.integer))); break;
                        case Kind::f64: write_as(at, real ? slot.real : static_cast<double>(slot.integer)); break;
                    }
                    break;
                }
            }
        }
    }
}

}  // namespace mlibs::expr
