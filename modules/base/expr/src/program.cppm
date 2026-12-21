// mlibs.expr:program — the tree evaluated in batches: typed, bounded and the same on every machine (the world plan
// §5.4; D-389). A program is a list of writes, each a field of a structure set to an expression of its fields, all
// read before any is written; it is compiled once against the structure's fields (their names, how each is kept and
// where) and run over many values in place — every value of a batch, a system's step. Compiling types every node
// (integers 64-bit, doubles, booleans), refuses what could differ between machines (a transcendental function, a
// string) and what the tree cannot say of numbers, with the node and a way out; running allocates nothing.
//
//     std::array<Field, 3> fields{{{"hp", Kind::i32, 0}, {"regen", Kind::f32, 4}, {"max", Kind::i32, 8}}};
//     std::array<Assignment, 1> writes{{{"hp", *parse("min(e.hp + e.regen, e.max)")}}};
//     auto program = Program::compile(fields, writes);   // `e` is the value; a name alone reads a field too
//     program->run(std::as_writable_bytes(std::span(healths)), sizeof(Health));
export module mlibs.expr:program;

import std;
import :ast;
import :parse;

export namespace mlibs::expr {

// How a field is kept: a boolean (a byte, 0 or 1), an integer of a width, signed or not, or a float of a width.
enum class Kind : std::uint8_t { boolean, i8, i16, i32, i64, u8, u16, u32, u64, f32, f64 };
[[nodiscard]] std::string_view name_of(Kind kind) noexcept;

// A field of the values a program runs over.
struct Field {
    std::string name;
    Kind kind = Kind::f64;
    std::size_t offset = 0;  // bytes from the value's start
};

// A write: the field `field` set to `value`, read from the value as it was before any write.
struct Assignment {
    std::string field;
    Expr value;
};

class Program {
public:
    // The writes compiled against the fields, the value named `self` (`e.hp`; a field's name alone reads it too).
    // Numbers: an integer op an integer is an integer (64-bit, wrapping), anything with a double is a double, `/`
    // of integers is an integer quotient, toward zero; an integer divided by 0 is 0, and so is its remainder.
    // Functions: min, max, clamp, abs, floor, ceil, round (half away from zero), sqrt (correctly rounded), int
    // (toward zero), double. A write converts to its field's kind: an integer saturates to its range, a double
    // to an integer goes toward zero and saturates (NaN is 0), a boolean is 0 or 1. Error: the first problem, at
    // its node, with a way out.
    [[nodiscard]] static std::expected<Program, Diagnostic> compile(std::span<const Field> fields, std::span<const Assignment> writes,
                                                                    std::string_view self = "e");

    // Every value of `values`, `stride` bytes apart, run in place: each value's writes from its own fields.
    void run(std::span<std::byte> values, std::size_t stride) const noexcept;
    // Instructions a value takes, and the deepest the stack goes: known before it runs.
    [[nodiscard]] std::size_t cost() const noexcept { return code_.size(); }
    [[nodiscard]] std::size_t depth() const noexcept { return depth_; }
    // The fields it reads and the fields it writes, by name, each once.
    [[nodiscard]] const std::vector<std::string>& reads() const noexcept { return reads_; }
    [[nodiscard]] const std::vector<std::string>& writes() const noexcept { return writes_; }

    enum class Code : std::uint8_t;
    struct Instruction {
        Code code{};
        Kind kind = Kind::f64;      // a load's or a store's
        std::uint32_t offset = 0;   // a load's or a store's field, or a temporary's index
        std::int64_t integer = 0;   // a literal's
        double real = 0;            // a literal's
    };

private:
    std::vector<Instruction> code_;
    std::size_t depth_ = 0, temporaries_ = 0;
    std::vector<std::string> reads_, writes_;
};

}  // namespace mlibs::expr
