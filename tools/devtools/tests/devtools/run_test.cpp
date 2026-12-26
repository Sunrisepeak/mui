// omui-devtools run: a program's output captured, its standard error with it when merged, in the order
// written; a status as a shell reports it; a variable set or left out; a missing program said so; the machine's share
// at least one.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.devtools.consumer;
import mlibs.devtools.run;

using namespace mcpplibs::mtest;
namespace run = mlibs::devtools::run;

static UTest cases{"devtools.run", [] {
    "output captured; standard error with it when merged, in order; the status as a shell reports it"_test = [] {
        if constexpr (mcpplibs::os::is_windows) return;
        const auto root = std::filesystem::current_path();
        const auto plain = run::program(root, "sh", {"-c", "echo out; echo err >&2; exit 3"});
        expect(plain.has_value() && eq(plain->status, 3) && eq(plain->out, std::string("out\n")));
        const auto merged = run::program(root, "sh", {"-c", "echo one; echo two >&2; echo three"}, {.merged = true});
        expect(merged.has_value() && eq(merged->out, std::string("one\ntwo\nthree\n"))) << (merged ? merged->out : merged.error());
        const auto only_error = run::program(root, "sh", {"-c", "echo alone >&2; exit 2"}, {.merged = true});
        expect(only_error.has_value() && eq(only_error->status, 2) && eq(only_error->out, std::string("alone\n")))
            << (only_error ? std::format("[{}] {:?}", only_error->status, only_error->out) : only_error.error());
    };

    "a variable set for the program; one it would inherit left out"_test = [] {
        if constexpr (mcpplibs::os::is_windows) return;
        const auto root = std::filesystem::current_path();
        const auto ran = run::program(root, "sh", {"-c", "echo \"[${OMUI_RUN_SET}][${HOME+home}]\""},
                                      {.variables = {{"OMUI_RUN_SET", "set"}}, .unset = {"HOME"}});
        expect(ran.has_value() && eq(ran->out, std::string("[set][]\n"))) << (ran ? ran->out : ran.error());
    };

    "a missing program is said so; the machine's share is at least one compile"_test = [] {
        expect(!run::program(std::filesystem::current_path(), "omui-no-such-program", {}).has_value());
        expect(run::share_of_machine() >= 1);
    };
}};

static UTest consumer_cases{"devtools.consumer", [] {
    "a PNG's size from its header; build.ninja's outputs; the probes by name"_test = [] {
        namespace consumer = mlibs::devtools::consumer;
        std::string png("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\x01\x40\0\0\0\xf0", 24);
        expect(consumer::png_size(png) == std::optional<std::pair<std::uint32_t, std::uint32_t>>{{320, 240}});
        expect(!consumer::png_size("GIF89a").has_value());
        const auto outputs = consumer::ninja_outputs("rule cxx\nbuild obj/a.o obj/a.d: cxx ../src/a.cpp\nbuild bin/app: link obj/a.o\n  flags = x\n");
        expect(outputs == std::set<std::string>{"obj/a.o", "obj/a.d", "bin/app"});
        expect(eq(consumer::names().size(), std::size_t{6}) && std::ranges::contains(consumer::names(), std::string_view("meng")));  // with meng's (EN3)
    };
}};
