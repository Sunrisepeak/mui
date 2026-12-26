// mstudio plugin new | check | dev (the plan's P1): a plugin written by the command line passes the suite as it is,
// the check's records and exit codes; a directory with no plugin said with the way on; a template the command will
// not write said why; the plugin served at an endpoint while it is written — a change of its code reloads it, what it
// was asked to remember kept, and an `undo` across requests takes back what the request before it changed.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mstudio.cli;

using namespace mcpplibs::mtest;

namespace {

struct Ran {
    int code;
    std::string out, err;
};

Ran invoke(std::vector<std::string> args) {
    std::ostringstream out, err;
    const auto code = mstudio::cli::run(args, out, err);
    return {code, out.str(), err.str()};
}

std::filesystem::path scratch(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "mstudio-cli-plugin" / name;
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory.parent_path(), error);
    return directory;
}

// The next line a connection receives within two seconds ("" when none).
std::string next_line(meng::agent::Connection& connection) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        auto got = connection.receive(std::chrono::milliseconds(50));
        if (!got) return {};
        if (*got) return **got;
    }
    return {};
}

// What one request answered, every record until its result.
std::string asked(meng::agent::Connection& connection, std::string_view request) {
    if (!connection.send(request)) return {};
    std::string out;
    for (std::string line = next_line(connection); !line.empty(); line = next_line(connection)) {
        out += line + "\n";
        if (line.contains(R"("kind":"result")")) break;
    }
    return out;
}

}  // namespace

static UTest cases{"mstudio.plugin", [] {
    "plugin new, then check: the template passes the suite as written; a record a case, the totals, exit 0"_test = [] {
        const auto directory = scratch("notes");
        const Ran made = invoke({"mstudio", "plugin", "new", "notes", "--role", "domain", "--dir", mcpplibs::os::fs::utf8(directory), "--author", "agent:helper"});
        expect(eq(made.code, 0)) << made.err;
        expect(made.out.contains("notes.plugin.xdef.ts") && made.out.contains("main.ts") && made.out.contains("notes.cases.xdef.ts") &&
               made.out.contains("ui/notes.view.xdef.ts") && made.out.contains("mstudio plugin check"))
            << made.out;
        const Ran checked = invoke({"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(directory)});
        expect(eq(checked.code, 0)) << checked.out << checked.err;
        expect(checked.out.contains(R"("failed":0)") && checked.out.contains(R"("case":"plugin.author.excess","status":"passed")") &&
               checked.out.contains(R"("case":"design.write.inverse","status":"passed")"))
            << checked.out;
        const Ran again = invoke({"mstudio", "plugin", "new", "notes", "--dir", mcpplibs::os::fs::utf8(directory)});
        expect(eq(again.code, 1) && (again.out + again.err).contains("there already")) << again.out << again.err;
    };

    "plugin check fails when a case fails (exit 1); no plugin there (exit 2); a tier it does not write, said why"_test = [] {
        const auto directory = scratch("broken");
        expect(eq(invoke({"mstudio", "plugin", "new", "broken", "--dir", mcpplibs::os::fs::utf8(directory)}).code, 0));
        const auto main = directory / "main.ts";
        std::string code = mcpplibs::os::fs::read(main).value_or("");
        code.replace(code.find("undo: {"), 7, "kept: {");
        (void)mcpplibs::os::fs::write_atomic(main, code);
        const Ran failed = invoke({"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(directory)});
        expect(eq(failed.code, 1) && failed.out.contains(R"("case":"plugin.undo.restores","status":"failed")")) << failed.out;
        const Ran nothing = invoke({"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(scratch("empty").parent_path())});
        expect(eq(nothing.code, 2) && (nothing.out + nothing.err).contains("plugin new")) << nothing.code << nothing.out << nothing.err;
        const Ran builtin = invoke({"mstudio", "plugin", "new", "inside", "--tier", "builtin", "--dir", mcpplibs::os::fs::utf8(scratch("inside"))});
        expect(eq(builtin.code, 1) && (builtin.out + builtin.err).contains("script plugin")) << builtin.code << builtin.out << builtin.err;
    };

    "plugin dev: served at an endpoint, reloaded on a change of its code with its state kept"_test = [] {
        const auto directory = scratch("served");
        expect(eq(invoke({"mstudio", "plugin", "new", "served", "--dir", mcpplibs::os::fs::utf8(directory)}).code, 0));
        const auto endpoints = scratch("endpoints");
        std::filesystem::create_directories(endpoints);
        Ran served{};
        std::thread running([&] {
            served = invoke({"mstudio", "plugin", "dev", mcpplibs::os::fs::utf8(directory), "--seconds", "3", "--agent-dir", mcpplibs::os::fs::utf8(endpoints)});
        });
        std::optional<meng::agent::Connection> connection;
        for (int tries = 0; tries < 100 && !connection; ++tries) {
            if (auto made = meng::agent::Connection::connect("mstudio.plugin.served", endpoints)) connection.emplace(std::move(*made));
            else std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        expect(connection.has_value()) << "its endpoint is found by name";
        if (connection) {
            expect(asked(*connection, R"({"op":"served.set","key":"kept","text":"across"})").contains(R"("exitCode":0)"));
            expect(asked(*connection, R"({"op":"served.set","key":"gone","text":"soon"})").contains(R"("exitCode":0)"));
            expect(asked(*connection, R"({"op":"undo"})").contains(R"("exitCode":0)")) << "an undo across requests";
            (void)mcpplibs::os::fs::write_atomic(directory / "main.ts", mcpplibs::os::fs::read(directory / "main.ts").value_or("") + "\n// changed\n");
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            const std::string listed = asked(*connection, R"({"op":"served.list"})");
            expect(listed.contains(R"({"key":"kept","text":"across"})") && !listed.contains("gone")) << listed;
            // Its files as a design: the agent's edit put in by a reload (its state kept), and the agent its author.
            const std::string sources = asked(*connection, R"({"op":"plugin.sources"})");
            expect(sources.contains(R"("path":"served.plugin.xdef.ts")") && sources.contains(R"("kind":"view")")) << sources;
            const std::string edited = asked(*connection, std::format(R"({{"op":"plugin.edit","path":"served.cases.xdef.ts","text":{}}})",
                                                                      meng::agent::json_text(mcpplibs::os::fs::read(directory / "served.cases.xdef.ts").value_or("") + "// by an agent\n")));
            expect(edited.contains(R"("exitCode":0)") && edited.contains(R"("author":"agent")")) << edited;
            expect(asked(*connection, R"({"op":"served.list"})").contains(R"({"key":"kept","text":"across"})")) << "the edit reloaded it, its state kept";
        }
        running.join();
        expect(eq(served.code, 0)) << served.err;
        expect(served.out.contains(R"("reloaded":"served","state":"kept")") && served.out.contains(R"("ended":true)")) << served.out;
    };
}};
