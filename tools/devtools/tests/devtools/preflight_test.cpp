// mlibs.devtools.preflight (D-406): the record of what this machine checked, of a tree; what a request for a matrix lacks.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.devtools.lanes;
import mlibs.devtools.preflight;
import mlibs.devtools.run;

using namespace mcpplibs::mtest;
namespace preflight = mlibs::devtools::preflight;
namespace fs = std::filesystem;

namespace {

const std::vector<std::string> asked{"lint", "tests"};

}  // namespace

static UTest cases{"devtools.preflight", [] {
    "what passed on one tree says nothing of another"_test = [] {
        preflight::Record record = preflight::with({}, "a1", {.name = "lint", .passed = true, .on = "2026-12-22"});
        expect(preflight::lacking(record, "a1", asked) == std::vector<std::string>{"tests: not run on this tree"});
        record = preflight::with(std::move(record), "a1", {.name = "tests", .passed = false, .failure = "expr/deep_test ... FAIL"});
        expect(preflight::lacking(record, "a1", asked) == std::vector<std::string>{"tests: failed (expr/deep_test ... FAIL)"});
        record = preflight::with(std::move(record), "a1", {.name = "tests", .passed = true});
        expect(preflight::lacking(record, "a1", asked).empty()) << "a step run again replaces what it said";
        expect(eq(preflight::lacking(record, "b2", asked).size(), std::size_t{2}));
        record = preflight::with(std::move(record), "b2", {.name = "lint", .passed = true});
        expect(record.tree == "b2" && record.steps.size() == 1u) << "another tree begins another record";
    };

    "the record as written reads back, and says what it is"_test = [] {
        const preflight::Record record{.tree = "a1", .steps = {{"lint", true, 12.4, "2026-12-22", ""}, {"tests", false, 60, "2026-12-22", "a line"}}};
        const std::string       text = preflight::written(record);
        expect(text.contains("\"$format\": \"report@1\"")) << text;
        const auto again = preflight::read(text);
        expect(fatal(again.has_value())) << (again ? "" : again.error());
        expect(again->tree == "a1" && again->steps.size() == 2u && again->step("lint")->passed && again->step("lint")->seconds == 12);
        expect(!again->step("tests")->passed && again->step("tests")->failure == "a line" && !again->step("stack"));
        expect(!preflight::read("{}") && !preflight::read(R"({"tree":"a1"})") && !preflight::read("[") && !preflight::read(R"({"tree":"a1","steps":[{}]})"));
    };

    "the tree is what is committed: a message reworded leaves it, a changed file does not"_test = [] {
        if (!mcpplibs::os::env::find_executable("git")) {
            skip("no git on PATH");
            return;
        }
        const fs::path root = fs::temp_directory_path() / std::format("preflight-{}", std::chrono::steady_clock::now().time_since_epoch().count());
        fs::create_directories(root);
        const auto git = [&](std::vector<std::string> args) {
            args.insert(args.begin(), {"-c", "user.name=t", "-c", "user.email=t@localhost", "-c", "commit.gpgsign=false"});
            const auto ran = mlibs::devtools::run::output(root, "git", std::move(args));
            expect(fatal(ran.has_value())) << (ran ? "" : ran.error());
        };
        const auto write = [&](std::string_view text) { std::ofstream(root / "file", std::ios::binary) << text; };
        git({"init", "-q"});
        write("one");
        git({"add", "file"});
        git({"commit", "-q", "-m", "first"});
        const auto first = preflight::tree(root);
        expect(fatal(first.has_value())) << (first ? "" : first.error());
        expect(preflight::note(root, *first, {.name = "lint", .passed = true}).has_value());
        git({"commit", "-q", "--amend", "-m", "the same, better said"});
        expect(preflight::tree(root) == first) << "a message is not a file";
        expect(preflight::lacking(*preflight::recorded(root), *first, std::vector<std::string>{"lint"}).empty());
        write("two");
        expect(!preflight::tree(root)) << "changed and not committed: nothing to record it for";
        git({"commit", "-q", "-am", "second"});
        const auto second = preflight::tree(root);
        expect(second && second != first && !preflight::lacking(*preflight::recorded(root), *second, std::vector<std::string>{"lint"}).empty());
        std::error_code ignored;
        fs::remove_all(root, ignored);
    };

    "the catalogue says which steps a matrix asks, and what runs them"_test = [] {
        namespace lanes = mlibs::devtools::lanes;
        const auto read = lanes::read(R"({"lanes":[{"name":"x","job":"x"}],"before":{"steps":["lint","tests"],"run":"tool local","minutes":200}})");
        expect(read && read->before.steps == asked && read->before.run == "tool local" && read->before.minutes == 200);
        expect(lanes::read(R"({"lanes":[{"name":"x","job":"x"}]})")->before.steps.empty()) << "a repository may ask nothing";
        expect(!lanes::read(R"({"lanes":[{"name":"x","job":"x"}],"before":{"steps":["lint"]}})")) << "steps with no command to run them";
        expect(!lanes::read(R"({"lanes":[{"name":"x","job":"x"}],"before":{"steps":[1],"run":"t"}})"));
    };
}};
