// mlibs.expr:program: writes compiled against a structure's fields and run over a batch in place — typed (integers,
// doubles, booleans, each field's kind), bounded (a cost and a depth known first), the same on every machine (no
// transcendental function, integer division by 0 defined, saturating writes) — and refused with a way out where a
// program cannot say what is written.
import std;
import mlibs.expr;
import mcpplibs.mtest;

using mcpplibs::mtest::UTest, mcpplibs::mtest::expect, mcpplibs::mtest::fatal, mcpplibs::mtest::operator""_test;
namespace expr = mlibs::expr;

namespace {

// Where a member is in its structure (what mlibs.schema's generated table says of a component's fields).
template <class Structure, class Member>
std::size_t at(Member Structure::* member) {
    const Structure value{};
    return static_cast<std::size_t>(reinterpret_cast<const std::byte*>(&(value.*member)) - reinterpret_cast<const std::byte*>(&value));
}

// A component as a game declares it: what a regeneration system reads and writes.
struct Health {
    std::int32_t current = 0;
    float regen = 0;
    std::int32_t most = 0;
    std::uint8_t alive = 0;
    std::uint8_t tired = 0;
    std::uint16_t hits = 0;
};
const std::array<expr::Field, 6> health_fields{{{"current", expr::Kind::i32, at(&Health::current)},
                                                {"regen", expr::Kind::f32, at(&Health::regen)},
                                                {"most", expr::Kind::i32, at(&Health::most)},
                                                {"alive", expr::Kind::boolean, at(&Health::alive)},
                                                {"tired", expr::Kind::boolean, at(&Health::tired)},
                                                {"hits", expr::Kind::u16, at(&Health::hits)}}};

expr::Assignment write(std::string field, std::string_view text) {
    auto parsed = expr::parse(text);
    expect(fatal(parsed.has_value())) << text << ": " << (parsed ? "" : parsed.error().text());
    return {std::move(field), std::move(*parsed)};
}

std::string refused(std::span<const expr::Assignment> writes) {
    const auto program = expr::Program::compile(health_fields, writes);
    return program ? std::string("compiled") : program.error().message + " | " + program.error().hint;
}

}  // namespace

static UTest cases{"mlibs.expr.program", [] {
    "a system over a batch: each value's writes from its own fields, all read before any is written"_test = [] {
        const std::array writes{write("current", "e.alive ? min(e.current + int(e.regen), e.most) : 0"), write("alive", "current > 0 || regen > 0.0"),
                                write("tired", "e.current * 4 < e.most"), write("hits", "hits + 1")};
        const auto program = expr::Program::compile(health_fields, writes);
        expect(fatal(program.has_value())) << (program ? "" : program.error().text());
        std::vector<Health> batch{{90, 15.5f, 100, 1, 0, 3}, {10, 2.0f, 100, 1, 0, 65535}, {0, 0.0f, 50, 0, 0, 0}, {-5, 1.0f, 40, 1, 0, 7}};
        program->run(std::as_writable_bytes(std::span(batch)), sizeof(Health));
        expect(batch[0].current == 100 && batch[0].alive == 1 && batch[0].tired == 0 && batch[0].hits == 4) << "capped at its most";
        expect(batch[1].current == 12 && batch[1].tired == 1 && batch[1].hits == 65535) << "a u16 saturates, it does not wrap";
        expect(batch[2].current == 0 && batch[2].alive == 0) << "not alive: no regeneration";
        // `alive` read `current` as it was (-5), not as written (-4).
        expect(batch[3].current == -4 && batch[3].alive == 1 && batch[3].tired == 1);
        expect(program->reads() == std::vector<std::string>{"alive", "current", "hits", "most", "regen"} &&
               program->writes() == std::vector<std::string>{"current", "alive", "tired", "hits"});
        expect(program->cost() > 0 && program->depth() > 0 && program->depth() < 8) << program->depth();
    };

    "numbers the same on every machine: integer division toward zero and by 0, wrapping, saturating writes, NaN to 0"_test = [] {
        struct Numbers {
            std::int64_t whole = 0;
            double real = 0;
            std::int8_t small = 0;
            std::uint32_t count = 0;
        };
        const std::array<expr::Field, 4> fields{{{"whole", expr::Kind::i64, at(&Numbers::whole)},
                                                 {"real", expr::Kind::f64, at(&Numbers::real)},
                                                 {"small", expr::Kind::i8, at(&Numbers::small)},
                                                 {"count", expr::Kind::u32, at(&Numbers::count)}}};
        const auto run = [&](std::string_view whole, std::string_view real, std::string_view small, std::string_view count, Numbers value) {
            const std::array writes{write("whole", whole), write("real", real), write("small", small), write("count", count)};
            const auto program = expr::Program::compile(fields, writes);
            expect(fatal(program.has_value())) << (program ? "" : program.error().text());
            program->run(std::as_writable_bytes(std::span(&value, 1)), sizeof(Numbers));
            return value;
        };
        const Numbers one = run("-7 / 2", "-7.0 / 2.0", "300", "-1", {});
        expect(one.whole == -3 && one.real == -3.5 && one.small == 127 && one.count == 0);
        const Numbers two = run("whole / 0 + whole % 0", "sqrt(2.0) * sqrt(2.0)", "-300", "int(real / 0.0 - real / 0.0)", {.whole = 9, .real = 0, .small = 0, .count = 0});
        expect(two.whole == 0 && two.small == -128 && two.count == 0) << "0 for a division by 0; a NaN written to an integer is 0";
        expect(two.real == 2.0000000000000004) << std::format("{:.17g}", two.real);
        const Numbers three = run("9223372036854775807 + 1", "round(-2.5) + floor(2.7) + ceil(2.2)", "abs(-3) + clamp(whole, 1, 2)", "round(2.5)", {});
        expect(three.whole == std::numeric_limits<std::int64_t>::min() && three.real == -3 + 2 + 3 && three.small == 3 + 1 && three.count == 3)
            << "an integer wraps; round is half away from zero";
    };

    "what a program cannot say is refused at compile time, with the way out"_test = [] {
        expect(refused(std::array{write("current", "e.curent + 1")}).starts_with("`curent` is no field (did you mean `current`?)")) << refused(std::array{write("current", "e.curent + 1")});
        expect(refused(std::array{write("regen", "sin(e.regen)")}).starts_with("`sin` differs between machines' libraries")) << "transcendental functions";
        expect(refused(std::array{write("current", "'a'")}).starts_with("a program reads numbers and booleans"));
        expect(refused(std::array{write("alive", "e.current")}).starts_with("`alive` is a boolean: it takes a condition"));
        expect(refused(std::array{write("current", "e.current > 0")}).starts_with("`current` is a number"));
        expect(refused(std::array{write("current", "e.regen % 2")}).starts_with("`%` is an integer's remainder"));
        expect(refused(std::array{write("current", "1"), write("current", "2")}).starts_with("`current` is written twice"));
        expect(refused(std::array{write("current", "other.current")}).starts_with("`other.current` is no field, and `.current` reads the fields of `e`"))
            << refused(std::array{write("current", "other.current")});
        expect(refused(std::array{write("current", "(e.current).x")}).starts_with("`.x`: a program reads the fields of `e`"));
        expect(refused(std::array{write("current", "e.alive && 1")}).starts_with("a condition is wanted here"));
        expect(refused(std::array{write("speed", "1")}).starts_with("`speed` is no field to write"));
        expect(refused(std::array{write("current", "[1, 2]")}).starts_with("`list` is not a program's"));
    };

    "a record of records, flattened: a field named `crate.y` is read as `crate.y`"_test = [] {
        struct Moment {
            double time = 0, crate_y = 0, hero_x = 0;
            std::uint8_t held = 0;
        };
        const std::array<expr::Field, 4> fields{{{"time", expr::Kind::f64, at(&Moment::time)},
                                                 {"crate.y", expr::Kind::f64, at(&Moment::crate_y)},
                                                 {"hero.x", expr::Kind::f64, at(&Moment::hero_x)},
                                                 {"held", expr::Kind::boolean, at(&Moment::held)}}};
        const auto program = expr::Program::compile(fields, std::array{write("held", "crate.y < 0.6 && hero.x > 2 && time >= 1")});
        expect(fatal(program.has_value())) << (program ? "" : program.error().message);
        std::array<Moment, 2> moments{{{1.5, 0.5, 3, 0}, {1.5, 0.9, 3, 0}}};
        program->run(std::as_writable_bytes(std::span(moments)), sizeof(Moment));
        expect(moments[0].held == 1 && moments[1].held == 0);
    };

    "the same program over the same batch: the same bytes, run after run"_test = [] {
        const std::array writes{write("current", "min(max(e.current * 3 - 7, -50), e.most)"), write("regen", "e.regen * 1.5 + double(e.hits) / 3.0")};
        const auto program = expr::Program::compile(health_fields, writes);
        expect(fatal(program.has_value()));
        std::vector<Health> first(1000), second;
        for (std::size_t index = 0; index < first.size(); ++index)
            first[index] = {static_cast<std::int32_t>(index) - 300, static_cast<float>(index) * 0.37f, 500, 1, 0, static_cast<std::uint16_t>(index * 7)};
        second = first;
        for (int round = 0; round < 3; ++round) program->run(std::as_writable_bytes(std::span(first)), sizeof(Health));
        for (int round = 0; round < 3; ++round) program->run(std::as_writable_bytes(std::span(second)), sizeof(Health));
        expect(std::memcmp(first.data(), second.data(), first.size() * sizeof(Health)) == 0);
        expect(first[0].current == -50 && first[999].current == 500);
    };
}};
