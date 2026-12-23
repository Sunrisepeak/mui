// omui's project commands (D-150): the help names them; doctor says what is
// there and what each tool is for, as records for an agent; new lists its
// templates (TypeScript first) and refuses one it does not have — before any
// tool runs; check, in a project, finds what is not erasable TypeScript and
// what a view document gets wrong, where each is, in one list.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import omui.cli;
import omui.core;
import omui.entry.launcher;
import meng.agent;
import omui.mcp;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

struct Ran {
    int code;
    std::string out, err;
};

Ran invoke(std::vector<std::string> args) {
    std::ostringstream out, err;
    const auto code = cli::run(args, out, err);
    return {code, out.str(), err.str()};
}

// The TypeScript template's manifest: omui's project directory is four up from here (tools/cli/tests/cli) in this tree
// and in omui's repository; the templates are its sdk/templates here, its templates/ there.
std::optional<std::string> template_manifest_text() {
    const auto project = (std::filesystem::path(std::source_location::current().file_name()).parent_path() / ".." / ".." / ".." / "..").lexically_normal();
    if (auto text = mcpplibs::os::fs::read(project / "sdk/templates/app-ts/mcpp.toml.in")) return *text;
    if (auto text = mcpplibs::os::fs::read(project / "templates/app-ts/mcpp.toml.in")) return *text;
    return std::nullopt;
}

// What a command wrote: the data records of an operation's answer (the subject `omui`), or the step records of the
// commands that hold a terminal (dev, run); an answer's error and result records are not what it wrote.
std::vector<Value> records(const std::string& text) {
    std::vector<Value> out;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        auto value = parse_json(line);
        if (!value) continue;
        if (!value->get("kind")) out.push_back(std::move(*value));
        else if (value->get("kind")->as_string() == "data" && value->get("data")) out.push_back(*value->get("data"));
    }
    return out;
}

}  // namespace

static UTest cases{"cli.project", [] {
    "a TypeScript application of this release runs through the player the tool ships (E2): its manifest names that version"_test = [] {
        const std::string version(omui::cli::release_version);
        expect(omui::cli::names_shipped_player(std::format("[dependencies]\nomui.entry.player = \"{}\"\n", version))) << "the template's line";
        expect(!omui::cli::names_shipped_player("[dependencies]\nomui.entry.player = { path = \"../../modules/projects/omui/entry/player\" }\n"))
            << "a checkout's path: built from it";
        expect(!omui::cli::names_shipped_player("[dependencies]\nomui.entry.player = \"0.0.9\"\n")) << "another release's: built";
        expect(!omui::cli::names_shipped_player("[dependencies]\nomui.sdk = \"0.1.0\"\n") && !omui::cli::names_shipped_player("not toml [")) << "none, or no manifest";
        // The template's manifest names it, at the template package's version.
        const auto template_manifest = template_manifest_text();
        expect(template_manifest && template_manifest->contains("omui.entry.player = \"{{self.version}}\"")) << "a new project's player is its release's";
    };

    "an application that declares its runtime (E3b): omui run starts it through omui-launch when one is installed"_test = [] {
        expect(omui::cli::declares_runtime("[package.metadata.openmui.runtime]\nopenmui = \"0.4\"\n")) << "the template's section";
        expect(omui::cli::declares_runtime("[package]\nname = \"a\"\n[package.metadata.openmui]\nkind = \"app\"\nruntime = { openmui = \"0.4\" }\n"))
            << "inline, the same table";
        expect(!omui::cli::declares_runtime("[package.metadata.openmui]\nkind = \"app\"\n")) << "none declared: the tool's own player";
        expect(!omui::cli::declares_runtime("[package.metadata.openmui]\nruntime = \"0.4\"\n")) << "not a table: not a declaration";
        expect(!omui::cli::declares_runtime("not toml [")) << "no manifest";
        const auto template_manifest = template_manifest_text();
        std::string made = template_manifest.value_or("");  // as `omui new` fills it
        for (const auto& [placeholder, value] : {std::pair{std::string_view("{{project.name}}"), std::string_view("hello")},
                                                 std::pair{std::string_view("{{self.version}}"), omui::cli::release_version}})
            for (auto at = made.find(placeholder); at != std::string::npos; at = made.find(placeholder, at + value.size())) made.replace(at, placeholder.size(), value);
        expect(omui::cli::declares_runtime(made) && omui::cli::names_shipped_player(made)) << "a new project declares the runtime it runs on";
    };

    "what omui-launch reads is the manifest as JSON, written beside it (E3b): the declaration the same, left alone when unchanged"_test = [] {
        const auto app = temp_dir() / "snapshot-app";
        std::filesystem::create_directories(app);
        std::ofstream(app / "mcpp.toml", std::ios::binary)
            << "[package]\nname = \"snapshot-app\"\n[package.metadata.openmui.runtime]\nopenmui = \"0.5\"\nneeds = [\"agent\", \"gpu\"]\nruntime = \"=0.1.0\"\n";
        const auto written = omui::cli::write_snapshot(app);
        expect(fatal(written.has_value())) << (written ? "" : written.error());
        const auto file = app / "mcpp.toml.json";
        const auto text = mcpplibs::os::fs::read(file);
        expect(fatal(text.has_value()));
        const auto wanted = omui::launcher::declared(*text);
        expect(fatal(wanted.has_value())) << (wanted ? "" : wanted.error());
        expect(eq(wanted->openmui, std::string("0.5")) && eq(wanted->needs, std::vector<std::string>{"agent", "gpu"}) && eq(wanted->runtime, std::string("=0.1.0")));
        const auto before = std::filesystem::last_write_time(file) - std::chrono::hours(1);
        std::filesystem::last_write_time(file, before);
        expect(omui::cli::write_snapshot(app).has_value() && std::filesystem::last_write_time(file) == before) << "the same words: not written again";
        std::ofstream(app / "mcpp.toml", std::ios::binary) << "not toml [";
        const auto broken = omui::cli::write_snapshot(app);
        expect(!broken && broken.error().starts_with("mcpp.toml:1:")) << (broken ? "" : broken.error());
    };

    "omui doctor holds every example and showcase to its profile (D-207): the general rules, an app's, none found"_test = [] {
        const auto repository = (std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / ".." / ".." / ".." / ".." / ".." / "..").lexically_normal();
        if (!std::filesystem::exists(repository / "examples"))
            skip("no examples/ here: a tree without the repository's examples and showcases (a split)");
        std::size_t checked = 0;
        std::error_code error;
        for (const std::string_view place : {"examples", "showcase"})
            for (const auto& entry : std::filesystem::directory_iterator(repository / place, error)) {
                if (!std::filesystem::exists(entry.path() / "mcpp.toml")) continue;
                ++checked;
                const auto ran = invoke({"omui", "doctor", "--dir", mcpplibs::os::fs::utf8(entry.path())});
                for (const auto& record : records(ran.out))
                    if (record.get("rule"))
                        expect(false) << std::format("{}: {} {}: {}", mcpplibs::os::fs::utf8(entry.path().filename()), record.get("rule")->as_string(),
                                                     record.get("where")->as_string(), record.get("problem")->as_string());
            }
        expect(checked >= 18);
    };

    "omui doctor's profile is its declaration's snapshot; a project that breaks the rules is told each fix"_test = [] {
        // The profile omui carries is its declaration's snapshot as it is now (omui-gen embed makes it again): tools/cli's,
        // two up from here wherever omui is.
        const auto cli = (std::filesystem::path(std::source_location::current().file_name()).parent_path() / ".." / "..").lexically_normal();
        std::ifstream declared(cli / "omui.profile.xdef.json", std::ios::binary);
        expect(std::string{std::istreambuf_iterator<char>(declared), {}} == std::string(omui::cli::omui_profile))
            << "run omui-gen embed modules/projects/omui/tools/cli/omui.profile.xdef.json --module omui.cli --name omui_profile --namespace omui::cli --out modules/projects/omui/tools/cli/src/generated";
        // A project that breaks them says so, each finding with its fix.
        const auto bad = temp_dir() / "bad-app";
        std::filesystem::create_directories(bad);
        std::ofstream(bad / "mcpp.toml", std::ios::binary) << "[package]\nname = \"bad\"\n[package.metadata.openmui]\nkind = \"app\"\n";
        std::ofstream(bad / "CMakeLists.txt", std::ios::binary) << "project(bad)\n";
        const auto ran = invoke({"omui", "doctor", "--dir", mcpplibs::os::fs::utf8(bad)});
        std::set<std::string> rules;
        for (const auto& record : records(ran.out))
            if (record.get("rule") && record.get("fix")) rules.insert(std::string(record.get("rule")->as_string()));
        expect(ran.code == 1);
        expect(rules.contains("general.manifest") && rules.contains("app.identity") && rules.contains("app.entry") && rules.contains("app.headless-test"))
            << ran.out;
    };

    "omui doctor reads a declared runtime as omui-launch does (E3b): what it would refuse is a finding; else the runtime it takes"_test = [] {
        const auto app = temp_dir() / "runtime-app";
        std::filesystem::create_directories(app);
        const auto doctor = [&](std::string_view runtime_section) {
            std::ofstream(app / "mcpp.toml", std::ios::binary) << "[package]\nname = \"runtime-app\"\n[package.metadata.openmui]\nkind = \"app\"\n"
                                                               << "[package.metadata.openmui.runtime]\n" << runtime_section;
            return invoke({"omui", "doctor", "--dir", mcpplibs::os::fs::utf8(app)});
        };
        const auto finding = [](const Ran& ran) -> std::optional<Value> {
            for (auto& record : records(ran.out))
                if (record.get("rule") && record.get("rule")->as_string() == "app.runtime") return record;
            return std::nullopt;
        };
        const auto runtime_record = [](const Ran& ran) -> std::optional<Value> {
            for (auto& record : records(ran.out))
                if (record.get("tool") && record.get("tool")->as_string() == "omui-runtime") return record;
            return std::nullopt;
        };
        // What the profile's presence check passes and the launcher refuses: each a finding with the launcher's words.
        for (const auto& [section, said] : {std::pair{std::string_view("openmui = \"0.4\"\nruntime = \"0.1.0\"\n"), std::string_view("runtime = \"=0.1.0\"")},
                                            std::pair{std::string_view("openmui = \"4\"\n"), std::string_view("major and minor")},
                                            std::pair{std::string_view("openmui = \"0.4\"\nneeds = [1]\n"), std::string_view("a list of capabilities")}}) {
            const auto ran = doctor(section);
            const auto found = finding(ran);
            expect(ran.code == 1 && found && found->get("problem")->as_string().contains(said) && found->get("fix")) << section << ran.out;
            expect(!runtime_record(ran)) << "no runtime is chosen for a declaration the launcher refuses";
        }
        // A sound one: no finding of it, and the runtime it takes — the directory of one installed, or why none is and
        // the command that installs one; never required (omui run falls back to the tool's player).
        const auto sound = doctor("openmui = \"0.5\"\nneeds = [\"agent\"]\n");  // the specification this runtime line was released with
        const auto record = runtime_record(sound);
        expect(!finding(sound) && record.has_value()) << sound.out;
        if (!record) return;
        expect(record->get("required") && !record->get("required")->as_bool()) << record->json();
        const bool found = record->get("found") && record->get("found")->type() == Value::Type::text && record->get("version");
        expect(found || (record->get("install") && record->get("install")->as_string() == "xlings install omui-runtime@0.1" && record->get("why")))
            << record->json();
    };

    "the help names the project commands first"_test = [] {
        // The tool kernel's tree, made from the catalog (D-324): each command with its catalog's line.
        const auto ran = invoke({"omui"});
        expect(eq(ran.code, 0));
        for (const auto* command : {"    new ", "    dev ", "    run ", "    build ", "    test ", "    doctor ", "    api ", "    agent ", "    page "})
            expect(ran.out.contains(command)) << command << ran.out;
        expect(ran.out.find("    new ") < ran.out.find("    agent ")) << "a project's commands before the running applications'";
        expect(invoke({"--version"}).out.contains("omui 0.1.0"));
    };

    "omui mcp: the command line's commands as tools — one that reads runs, one that writes something to keep asks the user first"_test = [] {
        // A client that cannot ask the user itself (no elicitation).
        struct Lines final : mcp::Transport {
            std::deque<std::string> in;
            std::vector<Value> out;
            std::optional<std::string> read() override {
                if (in.empty()) return std::nullopt;
                std::string line = std::move(in.front());
                in.pop_front();
                return line;
            }
            void write(std::string_view line) override {
                if (auto value = parse_json(line)) out.push_back(std::move(*value));
            }
        } client;
        const auto call = [](int id, std::string_view tool, Value args) {
            return Value{}.set("jsonrpc", "2.0").set("id", id).set("method", "tools/call").set("params", Value{}.set("name", tool).set("arguments", std::move(args))).json();
        };
        client.in = {Value{}.set("jsonrpc", "2.0").set("id", 1).set("method", "initialize").set("params", Value{}.set("protocolVersion", "2025-06-18").set("capabilities", Value(Value::Map{}))).json(),
                     Value{}.set("jsonrpc", "2.0").set("id", 2).set("method", "tools/list").json(),
                     call(3, "omui_doctor", Value(Value::Map{})),
                     call(4, "omui_package", Value(Value::Map{}))};
        mcp::Server server({.directory = std::filesystem::temp_directory_path() / "omui-cli-mcp", .commands = parse_json(cli::ops::listing).value_or(Value{}),
                            .run_command = cli::run_for_agent, .every_tool = true});
        server.serve(client);
        const auto reply = [&](int id) -> const Value* {
            for (const Value& message : client.out)
                if (message.get("id") && message.get("id")->as_int() == id) return message.get("result");
            return nullptr;
        };
        const Value* listed = reply(2);
        std::set<std::string> names;
        if (listed && listed->get("tools") && listed->get("tools")->list())
            for (const Value& tool : *listed->get("tools")->list()) names.insert(std::string(tool.get("name")->as_string()));
        for (const auto* name : {"omui_doctor", "omui_build", "omui_test", "omui_replay", "omui_package", "omui_new"})
            expect(names.contains(name)) << name;
        const Value* doctor = reply(3);
        const Value* ran = doctor && doctor->get("structuredContent") ? doctor->get("structuredContent")->get("data") : nullptr;
        expect(ran && ran->get("exit") && ran->get("out")->as_string().contains("\"tool\":\"mcpp\"")) << (doctor ? doctor->json() : std::string("none"));
        const Value* package = reply(4);
        expect(package && package->get("isError")->as_bool() && package->json().contains("needs the user's confirmation") && package->json().contains("needs_answer"))
            << (package ? package->json() : std::string("none"));
        expect(!package || !package->json().contains("exited")) << "nothing run before the user says so";
    };

    "doctor: each tool, found or not, required or not, what it is for"_test = [] {
        const auto ran = invoke({"omui", "doctor", "--json"});
        const auto list = records(ran.out);
        expect(eq(list.size(), std::size_t{4})) << ran.out;
        std::vector<std::string> tools;
        for (const auto& item : list) {
            const auto* tool = item.get("tool");
            expect(tool && item.get("required") && item.get("for") && item.get("found")) << item.json();
            if (tool) tools.emplace_back(tool->as_string());
        }
        expect(eq(tools, std::vector<std::string>{"mcpp", "xlings", "tsc", "esbuild"}));
        const bool required_missing = std::ranges::any_of(list, [](const Value& item) {
            return item.get("required")->as_bool() && item.get("found")->is_null();
        });
        expect(eq(ran.code, required_missing ? 1 : 0));
    };

    "new: the templates, TypeScript first; one it has not is refused before mcpp runs"_test = [] {
        const auto listed = records(invoke({"omui", "templates"}).out);
        expect(!listed.empty() && listed.front().get("template")->as_string() == "app-ts");
        expect(listed.back().get("template")->as_string() == "<package>:<name>") << "and how another package's is named";
        const auto refused = invoke({"omui", "new", "x", "--template", "app-lua"});
        expect(eq(refused.code, 1));
        for (const std::string_view misshapen : {":docs", "oweb:", "a:b:c"}) expect(eq(invoke({"omui", "new", "x", "--template", std::string(misshapen)}).code, 1)) << misshapen;
        expect(refused.out.contains("no template `app-lua`") && refused.out.contains(R"("code":"invalid-argument")")) << refused.out;
    };

    "check in a project: TypeScript that is not erasable and a view document's mistake, where each is, as records"_test = [] {
        const auto root = temp_dir() / "project";
        std::filesystem::create_directories(root / "contracts");
        std::filesystem::create_directories(root / "design");
        std::filesystem::create_directories(root / "target" / "skipped");
        std::ofstream(root / "mcpp.toml") << "[package]\nname = \"probe\"\n";
        std::ofstream(root / "contracts" / "dial.contract.xdef.ts") << "import { defineContract } from \"openmui/define\";\nenum Size { S }\n"
                                                                      "export default defineContract({ dial: { role: \"slider\", doc: \"A dial.\" } });\n";
        std::ofstream(root / "design" / "main.view.xdef.json") << R"({"omui": "0.1", "view": {"root": {"type": "colum", "id": "page"}}})";
        std::ofstream(root / "target" / "skipped" / "bad.ts") << "enum Ignored { A }\n";  // builds are not sources
        const auto here = std::filesystem::current_path();
        std::filesystem::current_path(root);
        const auto ran = invoke({"omui", "check", "--json"});
        std::filesystem::current_path(here);
        expect(eq(ran.code, 1)) << ran.out + ran.err;
        const auto found = records(ran.out);
        expect(eq(found.size(), std::size_t{2})) << ran.out;
        const auto erasable = std::ranges::find_if(found, [](const Value& v) { return v.get("code")->as_string() == "erasable"; });
        expect(erasable != found.end() && erasable->get("file")->as_string() == "contracts/dial.contract.xdef.ts" && erasable->get("line")->as_int() == 2)
            << ran.out;
        expect(std::ranges::any_of(found, [](const Value& v) { return v.get("file")->as_string() == "design/main.view.xdef.json"; })) << ran.out;
    };

    "deps, tools and config read the project here: each dependency by its kind; a tool not installed is said; the config over the defaults"_test = [] {
        const auto root = temp_dir() / "manifest";
        std::filesystem::create_directories(root);
        std::ofstream(root / "mcpp.toml") << "[package]\nname = \"probe\"\n\n[dependencies]\nmcpplibs.os = \"0.4.1\"\n"
                                              "\"omui.lang\" = { path = \"../lang\" }\n\n[dev-dependencies]\nmcpplibs.mtest = \"0.5.0\"\n\n"
                                              "[xlings.workspace]\n\"xim:no-such-tool-for-omui\" = { version = \"1.0.0\", when = \"dev\" }\n";
        std::ofstream(root / "omui.config.ts") << "import { defineConfig } from \"omui/define\";\nexport default defineConfig({ agent: { release: \"dual-user\" } });\n";
        const auto here = std::filesystem::current_path();
        std::filesystem::current_path(root);
        const auto deps = invoke({"omui", "deps", "--json"});
        const auto tools = invoke({"omui", "tools", "--json"});
        const auto config = invoke({"omui", "config", "--json"});
        std::filesystem::current_path(here);
        const auto listed = records(deps.out);
        expect(eq(deps.code, 0) && eq(listed.size(), std::size_t{3})) << deps.out + deps.err;
        expect(std::ranges::any_of(listed, [](const Value& v) { return v.get("package")->as_string() == "mcpplibs.os" && v.get("version")->as_string() == "0.4.1"; }));
        expect(std::ranges::any_of(listed, [](const Value& v) { return v.get("package")->as_string() == "omui.lang" && v.get("path")->as_string() == "../lang"; }));
        expect(std::ranges::any_of(listed, [](const Value& v) { return v.get("package")->as_string() == "mcpplibs.mtest" && v.get("kind")->as_string() == "dev-dependencies"; }));
        const auto named = records(tools.out);
        expect(eq(tools.code, 1) && eq(named.size(), std::size_t{1}) && !named.front().get("installed")->as_bool()) << tools.out + tools.err;
        const auto read = records(config.out);
        expect(eq(config.code, 0) && !read.empty()) << config.out + config.err;
        if (!read.empty()) {
            expect(read.front().get("agent")->get("release")->as_string() == "dual-user") << "omui.config.ts over the default";
            expect(read.front().get("record")->get("development")->as_string() == "full") << "the default where it says nothing";
            expect(read.front().get("designer")->get("development")->as_bool() && !read.front().get("designer")->get("release")->as_bool())
                << "the designer linked in development, left out of a release";
        }
    };

    "the designer as omui.config.ts says, found at run time: Meng Studio's development player when the project has it, omui's own development mode when not"_test = [] {
        const auto root = temp_dir() / "designer";
        std::filesystem::create_directories(root);
        // A project the player runs (it names the player's entry); mcpp stops at once: the commands are what is looked at.
        std::ofstream(root / "mcpp.toml") << "[package\nomui.entry.player = { path = \"player\" }\n";
        const auto here = std::filesystem::current_path();
        std::filesystem::current_path(root);
        struct Step {
            std::string command, cwd, said;
        };
        const auto step_of = [](std::vector<std::string> line) {
            const auto whole = invoke(std::move(line));
            const auto ran = records(whole.out);
            Step step{.said = whole.err + whole.out};  // what it said: live (a terminal's command), or in its answer
            if (!ran.empty()) {
                for (const Value& part : *ran.front().get("command")->list()) step.command += std::string(part.as_string()) + " ";
                if (const Value* cwd = ran.front().get("cwd")) step.cwd = std::string(cwd->as_string());
            }
            return step;
        };
        // Without Meng Studio: development mode is the application's own player — hot reload and the agent endpoint —, said so.
        const Step developing = step_of({"omui", "dev", "--json"});
        const Step shipping = step_of({"omui", "build", "--release", "--json"});
        std::ofstream(root / "omui.config.ts") << "import { defineConfig } from \"omui/define\";\n"
                                                  "export default defineConfig({ designer: { development: false, release: true } });\n";
        const Step plain = step_of({"omui", "dev", "--json"});
        const Step tool = step_of({"omui", "build", "--release", "--json"});
        std::ofstream(root / "omui.config.ts") << "import { defineConfig } from \"omui/define\";\n"
                                                  "export default defineConfig({ designer: { release: \"yes\" } });\n";
        const auto refused = invoke({"omui", "build", "--json"});
        std::filesystem::remove(root / "omui.config.ts");
        // With Meng Studio in the project (a dev-dependency that offers omui its development player and host): its player
        // is started, built in its own package's directory, the application given by its absolute directory.
        std::ofstream(root / "mcpp.toml") << "[package]\nname = \"app\"\n[dependencies]\nomui.entry.player = { path = \"player\" }\n"
                                             "[dev-dependencies]\nstudio.player = { path = \"../studio-offer\" }\n";
        std::filesystem::create_directories(temp_dir() / "studio-offer");
        std::ofstream(temp_dir() / "studio-offer" / "mcpp.toml") << "[package]\nnamespace = \"studio\"\nname = \"player\"\n"
                                                                    "[package.metadata.omui.contributes]\ndev-player = \"studio-player\"\ndev-host = \"studio-devhost\"\n";
        const Step studied = step_of({"omui", "dev", "--json"});
        std::filesystem::current_path(here);
        // As the command sees them: the working directory is canonical, and the tests' directory may be reached by a link.
        const std::string absolute = mcpplibs::os::fs::utf8(std::filesystem::canonical(root));
        const std::string offer = mcpplibs::os::fs::utf8(std::filesystem::canonical(temp_dir() / "studio-offer"));
        expect(developing.command.contains("mcpp run -- --dev") && developing.said.contains("Meng Studio") && developing.said.contains("mstudio.player"))
            << developing.command << developing.said;
        expect(shipping.command.contains("build --release") && !shipping.said.contains("mstudio.designer")) << shipping.command;
        expect(plain.command.contains("run -- --dev") && !plain.said.contains("Meng Studio")) << "the designer off: nothing to say";
        expect(tool.command.contains("build --release") && !tool.command.contains("--features") && tool.said.contains("mstudio.designer"))
            << "a release that ships its designer links it itself: " << tool.said;
        expect(eq(refused.code, 1) && refused.out.contains("designer.release is true or false")) << refused.out;
        expect(studied.command.contains(std::format("mcpp run -q studio-player -- --manifest {} --dev", absolute)) &&
               studied.cwd == offer)
            << studied.command << " in " << studied.cwd;
        // A C++ application (its own main): Meng Studio's development host when there, which builds it and draws it in its window (W16).
        std::filesystem::current_path(root);
        std::ofstream(root / "mcpp.toml") << "[package]\nname = \"app\"\n[dev-dependencies]\nstudio.player = { path = \"../studio-offer\" }\n";
        const Step hosted = step_of({"omui", "dev", "--json"});
        std::ofstream(root / "mcpp.toml") << "[package\n";
        const Step alone = step_of({"omui", "dev", "--json"});
        std::filesystem::current_path(here);
        expect(hosted.command.contains(std::format("mcpp run -q studio-devhost -- --project {}", absolute))) << hosted.command;
        expect(alone.command.starts_with("mcpp run") && alone.said.contains("Meng Studio")) << alone.command << alone.said;
    };
}};

