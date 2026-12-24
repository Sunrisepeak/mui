// omui-devtools lint: each rule catches its violation planted in a tree of its own and no other rule complains
// there; the repository itself keeps every rule; comments and literals are blanked with every line kept.
import std;
import mcpplibs.mtest;
import mlibs.devtools.lint;

using namespace mcpplibs::mtest;
namespace lint = mlibs::devtools::lint;

namespace {

std::filesystem::path root() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / ".." / ".." / ".."; }

}  // namespace

static UTest cases{"devtools.lint", [] {
    "each rule catches its planted violation, and nothing else complains there"_test = [] {
        std::ostringstream said;
        const auto scratch = std::filesystem::temp_directory_path() / std::format("omui-devtools-lint-{:08x}", std::random_device{}());  // its own: two runs at once share nothing
        const int failed = lint::self_test(root(), scratch, said);
        std::filesystem::remove_all(scratch);
        expect(eq(failed, 0)) << said.str();
        expect(said.str().contains("owner:fnv1a")) << "the owners' table is read: " << said.str();
    };

    "the repository keeps every rule"_test = [] {
        std::vector<lint::Spent> spent;
        const auto problems = lint::run(root(), {}, &spent);
        std::string listed;
        for (const auto& problem : problems)
            if (problem.counts()) listed += problem.text() + "\n";
        expect(listed.empty()) << listed;
        // What is said and not counted names the change that removes it, and is a duplicate: the owner rule's.
        for (const auto& problem : problems)
            if (!problem.counts()) expect(problem.rule == "owner" && !problem.until.empty()) << problem.text();
        // Its parts' times, said when the whole took long (a run takes seconds where the tree is cached), with how many
        // files the tree holds outside its build trees and its largest ones (what the rules read).
        const double whole = std::ranges::fold_left(spent, 0.0, [](double sum, const lint::Spent& part) { return sum + part.time.count(); });
        if (whole <= 60) return;
        for (const auto& [part, time] : spent) std::println("    {:22} {:8.2f} s", part, time.count());
        std::vector<std::pair<std::uintmax_t, std::string>> sizes;
        std::error_code error;
        for (auto it = std::filesystem::recursive_directory_iterator(root(), error); !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
            const std::string name = it->path().filename().generic_string();
            if (it->is_directory(error)) {
                if (name == "target" || name == ".git" || name == ".mcpp" || name == ".xlings") it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file(error)) sizes.emplace_back(it->file_size(error), it->path().lexically_relative(root()).generic_string());
        }
        std::ranges::sort(sizes, std::greater{});
        std::println("    {} files outside the build trees; the largest:", sizes.size());
        for (std::size_t index = 0; index < std::min<std::size_t>(sizes.size(), 12); ++index)
            std::println("    {:>12} {}", sizes[index].first, sizes[index].second);
    };

    "comments and literals are blanked, every line where it was"_test = [] {
        const std::string text = "int a; // #define X\n/* a\n b */ auto s = \"old::x\";\nauto r = R\"x(#include <unistd.h>\n)x\"; char c = '\"'; int n = 1'000;\n";
        const std::string code = lint::strip_comments(text);
        expect(eq(std::ranges::count(code, '\n'), std::ranges::count(text, '\n')));
        expect(!code.contains("#define") && !code.contains("old::") && !code.contains("unistd")) << code;
        expect(code.contains("int a;") && code.contains("int n = 1'000;")) << code;
        // Keeping the literals (a protocol's constant, a format's keys): the comments alone go, the lines stay.
        const std::string literal = lint::strip_comments(text, true);
        expect(eq(std::ranges::count(literal, '\n'), std::ranges::count(text, '\n')));
        expect(!literal.contains("#define") && literal.contains("\"old::x\"") && literal.contains("#include <unistd.h>") && literal.contains("'\"'"))
            << literal;
    };

    "what a pattern's every match holds: a file without any of it is not searched (red 184)"_test = [] {
        using Texts = std::optional<std::vector<std::string>>;
        // Each alternative its longest plain run; a character a quantifier may drop ends the run before it.
        expect(lint::needles(R"(0x100000001b3|\b1469598103934665603[0-9]?|\b16777619u?\b)") ==
               Texts{{"0x100000001b3", "1469598103934665603", "16777619"}});
        expect(lint::needles(R"(\b705'?600'?000\b)") == Texts{{"705"}});
        expect(lint::needles(R"(\banimations\(\)|\.transition\("motion\.)") ==
               Texts{{"animations()", ".transition(\"motion."}});
        // A group of plain alternatives stands for them; one that may be absent says nothing.
        expect(lint::needles(R"(\b(weighed|patience)\b\s*(=|\{)\s*\d+)") == Texts{{"weighed", "patience"}});
        expect(lint::needles(R"((?:abc)?defg)") == Texts{{"defg"}});
        // Nothing to say: an alternative without plain text, texts too short, a pattern it does not read.
        expect(!lint::needles(R"(abcd|\d+)").has_value());
        expect(!lint::needles(R"(ab|cd)").has_value());
        expect(!lint::needles(R"(abc(def)").has_value());
        // Every capability of the table still finds its sample (the self-test's owner cases) through them.
    };

    "a rule named alone: only its problems"_test = [] {
        const std::vector<std::string> only{"macros"};
        // What `run` keeps when a rule is named, on problems of two rules: the repository has none to keep, and
        // reading it a second time is this test's time over again (290 s of a 300 s limit on Windows, red 131).
        const auto kept = lint::select({{"macros", "a.cpp:1", "one"}, {"layout", "b", "two"}, {"macros", "c.cpp:2", "three"}}, only);
        expect(eq(kept.size(), std::size_t{2}));
        for (const auto& problem : kept) expect(eq(problem.rule, std::string("macros")));
        expect(eq(lint::rules().size(), std::size_t{54}));  // member-dag (packages in a circle) the last
    };
}};
