// mlibs.project: a project read from its manifests; the general rules and the workspace's, each finding with its
// place and its fix; a profile's rules only over the packages that say it; the repository's examples keep the
// general rules.
import std;
import mcpplibs.mtest;
import mlibs.project;

using namespace mcpplibs::mtest;
namespace project = mlibs::project;

namespace {

void write(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::filesystem::path repository() { return (std::filesystem::path(std::source_location::current().file_name()).parent_path() / ".." / ".." / ".." / "..").lexically_normal(); }

bool has(const std::vector<project::Finding>& findings, std::string_view rule, std::string_view where) {
    return std::ranges::any_of(findings, [&](const auto& finding) { return finding.rule == rule && finding.where == where; });
}

}  // namespace

UTest cases{"mlibs.project", [] {
    "contributions: what the packages above a front end offer it, found in the project's graph, the nearest first"_test = [] {
        // An application, the studio it depends on for its tests, and that studio's player two path steps away; a
        // workspace around the application holds a tool that offers itself to another front end.
        const auto root = temp_dir() / "contributed";
        write(root / "mcpp.toml", "[workspace]\nmembers = [\"app\", \"tools/kit\"]\n");
        write(root / "app" / "mcpp.toml",
              "[package]\nname = \"app\"\n[dependencies]\nmcpplibs.os = \"0.4.14\"\n[dev-dependencies]\nstudio.cli = { path = \"../../studio/cli\" }\n");
        write(root / ".." / "studio" / "cli" / "mcpp.toml",
              "[package]\nnamespace = \"studio\"\nname = \"cli\"\n[package.metadata.meng.contributes]\ntoolkit = { name = \"studio\", program = \"studio\" }\n"
              "[feature-deps.play]\n\"studio.player\" = { path = \"../player\" }\n");
        write(root / ".." / "studio" / "player" / "mcpp.toml",
              "[package]\nnamespace = \"studio\"\nname = \"player\"\n[package.metadata.omui.contributes]\ndev-player = \"studio-player\"\ndesigner = \"studio.designer\"\n");
        write(root / "tools" / "kit" / "mcpp.toml",
              "[package]\nnamespace = \"demo\"\nname = \"kit\"\n[package.metadata.meng.contributes]\ntoolkit = \"kit\"\n");
        // From the application: its graph (the studio, a feature's dependency of it), then the workspace's other members.
        const auto for_omui = project::contributions(root / "app", "omui");
        expect(for_omui.has_value()) << (for_omui ? "" : for_omui.error());
        if (!for_omui) return;
        expect(eq(for_omui->size(), std::size_t{2}));
        const auto player = std::ranges::find(*for_omui, std::string("dev-player"), &project::Contribution::role);
        expect(player != for_omui->end() && player->program == "studio-player" && player->name == "studio-player" && player->package == "studio.player" &&
               player->dir == (root / ".." / "studio" / "player").lexically_normal());
        const auto only = project::contributions(root / "app", "omui", "designer");
        expect(only && only->size() == 1 && only->front().program == "studio.designer");
        const auto for_meng = project::contributions(root / "app", "meng", "toolkit");
        expect(for_meng && for_meng->size() == 2) << "the studio, then the workspace's kit";
        if (for_meng && for_meng->size() == 2) {
            expect(for_meng->front().name == "studio" && for_meng->front().program == "studio") << "the nearest first";
            expect(for_meng->back().name == "kit" && for_meng->back().program == "kit" && for_meng->back().package == "demo.kit");
        }
        // Nothing offered to a front end: none; no manifest: why.
        expect(project::contributions(root / "app", "oweb").value_or(std::vector<project::Contribution>{{}}).empty());
        expect(!project::contributions(root / "nowhere", "omui").has_value());
        // How it is started: the program on PATH, else built and run in its package's directory.
        project::Contribution absent{.program = "no-such-program-anywhere", .dir = root / "app"};
        const auto started = project::launch_of(absent);
        expect(started && !started->built && started->cwd == root / "app" && started->args.size() == 4 && started->args[2] == "no-such-program-anywhere");
        expect(!project::launch_of(project::Contribution{.program = ""}).has_value()) << "a library's role has no program";
    };

    "a workspace read: its members, their names, profiles and dependencies"_test = [] {
        const auto root = temp_dir() / "space";
        write(root / "mcpp.toml", "[workspace]\nmembers = [\"libs/*\", \"app\"]\n");
        write(root / "libs" / "core" / "mcpp.toml", "[package]\nnamespace = \"demo\"\nname = \"core\"\n[dependencies]\nmcpplibs.os = \"0.4.4\"\n");
        write(root / "app" / "mcpp.toml",
              "[package]\nnamespace = \"demo\"\nname = \"app\"\n[package.metadata.openmui]\nprofile = \"app\"\n[dependencies]\ndemo.core = { path = \"../libs/core\" }\n");
        const auto read = project::read(root);
        expect(read.has_value()) << (read ? "" : read.error());
        if (!read) return;
        expect(read->workspace && read->members == std::vector<std::string>{"libs/core", "app"});
        const auto& app = read->packages.back();
        expect(app.name == "demo.app" && app.profile == "app" && app.path_dependencies == std::vector<std::string>{"libs/core"});
        expect(read->packages.front().dependencies == std::vector<std::string>{"mcpplibs.os"});
    };

    "the general rules: one project file, the name its path and its module, tests with mtest, data named as data"_test = [] {
        const auto root = temp_dir() / "bad";
        write(root / "mcpp.toml", "[workspace]\nmembers = [\"lib\"]\n");
        write(root / "lib" / "mcpp.toml", "[package]\nnamespace = \"demo\"\nname = \"other\"\n");
        write(root / "lib" / "CMakeLists.txt", "project(x)\n");
        write(root / "lib" / "package.json", "{}\n");  // another build's: nothing ships it
        write(root / "lib" / "src" / "lib.cppm", "export module demo.lib;\n");
        write(root / "lib" / "src" / "lib_test.cpp", "int main() {}\n");
        write(root / "lib" / "tests" / "g_test.cpp", "#include <gtest/gtest.h>\n");
        write(root / "lib" / "brand.ts", "import { defineTheme } from \"omui/define\";\nexport default defineTheme({});\n");
        write(root / "lib" / "omui.config.ts", "import { defineConfig } from \"omui/define\";\nexport default defineConfig({});\n");
        write(root / "stray" / "mcpp.toml", "[package]\nname = \"stray\"\n");
        const auto read = project::read(root);
        const std::array profiles{project::general(), project::workspace()};
        const auto findings = project::check(*read, profiles);
        expect(has(findings, "general.manifest", "lib/CMakeLists.txt") && has(findings, "general.manifest", "lib/package.json"));
        // A package.json the package ships is an npm package's own manifest: the product, not another build's file.
        const auto npm = temp_dir() / "npm";
        write(npm / "mcpp.toml", "[package]\nname = \"npm\"\n[pack]\ninclude = [\"package.json\", \"js/**\"]\n");
        write(npm / "package.json", "{\"name\": \"npm\"}\n");
        const auto shipped = project::read(npm);
        expect(shipped.has_value() && !has(project::check(*shipped, profiles), "general.manifest", "package.json"));
        expect(has(findings, "general.path-name", "lib/mcpp.toml"));
        expect(has(findings, "general.module-name", "lib/mcpp.toml"));
        expect(has(findings, "general.tests", "lib/src/lib_test.cpp") && has(findings, "general.tests", "lib/tests/g_test.cpp"));
        expect(has(findings, "general.data-names", "lib/brand.ts"));
        expect(!has(findings, "general.data-names", "lib/omui.config.ts")) << "a tool's configuration is named for its tool";
        expect(has(findings, "workspace.members", "stray/mcpp.toml"));
        expect(std::ranges::all_of(findings, [](const auto& finding) { return !finding.fix.empty(); })) << "every finding says what to do";
    };

    "the layout: entries and directories as the manifest says, code apart from data, a file found by its entry"_test = [] {
        const auto root = temp_dir() / "film";
        write(root / "mcpp.toml",
              "[package]\nname = \"film\"\n[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"\nteaser = \"src/film.ts#teaser\"\ngone = \"src/gone.ts\"\n"
              "[package.metadata.openmui.directories]\nshots = { holds = \"code\", doc = \"one module a shot\" }\nboards = { holds = \"data\" }\nnotes = {}\nsrc = { holds = \"code\", doc = \"mine\" }\nempty = { holds = \"data\", doc = \"nothing yet\" }\n");
        write(root / "src" / "film.ts", "export default 1;\nexport const teaser = 2;\n");
        write(root / "src" / "figure.glb", "glTF");
        write(root / "shots" / "fall.ts", "export default 3;\n");
        write(root / "boards" / "one.webp", "RIFF");
        write(root / "notes" / "a.md", "a\n");
        write(root / "data" / "keys.keymap.xdef.ts", "export default {};\n");
        write(root / "data" / "tool.ts", "export default {};\n");
        write(root / "assets" / "sea.weba", "webm");
        write(root / "tests" / "expected.png", "png");
        write(root / "out" / "film.mp4", "mp4");
        const auto read = project::read(root);
        expect(fatal(read.has_value() && read->packages.size() == 1)) << (read ? "" : read.error());
        const project::Package& film = read->packages.front();
        expect(!std::ranges::contains(film.files, std::string("out/film.mp4"))) << "what is made is not a source";
        const auto teaser = project::entry_of(film, "teaser"), direct = project::entry_of(film, "src/film.ts#teaser"), wrong = project::entry_of(film, "trailer");
        expect(teaser && teaser->file == "src/film.ts" && teaser->value == "teaser" && direct && direct->value == "teaser");
        expect(!wrong && wrong.error().contains("film") && wrong.error().contains("teaser")) << "refused with the entries there are";
        expect(project::directory_of(film, "shots/fall.ts") && project::directory_of(film, "shots/fall.ts")->doc == "one module a shot" && !project::directory_of(film, "README.md"));
        expect(project::kind_of("src/film.ts") == project::Holds::code && project::kind_of("data/keys.keymap.xdef.ts") == project::Holds::data && project::kind_of("assets/sea.weba") == project::Holds::data);
        const auto findings = project::check(*read, std::array{project::general()});
        const auto said = [&](std::string_view text) { return std::ranges::any_of(findings, [&](const auto& finding) { return finding.rule == "general.layout" && finding.text.contains(text); }); };
        expect(said("the entry gone is src/gone.ts") && !said("the entry film") && said("src/ is every project's") && said("boards/ is not explained") && said("notes/ does not say what it holds") && said("empty/ is said and is not there"));
        expect(has(findings, "general.layout", "src/figure.glb") && has(findings, "general.layout", "data/tool.ts") && !has(findings, "general.layout", "data/keys.keymap.xdef.ts") && !has(findings, "general.layout", "tests/expected.png"));
    };

    "domains declared and plugins contributed: read, gathered, and held to their rules"_test = [] {
        const auto root = temp_dir() / "domains";
        write(root / "mcpp.toml", "[workspace]\nmembers = [\"film\", \"tools\", \"bad\"]\n");
        write(root / "film" / "mcpp.toml", "[package]\nname = \"film\"\n[package.metadata.openmui]\nprofile = \"film\"\ndomains = [\"hanim\", \"ui\"]\n");
        write(root / "tools" / "mcpp.toml",
              "[package]\nnamespace = \"demo\"\nname = \"tools\"\n[package.metadata.openmui]\ndomains = [\"ui\", \"meng.world\"]\n"
              "[package.metadata.mstudio.contributes]\nplugin = [{ name = \"vector\", file = \"ui/vector.plugin.xdef.json\" }, { name = \"notes\", file = \"notes/notes.plugin.xdef.json\" }]\n"
              "[package.metadata.meng.contributes]\ntoolkit = { name = \"tools\", program = \"demo-tools\" }\n");
        write(root / "tools" / "ui" / "vector.plugin.xdef.json", "{}\n");
        write(root / "bad" / "mcpp.toml",
              "[package]\nname = \"bad\"\n[package.metadata.openmui]\ndomains = [\"Hanim\", \"ui\", \"ui\", \"meng..world\", \"2d\"]\n"
              "[package.metadata.mstudio.contributes]\nplugin = { name = \"empty\" }\n");
        const auto read = project::read(root);
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        const auto film = std::ranges::find(read->packages, std::string("film"), &project::Package::name);
        expect(fatal(film != read->packages.end()));
        expect(film->domains == std::vector<std::string>{"hanim", "ui"}) << "a package's domains, in the order said";
        expect(film->profile == "film") << "beside its profile, in the same table";
        const auto declared = project::domains_of(*read);
        expect(eq(declared.size(), std::size_t{6})) << "each once: hanim ui meng.world Hanim meng..world 2d";
        expect(declared.size() >= 3 && declared[0] == "hanim" && declared[1] == "ui" && declared[2] == "meng.world") << "in the order said, the first saying kept";
        const auto tools = std::ranges::find(read->packages, std::string("demo.tools"), &project::Package::name);
        expect(fatal(tools != read->packages.end()));
        expect(eq(tools->contributes.size(), std::size_t{3})) << "two plugins and a toolkit";
        const auto plugins = project::contributions(root / "tools", "mstudio", "plugin");
        expect(plugins && plugins->size() == 3 && (*plugins)[0].name == "vector" && (*plugins)[0].file == "ui/vector.plugin.xdef.json"
               && (*plugins)[0].program.empty() && (*plugins)[1].name == "notes" && (*plugins)[2].package == "bad")
            << "several of one role, each naming its file; the package's own first, then its workspace's";
        const auto findings = project::check(*read, std::array{project::general()});
        expect(!has(findings, "general.domains", "film/mcpp.toml") && !has(findings, "general.domains", "tools/mcpp.toml"));
        const auto said = [&](std::string_view text) {
            return std::ranges::any_of(findings, [&](const auto& finding) { return finding.rule == "general.domains" && finding.text.contains(text); });
        };
        expect(said("\"Hanim\" is not a name") && said("\"meng..world\" is not a name") && said("\"2d\" is not a name")) << "a domain is a lower-case dotted name";
        expect(said("\"ui\" is said twice"));
        expect(has(findings, "general.contributions", "tools/notes/notes.plugin.xdef.json")) << "a file named that is not there";
        expect(!has(findings, "general.contributions", "tools/ui/vector.plugin.xdef.json")) << "one that is there";
        expect(has(findings, "general.contributions", "bad/mcpp.toml")) << "a contribution filled by nothing";
    };

    "a profile's rules look only at the packages that say it"_test = [] {
        const auto root = temp_dir() / "profiled";
        write(root / "mcpp.toml", "[workspace]\nmembers = [\"a\", \"b\"]\n");
        write(root / "a" / "mcpp.toml", "[package]\nname = \"a\"\n[package.metadata.openmui]\nprofile = \"app\"\n");
        write(root / "b" / "mcpp.toml", "[package]\nname = \"b\"\n");
        const project::Profile app{"app", "test", {{"app.seen", "test", [](const project::Project&, const project::Package& package, std::vector<project::Finding>& out) {
                                                       out.push_back({"app.seen", package.relative, "seen", "-"});
                                                   }}}};
        const auto findings = project::check(*project::read(root), std::array{app});
        expect(findings.size() == 1 && findings.front().where == "a");
    };

    "the repository's examples and showcases keep the general rules and their profiles (every owner's, as data)"_test = [] {
        // A tree without them (omui split out alone) has no corpus to hold: said, not passed.
        if (!std::filesystem::exists(repository() / "examples")) {
            skip("no examples/ here: a tree without the repository's examples and showcases (a split)");
            return;
        }
        auto declared = project::profiles_in(repository());
        expect(declared.has_value()) << (declared ? "" : declared.error());
        if (!declared) return;
        std::vector<project::Profile> all{project::general()};
        std::ranges::move(*declared, std::back_inserter(all));
        std::set<std::string> names;
        for (const auto& profile : all) names.insert(profile.name);
        expect(names.contains("app") && names.contains("extension") && names.contains("film") && names.contains("game")) << "omui's, hanim's and meng's";
        std::error_code error;
        std::size_t examples = 0;
        std::vector<std::filesystem::path> corpus;
        for (const auto* place : {"examples", "showcase", "modules/projects/omui/apps"})
            for (const auto& entry : std::filesystem::directory_iterator(repository() / place, error)) corpus.push_back(entry.path());
        for (const auto& entry : corpus | std::views::transform([](const auto& path) { return std::filesystem::directory_entry(path); })) {
            if (!std::filesystem::exists(entry.path() / "mcpp.toml")) continue;
            ++examples;
            const auto read = project::read(entry.path());
            expect(read.has_value()) << (read ? "" : read.error());
            if (!read) continue;
            for (const auto& finding : project::check(*read, all))
                expect(false) << std::format("{}: {}: {} — {}", entry.path().filename().string(), finding.where, finding.text, finding.rule);
        }
        expect(examples >= 18);
    };

    "a declared profile: its conditions over a package (metadata, files by glob, dependencies, any of them)"_test = [] {
        const auto profiles = project::profiles_from(R"({"$format":"profile@1","profile":{"demo":{"doc":"d","rules":[
            {"id":"demo.who","doc":"says who","metadata":["id"],"fix":"id = …"},
            {"id":"demo.test","doc":"a test","file":"tests/**.cpp","fix":"write one"},
            {"id":"demo.uses","doc":"uses x","anyOf":[{"dependsOn":"x.core"},{"file":"src/*.x"}],"fix":"depend on x.core"}]}}})", "demo.profile.xdef.json");
        expect(profiles.has_value() && profiles->size() == 1) << (profiles ? "" : profiles.error());
        if (!profiles) return;
        const auto root = temp_dir() / "declared";
        write(root / "mcpp.toml", "[package]\nname = \"demo\"\n[package.metadata.openmui]\nprofile = \"demo\"\n");
        write(root / "tests" / "deep" / "one_test.cpp", "int x;\n");
        const auto findings = project::check(*project::read(root), *profiles);
        expect(findings.size() == 2 && has(findings, "demo.who", "mcpp.toml") && has(findings, "demo.uses", "mcpp.toml")) << "the test is found, two hold not";

        // A table's values said as dotted keys, the table itself said.
        const auto nested = project::profiles_from(R"({"$format":"profile@1","profile":{"demo":{"doc":"d","rules":[
            {"id":"demo.runtime","doc":"says its runtime","metadata":["runtime", "runtime.openmui"],"fix":"openmui = …"}]}}})", "demo.profile.xdef.json");
        expect(fatal(nested.has_value())) << (nested ? "" : nested.error());
        write(root / "mcpp.toml", "[package]\nname = \"demo\"\n[package.metadata.openmui]\nprofile = \"demo\"\n[package.metadata.openmui.runtime]\nneeds = [\"agent\"]\n");
        expect(has(project::check(*project::read(root), *nested), "demo.runtime", "mcpp.toml")) << "no openmui in it";
        write(root / "mcpp.toml", "[package]\nname = \"demo\"\n[package.metadata.openmui]\nprofile = \"demo\"\n[package.metadata.openmui.runtime]\nopenmui = \"0.4\"\n");
        const auto read = project::read(root);
        expect(project::check(*read, *nested).empty() && eq(read->packages.front().metadata.at("runtime.openmui"), std::string("0.4")));
        expect(!project::profiles_from(R"({"$format":"profile@1","profile":{"x":{"rules":[{"id":"x.y"}]}}})", "x.profile.xdef.json")) << "a rule needs a condition";
        expect(!project::profiles_from(R"({"profile":{}})", "x.profile.xdef.json")) << "its format first";
    };
}};
