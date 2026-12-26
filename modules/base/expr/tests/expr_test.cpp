// mlibs.expr: the tree's text read and printed — syntax errors with where and a fix, printing that parses back to
// the same tree, combinators that build what the text says, the names an expression reads, and random input that
// never crashes and always round-trips. Evaluation is its readers' (omui.expr's tests).
import std;
import mlibs.math;
import mlibs.expr;
import mcpplibs.mtest;
import mlibs.testing;

// mtest by name: mlibs.expr's builders (eq, ne, lt …) are what the tests test.
using mcpplibs::mtest::UTest, mcpplibs::mtest::expect, mcpplibs::mtest::operator""_test;
using namespace mlibs::expr;

namespace {

void syntax(std::string_view text, std::string_view what, std::source_location where = std::source_location::current()) {
    auto parsed = parse(text);
    if (parsed) {
        expect(false, where) << std::format("`{}` parsed (as `{}`), expected a syntax error", text, parsed->text());
        return;
    }
    if (parsed.error().text().find(what) == std::string::npos)
        expect(false, where) << std::format("`{}`: expected `{}` in the diagnostic, got `{}`", text, what, parsed.error().text());
}

// Text → tree → text is stable, and parses back to the same tree.
void round_trip(std::string_view text, std::string_view canonical = {}, std::source_location where = std::source_location::current()) {
    auto parsed = parse(text);
    if (!parsed) {
        expect(false, where) << std::format("`{}` does not parse: {}", text, parsed.error().text());
        return;
    }
    const std::string printed = parsed->text();
    if (printed != (canonical.empty() ? text : canonical)) expect(false, where) << std::format("`{}` prints as `{}`", text, printed);
    auto again = parse(printed);
    if (!again) {
        expect(false, where) << std::format("`{}` (printed) does not parse: {}", printed, again.error().text());
        return;
    }
    if (!again->same(*parsed)) expect(false, where) << std::format("`{}` reparses to a different tree", printed);
}

// splitmix64: the same sequence on every platform.
struct Rng {
    std::uint64_t state;
    std::uint64_t next() noexcept {
        state += mlibs::math::golden;
        return mlibs::math::finalize(state);
    }
    std::size_t below(std::size_t count) noexcept { return static_cast<std::size_t>(next() % count); }
};

}  // namespace

static UTest cases{"mlibs.expr", [] {
    "syntax errors say where and how to fix it"_test = [] {
        syntax("count = 3", "1:7: `=` is not an operator here (compare with `==`");
        syntax("a & b", "write `&&`");
        syntax("a | b", "write `||`");
        syntax("a and b", "CEL writes && for and");
        syntax("1 +", "1:4: the expression ends early");
        syntax("(1 + 2", "`)`");
        syntax("[1, 2", "`]`");
        syntax("{'a' 1}", "`:`");
        syntax("'unterminated", "ends");
        syntax("'a\nb'", "a string ends at the end of its line");
        syntax("99999999999999999999", "does not fit in an int");
        syntax("has(x)", "has() takes a field");
        syntax("'\\q'", "\\q");
        syntax("1 2", "expected an operator or the end");
        syntax("#", "cannot start");
        syntax("", "ends early");
        auto e = parse("x +\n  * 2");
        expect(!e && e.error().line == 2 && e.error().column == 3);
    };

    "nesting is bounded, not a stack overflow"_test = [] {
        syntax(std::string(10000, '('), "nested deeper than");
        syntax(std::string(10000, '-') + "x", "nested deeper than");
        syntax(std::string(10000, '[') + std::string(10000, ']'), "nested deeper than");
        std::string fields = "user";
        for (int index = 0; index < 300; ++index) fields += ".name";
        syntax(fields, "nested deeper than");
        std::string sum = "0";
        for (int index = 0; index < 5150; ++index) sum += " + 1";
        syntax(sum, "nested deeper than");
        Expr deep = ref("count");
        for (int index = 0; index < 1000; ++index) deep = -deep;
        // … and any height is let go without a call a level.
        for (int index = 0; index < 200'000; ++index) deep = -deep;
        expect(deep.node().height > static_cast<std::uint32_t>(max_depth)) << "a tree built in code says its height: its reader refuses it";
    };

    "printing round-trips"_test = [] {
        round_trip("count > 0 ? format(\"{} left\", count) : \"done\"");
        round_trip("(a + b) * c");
        round_trip("a + b * c");
        round_trip("a - (b - c)");
        round_trip("a - b - c");
        round_trip("-a.b");
        round_trip("(-a).b");
        round_trip("!(a && b) || c");
        round_trip("a ? b : c ? d : e");
        round_trip("(a ? b : c) ? d : e");
        round_trip("a[0].b[\"c\"]");
        round_trip("has(a.b.c)");
        round_trip("x in [1, 2.5, -3, \"s\", null, true]");
        round_trip("{\"k\": [1], \"j\": {}}");
        round_trip("(a < b) == (c < d)");
        round_trip("x - -5");
        round_trip("(-5).abs()", "abs(-5)");
        round_trip("name.size()", "size(name)");
        round_trip("1.0 + 2.5e-8 + 1e+300", "1.0 + 2.5e-08 + 1e+300");
        round_trip("'it\\'s'", "\"it's\"");
        round_trip("\"q\\\"\\\\\\n\\x01\"");
        round_trip("'é😀'", "\"é😀\"");
    };

    "combinators build what the text says"_test = [] {
        const auto same = [](const Expr& built, std::string_view text, std::source_location where = std::source_location::current()) {
            auto parsed = parse(text);
            expect(parsed.has_value(), where) << text;
            if (parsed && !built.same(*parsed)) expect(false, where) << std::format("built `{}`, text `{}`", built.text(), text);
        };
        same(select(ref("count") > 0, fmt("{} left", ref("count")), "done"), "count > 0 ? format('{} left', count) : 'done'");
        same(ref("a") + ref("b") * 2, "a + b * 2");
        same((ref("a") + ref("b")) * 2.5, "(a + b) * 2.5");
        same(!(ref("ok") && ref("a") <= ref("b")), "!(ok && a <= b)");
        same(ref("user").field("name"), "user.name");
        same(ref("tags")[0], "tags[0]");
        same(has(ref("user"), "email"), "has(user.email)");
        same(in("a", ref("tags")), "'a' in tags");
        same(size(ref("tags")), "size(tags)");
        same(lookup(ref("m"), "k", 0), "lookup(m, 'k', 0)");
        same(tr("hello", {{"name", ref("name")}}), "tr('hello', {'name': name})");
        same(interpolate(ref("t"), list({0, 1}), list({0, 10}), "out_cubic"), "interpolate(t, [0, 1], [0, 10], 'out_cubic')");
        same(map({{"a", 1}}), "{'a': 1}");
        same(call("clamp", {ref("x"), 0, 1}), "clamp(x, 0, 1)");
        same(spring(ref("t"), 0, 1), "spring(t, 0, 1)");
        same(ne(ref("a") % 2, 0) || ref("b") >= -1, "a % 2 != 0 || b >= -1");

        expect(mcpplibs::mtest::eq((lit(-2).field("x")).text(), std::string("(-2).x")));
        expect(lit(std::numeric_limits<double>::infinity()).text() == "double(\"inf\")" && lit(std::numeric_limits<std::int64_t>::min()).text() == "(-9223372036854775807 - 1)");
    };

    "references are the names read, sorted, once"_test = [] {
        auto e = parse("a.b + c[d] + size(a) + has(e.f) + (c ? g : 1)");
        expect(e.has_value());
        expect(e->references() == std::vector<std::string>{"a", "c", "d", "e", "g"});
        expect(parse("1 + 2")->references().empty());
    };

    "random input never crashes and always round-trips"_test = [] {
        Rng rng{0x6f6d7569};
        static constexpr std::array<std::string_view, 48> atoms{
            "count", "half", "name", "tags", "user", "ok", "missing", "0", "1", "-1", "2.5", "1e3", "'s'", "\"t\"", "null",
            "true", "false", "+", "-", "*", "/", "%", "==", "!=", "<", "<=", ">", ">=", "&&", "||", "!", "?", ":", "in",
            "(", ")", "[", "]", "{", "}", ",", ".", "size", "format", "has", "lookup", ".name", "'{}'"};
        int parsed = 0, failed = 0;
        for (int round = 0; round < 20000 && failed < 20; ++round) {
            std::string text;
            const std::size_t count = 1 + rng.below(12);
            for (std::size_t index = 0; index < count; ++index) text += std::string(atoms[rng.below(atoms.size())]) + (rng.below(3) ? " " : "");
            auto read = parse(text);
            if (!read) continue;
            ++parsed;
            auto again = parse(read->text());
            if (!again || !again->same(*read)) {
                ++failed;
                expect(false) << std::format("`{}` prints as `{}`, which does not read back to it", text, read->text());
            }
        }
        expect(parsed > 1000) << parsed;
    };

    "nested without end: parentheses, signs and calls are refused, not run out of stack"_test = [] {
        const auto times = [](std::string_view piece, int count) {
            std::string out;
            for (int n = 0; n < count; ++n) out += piece;
            return out;
        };
        for (const std::string& text : {times("(", 100000) + "1" + times(")", 100000), times("-", 100000) + "1", times("sin(", 50000) + "1" + times(")", 50000), "1" + times("+1", 100000)}) {
            const auto parsed = mlibs::testing::on_a_thread([&] { return parse(text); });
            expect(!parsed && parsed.error().message.contains("nested deeper")) << (parsed ? std::string("read") : parsed.error().message);
        }
    };
}};
