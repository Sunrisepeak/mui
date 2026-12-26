// The script host (mlibs.ts:host, D-423): what an owner adds is what a script can do — functions with values of every
// kind, modules by name, made when asked or by path inside a root —, where a call is written, a change of one file,
// limits, a function that answers later, and a host let go while its script runs.
import std;
import mcpplibs.mtest;
import mlibs.ts;
import mlibs.testing;

using namespace mcpplibs::mtest;
namespace ts = mlibs::ts;

namespace {

std::filesystem::path scratch(std::string_view name) {
    auto dir = temp_dir() / name;
    std::filesystem::create_directories(dir);
    return dir;
}

void write(const std::filesystem::path& file, std::string_view text) { std::ofstream(file, std::ios::binary) << text; }

std::string named(const std::filesystem::path& file) {
    const auto text = file.lexically_normal().generic_u8string();
    return std::string(text.begin(), text.end());
}

// `source`, TypeScript, run as the module `name`: "" when it ran, else what it failed with.
std::string failure_of(ts::Host& host, std::string_view source, std::string_view name) {
    const auto code = ts::compile_source(source, name);
    if (!code) return code.error().text();
    const auto ran = host.run(*code, name);
    return ran ? std::string() : ran.error().text();
}

std::string said(ts::Host& host, std::string_view expression) {
    const auto value = host.evaluate_text(expression);
    return value ? *value : "failed: " + value.error().message;
}

}  // namespace

UTest cases{"mlibs.ts host", [] {
    "an owner's functions: values of every kind in and out, a real number as it is, an error thrown"_test = [] {
        ts::Host host(ts::Language::plain);
        std::vector<std::string> heard;
        double number = 0;
        std::int64_t whole = 0;
        host.add("__m", "take", 4, [&](ts::Call& call) -> ts::Answer {
            number = call.number(0);
            whole = call.integer(1);
            heard = {call.text(2), call.truthy(3) ? "yes" : "no", std::to_string(call.count()), call.text(9)};
            return ts::Value(number * 2);
        });
        host.add("__m", "no", 0, [](ts::Call&) -> ts::Answer { return std::unexpected(std::string("not that")); });
        host.add("", "nothing", 0, [](ts::Call&) -> ts::Answer { return ts::Value(); });
        expect(eq(failure_of(host, "globalThis.out = __m.take(1.15, 7, \"word\", 0);", "a.ts"), std::string()));
        expect(eq(number, 1.15));
        expect(eq(whole, std::int64_t{7}));
        expect(heard == std::vector<std::string>{"word", "no", "4", "undefined"}) << "past the last argument: undefined";
        expect(eq(said(host, "String(out)"), std::string("2.3")));
        expect(eq(said(host, "typeof nothing()"), std::string("undefined")));
        expect(eq(said(host, "try { __m.no(); } catch (e) { e.message }"), std::string("not that")));
    };

    "where a call is written: the file and line in the source as written, not in an owner's module"_test = [] {
        ts::Host host(ts::Language::plain);
        std::vector<ts::Position> places;
        host.add("__m", "here", 1, [&](ts::Call& call) -> ts::Answer {
            if (auto at = call.at()) places.push_back(std::move(*at));
            return ts::Value();
        });
        host.module("owner/knob", "export const knob = (name) => { __m.here(name); };\n");
        expect(eq(failure_of(host, "import { knob } from \"owner/knob\";\nconst pace: number = 1;\n\nknob(\"pace\");\n  __m.here(\"direct\");\n", "/p/film.ts"), std::string()));
        expect(eq(places.size(), std::size_t{2}));
        if (places.size() == 2) {
            expect(eq(places[0].file, std::string("/p/film.ts"))) << places[0].file;
            expect(eq(places[0].line, 4u)) << "the call of the owner's function, where the script wrote it";
            expect(eq(places[1].line, 5u));
            expect(places[0].column > 0 && places[1].column > 1);
        }
    };

    "modules: by name, made when asked, by path inside the root; a refusal says the owner's words; a change is seen"_test = [] {
        const auto root = scratch("modules");
        std::filesystem::create_directories(root / "in");
        write(root / "out.ts", "export const far = 1;\n");
        write(root / "in" / "part.ts", "export const part: number = 2;\n");
        write(root / "in" / "main.ts", "");
        const ts::Modules modules{.root = root / "in",
                                  .refusal = [](std::string_view name) { return std::format("not yours: {}", name.substr(name.rfind('/') + 1)); },
                                  .missing = [](std::string_view name) { return std::format("nothing at {}", name.substr(name.rfind('/') + 1)); },
                                  .named = [](std::string_view name) -> std::optional<std::expected<std::string, std::string>> {
                                      if (name == "made:one") return std::string("export const one = 1;");
                                      if (name.starts_with("made:")) return std::unexpected(std::string("no such thing is made"));
                                      return std::nullopt;
                                  }};
        ts::Host host(ts::Language::plain, {}, modules);
        host.module("owner/two", "export const two = 2;");
        const std::string main = named(root / "in" / "main.ts");
        constexpr std::string_view source = "import { one } from \"made:one\";\nimport { two } from \"owner/two\";\nimport { part } from \"./part\";\nglobalThis.sum = one + two + part;\n";
        expect(eq(failure_of(host, source, main), std::string()));
        expect(eq(said(host, "String(sum)"), std::string("5")));
        expect(failure_of(host, "import \"../out\";", named(root / "in" / "b.ts")).contains("not yours: out"));
        expect(failure_of(host, "import \"elsewhere\";", named(root / "in" / "c.ts")).contains("not yours: elsewhere"));
        expect(failure_of(host, "import \"./gone\";", named(root / "in" / "d.ts")).contains("nothing at gone"));
        expect(failure_of(host, "import \"made:two\";", named(root / "in" / "e.ts")).contains("no such thing is made"));

        const auto loaded = host.loaded();
        expect(loaded.size() == 1 && loaded.front() == root / "in" / "part.ts") << "the files read: not the modules an owner gave";
        const auto users = host.dependents(root / "in" / "part.ts");
        expect(std::ranges::find(users, root / "in" / "main.ts") != users.end()) << "who imports it";
        host.change(root / "in" / "part.ts", std::string("export const part: number = 40;\n"));
        expect(eq(failure_of(host, source, main + "#2"), std::string()));
        expect(eq(said(host, "String(sum)"), std::string("43"))) << "the text given in the file's place";
    };

    "a call has its stack from where it is called: far down in the program, and on another thread than the one its host was made on"_test = [] {
        ts::Host host(ts::Language::plain);
        expect(eq(failure_of(host, "globalThis.down = (levels) => (levels > 0 ? 1 + down(levels - 1) : 0);\nglobalThis.endless = () => 1 + endless();", "a.ts"), std::string()));
        // Two hundred kilobytes further down than where it was made, a page's stack and a thread's allowing it.
        const auto further = [&](this const auto& self, int left) -> std::string {
            std::array<char, 1024> held{};
            held[static_cast<std::size_t>(left) % held.size()] = static_cast<char>(left);
            const std::string answer = left > 0 ? self(left - 1) : host.evaluate_text("String(down(20))").value_or("refused");
            return held[static_cast<std::size_t>(left) % held.size()] == static_cast<char>(left) ? answer : "overwritten";
        };
        expect(eq(further(200), std::string("20")));
        const auto elsewhere = mlibs::testing::on_a_thread([&] {
            const auto ended = host.evaluate_text("String(endless())");
            return std::pair{host.evaluate_text("String(down(20))").value_or("refused"), ended ? std::string("ended") : ended.error().message};
        });
        expect(eq(elsewhere.first, std::string("20")));
        expect(elsewhere.second.contains("stack")) << elsewhere.second;
    };

    "two languages: the plain one has no clock; a loop that does not end is stopped, its place said"_test = [] {
        ts::Host plain(ts::Language::plain, {.time = std::chrono::milliseconds(100)});
        ts::Host full(ts::Language::full);
        expect(eq(said(plain, "typeof Date"), std::string("undefined")));
        expect(eq(said(full, "typeof Date"), std::string("function")));
        const auto endless = plain.run("let n = 0;\nwhile (true) n++;\n", "/p/loop.ts");
        expect(!endless && endless.error().out_of_time && endless.error().message.contains("ran out of its time"));
        for (const std::size_t room : {std::size_t{300} << 10, std::size_t{1} << 20, std::size_t{3} << 20}) {
            ts::Host small(ts::Language::plain, {.memory_bytes = room});
            const auto full_up = small.run("const all = [];\nwhile (true) all.push(\"x\".repeat(1000) + all.length);\n", "/p/grows.ts");
            expect(!full_up && full_up.error().message.contains("memory")) << room << (full_up ? std::string("ran") : full_up.error().text());
        }
        const auto thrown = plain.run("\n\n  throw new Error(\"here\");\n", "/p/thrown.ts");
        expect(!thrown && thrown.error().at.file == "/p/thrown.ts" && thrown.error().at.line == 3u) << (thrown ? std::string("ran") : thrown.error().text());
        const auto waits = plain.run("await new Promise(() => {});", "/p/waits.ts");
        expect(!waits && waits.error().unfinished);
    };

    "a function that answers later: the promise is settled, its jobs run; a host gone by then is found gone"_test = [] {
        auto host = std::make_unique<ts::Host>(ts::Language::full);
        std::vector<ts::Settle> waiting;
        host->add("__m", "later", 0, [&](ts::Call&) -> ts::Answer {
            return ts::Pending{[&](ts::Settle settle) { waiting.push_back(std::move(settle)); }};
        });
        expect(eq(failure_of(*host, "globalThis.got = [];\nfor (let i = 0; i < 3; i++) __m.later().then((v) => got.push(v), (e) => got.push(\"not \" + e));\n", "a.ts"), std::string()));
        expect(eq(waiting.size(), std::size_t{3}));
        waiting[0](std::string("done"));
        waiting[1](std::unexpected(std::string("so")));
        waiting[0](std::string("again"));  // a promise is settled once: what comes after does nothing
        waiting[1](std::string("again"));
        expect(eq(said(*host, "got.join()"), std::string("done,not so")));
        host.reset();
        waiting[2](std::string("too late"));
    };

    "a kept function released from inside its own call runs to its end, then is gone"_test = [] {
        ts::Host host(ts::Language::plain);
        ts::Ref kept = ts::Ref::none;
        host.add("__m", "keep", 1, [&](ts::Call& call) -> ts::Answer {
            kept = call.keep(0);
            return ts::Value();
        });
        host.add("__m", "leave", 0, [&](ts::Call&) -> ts::Answer {
            host.release(kept);
            return ts::Value();
        });
        // A handler that unsubscribes itself, makes closures of its own shape (they would take the room its was in), then
        // reads what it closes over.
        expect(eq(failure_of(host, "const words = [\"still\", \"here\"];\n__m.keep((more) => { __m.leave(); const made = []; for (let i = 0; i < 1000; i++) { const other = [i]; made.push(() => other); } return words.join(\" \") + more + made.length; });\n", "a.ts"), std::string()));
        const auto first = host.call(kept, "!", false);
        expect(first.has_value() && *first == "still here!1000") << (first ? *first : first.error().text());
        const auto second = host.call(kept, "!", false);
        expect(!second && second.error().message.contains("gone"));
    };

    "an event that is not JSON is refused, and the function is not called"_test = [] {
        ts::Host host(ts::Language::plain);
        ts::Ref kept = ts::Ref::none;
        int calls = 0;
        host.add("__m", "keep", 1, [&](ts::Call& call) -> ts::Answer {
            kept = call.keep(0);
            return ts::Value();
        });
        host.add("__m", "called", 0, [&](ts::Call&) -> ts::Answer {
            ++calls;
            return ts::Value();
        });
        expect(eq(failure_of(host, "__m.keep((event) => { __m.called(); return typeof event; });\n", "a.ts"), std::string()));
        const auto refused = host.call(kept, "{bad", true);
        expect(!refused && refused.error().message.contains("SyntaxError")) << (refused ? *refused : refused.error().message);
        expect(eq(calls, 0));
        const auto after = host.call(kept, "{\"a\":1}", true);
        expect(after && *after == "object") << (after ? *after : after.error().message);
    };

    "a host let go by what its own script calls: the call ends, then it goes"_test = [] {
        auto host = std::make_unique<ts::Host>(ts::Language::plain);
        bool was_running = false;
        host->add("", "leave", 0, [&](ts::Call&) -> ts::Answer {
            was_running = host->running();
            host.reset();
            return ts::Value(std::int64_t{1});
        });
        const auto ran = host->run("let n = leave();\nfor (let i = 0; i < 100; i++) n += i;\nif (n !== 4951) throw new Error(String(n));\n", "a.ts");
        expect(was_running);
        expect(ran.has_value()) << (ran ? std::string() : ran.error().text());
        expect(!host);
    };
}};
