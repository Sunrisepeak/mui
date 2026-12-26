module omui.devtools.check;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.hash;
import omui.devtools.atspi;
import omui.devtools.templates;
import mlibs.devtools.run;
import omui.devtools.support;

namespace omui::devtools::check {

namespace run = mlibs::devtools::run;

using namespace support;
namespace fs = std::filesystem;
using json = nlohmann::json;

int features(const fs::path& root) {
    const auto [tested, said] = mcpp(root, {"test", "-p", "mlibs.features"});
    if (tested != 0 || !has_line(said, "sink: stdout", true)) {
        std::cout << said;
        return failed("sink-stdout (the default) did not build and pass");
    }
    std::cout << "ok   sink-stdout (the default) builds and passes\n";

    // The consumer, standalone, in a directory of its own.
    const fs::path consumer = fs::temp_directory_path() / std::format("omui-features-consumer-{}", std::random_device{}());
    std::error_code error;
    fs::create_directories(consumer / "tests", error);
    std::string manifest = mcpplibs::os::fs::read(root / "tools/ci/features-consumer/mcpp.toml.in").value_or("");
    const std::string repository = mcpplibs::os::fs::generic_utf8(fs::absolute(root));
    for (std::size_t at = manifest.find("{{repo}}"); at != std::string::npos; at = manifest.find("{{repo}}", at + repository.size()))
        manifest.replace(at, 8, repository);
    (void)mcpplibs::os::fs::write(consumer / "mcpp.toml", manifest);
    fs::copy_file(root / "tools/ci/features-consumer/tests/memory_test.cpp", consumer / "tests" / "memory_test.cpp", fs::copy_options::overwrite_existing, error);
    const auto [chosen, chosen_said] = mcpp(root, {"test"}, consumer);
    fs::remove_all(consumer, error);
    if (chosen != 0 || !has_line(chosen_said, "  ok   features.memory", false)) {  // mtest's line for the suite: every case passed
        std::cout << chosen_said;
        return failed("sink-memory (an application's choice on its dependency edge) did not build and pass");
    }
    std::cout << "ok   sink-memory (an application's choice on its dependency edge) builds and passes\n";

    const auto [both, both_said] = mcpp(root, {"build", "-p", "mlibs.features", "--features", "sink-memory"});
    if (both == 0) return failed("both sinks at once built");
    if (!both_said.contains("module 'mlibs.features:sink' is provided by")) {
        std::cout << both_said;
        return failed("both sinks at once failed, but not because the partition is provided twice");
    }
    std::cout << "ok   both at once is refused: the partition would be provided twice\nfeatures: ok\n";
    return 0;
}


std::expected<std::string, std::string> render(std::string_view text, const std::map<std::string, std::string>& values) {
    std::string out;
    std::size_t at = 0;
    for (std::size_t open = text.find("{{"); open != std::string_view::npos; open = text.find("{{", at)) {
        const std::size_t close = text.find("}}", open + 2);
        if (close == std::string_view::npos) break;
        const std::string name(text.substr(open + 2, close - open - 2));
        const bool plain = !name.empty() && std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || c == '_' || c == '.'; });
        out.append(text.substr(at, open - at));
        if (!plain) {
            out.append(text.substr(open, close + 2 - open));
        } else if (const auto found = values.find(name); found != values.end()) {
            out += found->second;
        } else {
            return std::unexpected(name);
        }
        at = close + 2;
    }
    out.append(text.substr(at));
    return out;
}

namespace {

// A template rendered into `destination` (its omui dependencies and build rules pointed at this checkout), from
// the package that carries it: the SDK's (omui.sdk) or a framework's own (a site's presets: oweb).
std::expected<void, std::string> instantiate(const fs::path& root, std::string_view template_name, const fs::path& destination, std::string_view project,
                                             std::string_view templates_directory = templates::templates_directory, std::string_view package = templates::template_package) {
    const fs::path source = root / mcpplibs::os::fs::from_utf8(templates_directory) / template_name;
    // As mcpp renders them from the package that carries the templates (omui.sdk: namespace omui, name sdk; a
    // package without a namespace: its name).
    const std::size_t dot = package.rfind('.');
    const std::map<std::string, std::string> values{{"project.name", std::string(project)},
                                                    {"self.name", std::string(package)},
                                                    {"self.version", "0.1.0"},
                                                    {"template.package.namespace", dot == std::string_view::npos ? std::string() : std::string(package.substr(0, dot))},
                                                    {"template.package.name", std::string(dot == std::string_view::npos ? package : package.substr(dot + 1))}};
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(source, error); it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (error) return std::unexpected(error.message());
        if (it->is_directory(error) || it->path().filename() == "template.toml") continue;
        fs::path relative = it->path().lexically_relative(source);
        std::string text = mcpplibs::os::fs::read(it->path()).value_or("");
        if (it->path().extension() == ".in") {
            relative.replace_extension();
            auto rendered = render(text, values);
            if (!rendered)
                return std::unexpected(std::format("{}: no value for {{{{{}}}}}",
                                                   mcpplibs::os::fs::generic_utf8(relative),
                                                   rendered.error()));
            text = std::move(*rendered);
        }
        fs::create_directories((destination / relative).parent_path(), error);
        if (!mcpplibs::os::fs::write(destination / relative, text))
            return std::unexpected("cannot write " +
                                   mcpplibs::os::fs::utf8(destination / relative));
    }
    // This checkout instead of the published packages: every dependency on a member, whichever the
    // template names (templates::pointed_at; a user's project keeps the versions, resolved from the
    // index).
    const fs::path manifest = destination / "mcpp.toml";
    auto text = mcpplibs::os::fs::read(manifest);
    if (!text) return {};
    const std::string here = mcpplibs::os::fs::generic_utf8(fs::absolute(root).lexically_normal());
    (void)mcpplibs::os::fs::write(manifest, templates::pointed_at(*text, templates::member_paths(root), here));
    return {};
}

// The workspace manifest put back as it was, however the step ends.
struct Restored {
    fs::path path;
    std::string text;
    fs::path scratch;
    ~Restored() {
        (void)mcpplibs::os::fs::write(path, text);
        std::error_code error;
        fs::remove_all(scratch, error);
    }
};

}  // namespace

namespace {

// A temporary member of this workspace under .template-check/, its paths relative to the workspace: listed in the
// workspace's manifest (put back by `Restored`), its dependencies on this checkout written from where it stands.
std::expected<void, std::string> as_member(const fs::path& root, const fs::path& destination, std::string_view project) {
    const std::string here = mcpplibs::os::fs::generic_utf8(fs::absolute(root).lexically_normal());
    std::string manifest = mcpplibs::os::fs::read(root / "mcpp.toml").value_or("");
    const std::string anchor = "    \"tests/plugins\",\n";
    const auto at = manifest.find(anchor);
    if (at == std::string::npos) return std::unexpected("the workspace's member list has no tests/plugins to add after");
    manifest.insert(at + anchor.size(), std::format("    \".template-check/{}\",\n", project));
    (void)mcpplibs::os::fs::write(root / "mcpp.toml", manifest);
    std::string own = mcpplibs::os::fs::read(destination / "mcpp.toml").value_or("");
    for (const auto& [from, to] : {std::pair{std::format("path = \"{}/", here), std::string("path = \"../../")},
                                   std::pair{std::format("path = \"{}\" }}", here), std::string("path = \"../..\" }")}})
        for (std::size_t found = own.find(from); found != std::string::npos; found = own.find(from, found + to.size())) own.replace(found, from.size(), to);
    (void)mcpplibs::os::fs::write(destination / "mcpp.toml", own);
    return {};
}

// A site's template (oweb's presets): the project as `omui new NAME --template oweb:<preset>` makes it, built —
// its site is in target/site, every route its two files, the tables beside them.
int site_template(const fs::path& root, const fs::path& check, std::string_view preset, std::string_view project) {
    std::cout << std::format("== oweb:{} ({})\n", preset, project) << std::flush;
    const fs::path destination = check / project;
    if (auto made = instantiate(root, preset, destination, project, "modules/projects/oweb/templates", "oweb"); !made) return failed(std::format("oweb:{}: {}", preset, made.error()));
    if (const auto problem = templates::toml_problem(mcpplibs::os::fs::read(destination / "mcpp.toml").value_or("")); !problem.empty())
        return failed(std::format("oweb:{}: mcpp.toml:{}", preset, problem));
    if (auto member = as_member(root, destination, project); !member) return failed(member.error());
    const auto [built, said] = mcpp(root, {"build", "-p", std::string(project)});
    if (built != 0) {
        std::cout << said;
        return failed(std::format("oweb:{} did not build", preset));
    }
    const fs::path site = destination / "target" / "site";
    const std::string routes = mcpplibs::os::fs::read(site / "site.routes.xdef.json").value_or("");
    if (!routes.starts_with("{\"$format\":\"routes@1\"")) return failed(std::format("oweb:{}: no routes table in {}", preset, mcpplibs::os::fs::generic_utf8(site)));
    std::size_t pages = 0;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(site, error); it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (it->path().filename() != "index.html") continue;
        ++pages;
        const std::string html = mcpplibs::os::fs::read(it->path()).value_or("");
        if (!fs::exists(it->path().parent_path() / "index.md", error) || !html.starts_with("<!doctype html>") || !html.contains("data-omui-target="))
            return failed(std::format("oweb:{}: {} is not a route's page with its Markdown beside it", preset, mcpplibs::os::fs::generic_utf8(it->path().lexically_relative(site))));
    }
    for (const std::string_view table : {"site.search.xdef.json", "site.delivery.xdef.json", "llms.txt", "404.html"})
        if (!fs::exists(site / table, error)) return failed(std::format("oweb:{}: the site has no {}", preset, table));
    if (pages < 2) return failed(std::format("oweb:{}: {} page(s) written", preset, pages));
    // A page changed is the site built again; nothing changed, nothing is run.
    const fs::path first = destination / "pages" / "index.md";
    (void)mcpplibs::os::fs::append(first, "\nA line added after the first build.\n");
    const auto [again, again_said] = mcpp(root, {"build", "-p", std::string(project)});
    if (again != 0 || !mcpplibs::os::fs::read(site / "index.md").value_or("").contains("A line added after the first build.")) {
        std::cout << again_said;
        return failed(std::format("oweb:{}: a page changed did not build the site again", preset));
    }
    std::cout << std::format("  ok   {} routes, each its index.html and index.md; a page changed builds it again\n", pages);
    return 0;
}

}  // namespace

int templates(const fs::path& root, std::string_view only) {
    const fs::path work = fs::temp_directory_path() / std::format("omui-templates-{}", std::random_device{}());
    std::error_code error;
    fs::create_directories(work, error);
    static_cast<void>(run::program(root, "mcpp", {"index", "update"}, {.cwd = work, .merged = true}));  // out of the tree a project reads the global index
    const fs::path check = root / ".template-check";
    const Restored restore{root / "mcpp.toml", mcpplibs::os::fs::read(root / "mcpp.toml").value_or(""), check};
    const Removed removed{work};
    const std::string here = mcpplibs::os::fs::generic_utf8(fs::absolute(root).lexically_normal());
    for (const auto& [template_name, project] : std::initializer_list<std::pair<std::string_view, std::string_view>>{
             {"app-cpp", "demo"}, {"app-terminal", "termdemo"}, {"app-ts", "tsdemo"}, {"component", "widgets"}, {"native", "wordkit"}, {"theme", "brandkit"}}) {
        if (!only.empty() && only != template_name) continue;
        std::cout << std::format("== {} ({})\n", template_name, project) << std::flush;
        const bool member = template_name == "component" || template_name == "native" || template_name == "theme";
        const fs::path destination = (member ? check : work) / project;
        if (auto made = instantiate(root, template_name, destination, project); !made) return failed(std::format("{}: {}", template_name, made.error()));
        std::pair<int, std::string> tested;
        if (member) {
            // A temporary member of this workspace, its paths relative to it.
            if (auto member = as_member(root, destination, project); !member) return failed(member.error());
            tested = mcpp(root, {"test", "-p", std::string(project)});
        } else {
            const auto [built, built_said] = mcpp(root, {"build"}, destination);
            if (built != 0) {
                std::cout << built_said;
                return failed(std::format("{} did not build", template_name));
            }
            tested = mcpp(root, {"test"}, destination);
        }
        for (auto part : std::views::split(std::string_view(tested.second), '\n')) {
            const std::string_view line(part.begin(), part.end());
            if (line.contains("test result") || line.contains("FAIL") || line.contains("error")) std::cout << line << '\n';
        }
        if (tested.first != 0 || !tested.second.contains("test result ok")) return failed(std::format("{} did not pass its tests", template_name));
    }
    // The frameworks' own templates: a site's presets (oweb), by their package.
    for (const auto& [preset, project] : std::initializer_list<std::pair<std::string_view, std::string_view>>{{"docs", "docsite"}}) {
        if (!only.empty() && only != std::format("oweb:{}", preset)) continue;
        if (const int ran = site_template(root, check, preset, project); ran != 0) return ran;
    }
    std::cout << "templates: ok\n";
    return 0;
}

int reflect(const fs::path& root, std::string_view profile) {
    const fs::path work = fs::temp_directory_path() / std::format("omui-reflect-canary-{}", std::random_device{}());
    std::error_code error;
    fs::create_directories(work / "src", error);
    const Removed removed{work};
    (void)mcpplibs::os::fs::write(work / "mcpp.toml", R"([package]
name     = "reflect-canary"
version  = "0.1.0"
standard = "c++26"

[targets.reflect-canary]
kind = "bin"
main = "src/main.cpp"

[build]
sources  = ["src/*.cppm", "src/*.cpp"]
cxxflags = ["-freflection"]
)");
    (void)mcpplibs::os::fs::write(work / "src/codec.cppm", R"(export module canary;
import std;
export std::expected<std::string, std::string> encode(int n);
)");
    // A unit the way a native one is: a C header in the global module fragment.
    (void)mcpplibs::os::fs::write(work / "src/codec.cpp", "module;\n#include <stdio.h>\nmodule canary;\nimport std;\n"
                                             "std::expected<std::string, std::string> encode(int n) {\n"
                                             "    if (n < 0) return std::unexpected(std::string(\"negative\"));\n"
                                             "    ::printf(\"%d\\n\", n);\n"
                                             "    return std::string(static_cast<std::size_t>(n), 'x');\n}\n");
    (void)mcpplibs::os::fs::write(work / "src/main.cpp", R"(import std;
import canary;
struct Settings { int volume; std::string name; };
int main() {
    std::string names;
    template for (constexpr auto m : std::define_static_array(
                      std::meta::nonstatic_data_members_of(^^Settings, std::meta::access_context::unchecked())))
        names += std::string(std::meta::identifier_of(m)) + " ";
    return names == "volume name " && encode(3) == "xxx" ? 0 : 1;
}
)");
    const auto [canary, canary_said] = mcpp(root, {"run", "--profile", std::string(profile)}, work);
    std::error_code made;
    fs::create_directories(root / "target", made);
    (void)mcpplibs::os::fs::write(root / "target" / "reflect-canary.log", canary_said);
    if (canary == 0) {
        std::cout << "the toolchain builds reflection beside C headers: running omui.reflect's suite\n" << std::flush;
        const auto [suite, suite_said] = mcpp(root, {"test", "-p", "omui.reflect", "--profile", std::string(profile)});
        std::cout << suite_said;
        if (suite != 0 || !suite_said.contains("test result ok")) return failed("omui.reflect failed");
        return 0;
    }
    for (auto part : std::views::split(std::string_view(canary_said), '\n')) {
        const std::string_view line(part.begin(), part.end());
        if (!line.contains("conflicting imported declaration")) continue;
        std::cout << line << "\n::warning::this GCC cannot build C++26 reflection in a graph with C headers (V-08: libstdc++'s std built with "
                             "-freflection does not merge __mbstate_t); omui.reflect's suite waits for a toolchain that can\n";
        return 0;
    }
    std::cout << canary_said.substr(canary_said.size() > 4000 ? canary_said.size() - 4000 : 0);
    return failed("the reflection canary failed for another reason than V-08");
}

int sweep(const fs::path& root, const std::vector<std::string>& profile_args) {
    struct Program {
        std::string_view package, binary, directory;  // where it runs: a player reads its mcpp.toml there
    };
    constexpr std::array<Program, 14> programs{{
        {"omui.example.counter", "tally", "examples/03-counter"},
        {"omui.example.rating", "reading-list", "examples/04-rating"},
        {"omui.example.contrast", "contrast", "examples/05-contrast"},
        {"omui.example.theming", "theme-preview", "examples/06-theming"},
        {"omui.example.headless-and-agent", "notes-agent", "examples/07-headless-and-agent"},
        {"omui.example.markdown-viewer", "md-view", "examples/08-markdown-viewer"},
        {"omui.example.markdown-stream", "md-stream", "examples/09-markdown-stream"},
        {"omui.example.canvas-basics", "space", "examples/10-canvas-basics"},
        {"omui.example.notes", "notes", "examples/12-notes"},
        {"omui.gallery.style_gallery", "omui-styles", "modules/projects/omui/apps/style-gallery"},
        {"showcase.widget_breakout", "widget-breakout", "showcase/widget-breakout"},
        {"omui.gallery.markdown_wall", "omui-wall", "modules/projects/omui/apps/markdown-wall"},
        {"showcase.fighting", "fighting", "showcase/fighting"},
        {"site", "site", "site"},
    }};
    std::map<std::string, fs::path> binary;
    // The site apart: its build program's packages lend their features to what is built with it, not what those take (mcpp#1134).
    for (const bool site : {false, true}) {
        std::vector<std::string> args;
        if (!site) args = {"-p", "omui.cli"};
        for (const auto& program : programs)
            if ((program.package == "site") == site) args.insert(args.end(), {"-p", std::string(program.package)});
        args.insert(args.end(), profile_args.begin(), profile_args.end());
        const auto built = run::build(root, std::move(args));
        if (!built) return failed(std::format("the programs did not build: {}", built.error()));
        for (const auto& artifact : *built)
            if (artifact.kind == "bin") binary[mcpplibs::os::fs::utf8(artifact.path.filename())] = artifact.path;
    }
    if (!binary.contains("omui")) return failed("the build reported no omui");
    const fs::path out = root / "target" / "sweep";
    std::error_code error;
    fs::create_directories(out, error);
    const fs::path agents = fs::temp_directory_path() / std::format("omui-sweep-{}", std::random_device{}());
    const Removed removed{agents};
    int failures = 0;
    namespace process = mcpplibs::os::process;
    for (const auto& program : programs) {
        const std::string name(program.binary);
        fs::remove_all(agents, error);
        fs::create_directories(agents, error);
        if (!binary.contains(name)) {
            std::cout << std::format("FAIL {}: not built\n", name);
            ++failures;
            continue;
        }
        // The program, its output to its log; the endpoint it writes is how the sweep finds it.
        process::spawn_options options;
        options.program = binary[name];
        options.args = {"--size", "1440x900", "--serve", "--agent-input", "--agent-dir", mcpplibs::os::fs::utf8(agents)};
        options.cwd = root / program.directory;
        options.in = process::stdio::null;
        options.out = process::stdio::pipe;
        options.err = process::stdio::output;
        auto started = process::process::spawn(options);
        if (!started) {
            std::cout << std::format("FAIL {}: did not start: {}\n", name, started.error().message());
            ++failures;
            continue;
        }
        std::jthread logger([&started, log = out / (name + ".log")] {
            std::ofstream file(log, std::ios::binary);
            for (;;) {
                auto chunk = started->read_output();
                if (!chunk || chunk->empty()) break;
                file << *chunk << std::flush;
            }
        });
        std::string app;
        for (int look = 0; look < 200 && app.empty(); ++look) {
            for (const auto& entry : fs::directory_iterator(agents, error)) {
                const std::string file = mcpplibs::os::fs::utf8(entry.path().filename());
                if (file.ends_with(".endpoint.xdef.json")) app = file.substr(0, file.size() - std::string_view(".endpoint.xdef.json").size());
            }
            if (app.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (app.empty()) {
            std::cout << std::format("FAIL {}: no endpoint (see target/sweep/{}.log)\n", name, name);
            ++failures;
        } else {
            auto swept = run::program(root, mcpplibs::os::fs::utf8(binary["omui"]), {"agent", "sweep", app, "--dir", mcpplibs::os::fs::utf8(agents)});
            const std::string verdicts = swept ? swept->out : std::string{};
            (void)mcpplibs::os::fs::write(out / (name + ".sweep.xdef.jsonl"), verdicts);
            std::string summary;
            for (auto part : std::views::split(std::string_view(verdicts), '\n'))
                if (const std::string_view line(part.begin(), part.end()); line.contains("\"nodes\"")) summary = line;
            if (!swept || swept->status != 0) {
                std::cout << std::format("FAIL {} ({}): {}\n", name, app, summary);
                for (auto part : std::views::split(std::string_view(verdicts), '\n'))
                    if (const std::string_view line(part.begin(), part.end()); line.contains("\"verdict\":\"failed\"")) std::cout << line << '\n';
                ++failures;
            } else {
                std::cout << std::format("ok   {} ({}): {}\n", name, app, summary);
            }
        }
        std::cout << std::flush;
        started->kill();
        static_cast<void>(started->wait());
    }
    if (failures == 0) std::cout << "sweep: ok\n";
    return failures == 0 ? 0 : 1;
}

int toy(const fs::path& root, std::vector<std::string> packages) {
    constexpr std::string_view revision = "ae156ecb3391dfb22bdd93d45d6b0067e1e5b723";
    constexpr std::string_view digest = "cbbf1244fff1179cfa48272cddb2cbcbd870da73d5fff1c5f30720231d6eeb0c";
    const fs::path out = root / "target" / "toy";
    std::error_code error;
    fs::create_directories(out, error);
    const fs::path doctor = out / std::format("toy_doctor-{}.py", revision.substr(0, 7));
    const auto sha256 = [](const fs::path& file) { return mlibs::hash::sha256_hex(mcpplibs::os::fs::read(file).value_or("")); };
    if (!fs::exists(doctor) || sha256(doctor) != digest) {
        fs::path part = doctor;
        part += ".part";
        const auto fetched = run::output(root, "curl", {"-fsSL", "--retry", "3",
                                                        std::format("https://raw.githubusercontent.com/bilibili/toy/{}/skills/toy/scripts/toy_doctor.py", revision),
                                                        "-o", mcpplibs::os::fs::utf8(part)});
        if (!fetched) return failed(std::format("toy_doctor.py could not be fetched: {}", fetched.error()));
        if (sha256(part) != digest) return failed("toy_doctor.py is not the pinned file");
        fs::rename(part, doctor, error);
    }
    if (packages.empty()) packages = {"showcase.fighting", "showcase.widget_breakout"};
    int failures = 0;
    for (const auto& package : packages) {
        std::cout << "toy: " << package << '\n' << std::flush;
        const std::expected<fs::path, std::string> index =
            run::packed(root, {"-p", package, "--target", "wasm32-emscripten", "--release", "--pkg-format", "dist-toy"}, "index.html");
        if (!index) {
            std::cout << std::format("::error::{} did not pack for Toy: {}\n", package, index.error());
            ++failures;
            continue;
        }
        const fs::path built = index->parent_path();
        const std::string name = mcpplibs::os::fs::utf8(built.filename());
        fs::remove_all(out / name, error);
        fs::copy(built, out / name, fs::copy_options::recursive, error);
        fs::path listing = built;
        listing += ".toy.xdef.json";
        fs::copy_file(listing, out / (name + ".toy.xdef.json"), fs::copy_options::overwrite_existing, error);
        const auto about = json::parse(mcpplibs::os::fs::read(out / (name + ".toy.xdef.json")).value_or(""), nullptr, false);
        if (!about.is_discarded()) {
            const auto mib = [](std::uint64_t bytes) { return std::format("{:.2f} MiB", static_cast<double>(bytes) / 1048576.0); };
            auto files = about.value("files", json::array());
            std::cout << std::format("  index.html {} bytes (limit {}); total {} in {} files\n", about.value("index_bytes", 0), about.value("index_limit", 0),
                                     mib(about.value("total_bytes", std::uint64_t{0})), files.size());
            std::vector<json> largest(files.begin(), files.end());
            std::ranges::sort(largest, std::greater{}, [](const json& file) { return file.value("bytes", std::uint64_t{0}); });
            for (std::size_t at = 0; at < std::min<std::size_t>(4, largest.size()); ++at)
                std::cout << std::format("    {:>10}  {}\n", mib(largest[at].value("bytes", std::uint64_t{0})), largest[at].value("path", ""));
        }
        const auto checked = run::program(root, "python3", {mcpplibs::os::fs::utf8(doctor), mcpplibs::os::fs::utf8(out / name)}, {.shown = true});
        if (!checked || checked->status != 0) {
            std::cout << std::format("::error::Toy's doctor refused {}\n", name);
            ++failures;
        }
    }
    return failures == 0 ? 0 : 1;
}

int atspi(const fs::path& root, const std::vector<std::string>& profile_args, std::string_view screen, bool compose) {
    std::vector<std::string> args{"-p", "omui.example.counter", "-p", "omui.example.headless-and-agent"};
    args.insert(args.end(), profile_args.begin(), profile_args.end());
    const auto built = run::build(root, std::move(args));
    if (!built) return failed(std::format("the examples did not build: {}", built.error()));
    std::map<std::string, fs::path> program;
    for (const auto& artifact : *built)
        if (artifact.kind == "bin") program[mcpplibs::os::fs::utf8(artifact.path.filename())] = artifact.path;
    if (!program.contains("tally") || !program.contains("notes-agent")) return failed("the build reported no tally or notes-agent");
    const auto self = mcpplibs::os::env::image();
    if (!self) return failed("this program's own image is unknown");
    // A private session bus, the accessibility bus turned on there as Orca turns it on; the registry's own line
    // comes before the report. On a desktop (RM2): its own buses, real windows on the monitor named.
    std::vector<std::string> checking{"--root", mcpplibs::os::fs::utf8(root), "atspi"};
    if (!screen.empty()) checking.insert(checking.end(), {"--screen", std::string(screen)});
    if (compose) checking.push_back("--ime");
    checking.insert(checking.end(), {mcpplibs::os::fs::utf8(program["tally"]), mcpplibs::os::fs::utf8(program["notes-agent"])});
    std::vector<std::string> private_bus{"--", mcpplibs::os::fs::utf8(*self)};
    private_bus.insert(private_bus.end(), checking.begin(), checking.end());
    // The private bus's runtime directory is its own: on a desktop the session's already holds its accessibility
    // bus's socket ($XDG_RUNTIME_DIR/at-spi/bus_N), which a second launcher cannot bind.
    const fs::path runtime = fs::temp_directory_path() / std::format("omui-atspi-run-{}", mcpplibs::os::process::self().transform([](const auto& me) { return me.id; }).value_or(0));
    std::error_code error;
    fs::create_directories(runtime, error);
    fs::permissions(runtime, fs::perms::owner_all, fs::perm_options::replace, error);
    auto done = screen.empty() ? run::program(root, "dbus-run-session", std::move(private_bus), {.variables = {{"XDG_RUNTIME_DIR", mcpplibs::os::fs::utf8(runtime)}, {"XDG_DATA_DIRS", atspi::system_data_dirs()}}})
                               : run::program(root, mcpplibs::os::fs::utf8(*self), std::move(checking));
    fs::remove_all(runtime, error);
    if (!done) return failed(done.error());
    const auto start = done->out.starts_with("{") ? 0 : done->out.find("\n{");
    std::cout << (start == std::string::npos ? done->out : done->out.substr(start == 0 ? 0 : start + 1));
    return done->status;
}

}  // namespace omui::devtools::check
