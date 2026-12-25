// mstudio new | check | render (cli.cppm): a project of any kind — its first files, everything it is made of read and
// what is wrong said, and an entry of it made into what it is (D-420, D-422). The layout and its rules are mlibs.project's;
// an entry's content is evaluated by its owners' modules and made by the engine's films (meng.cli, linked).
module mstudio.cli;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.project;
import mlibs.xdef.tool;
import omui.core;
import omui.cli;
import openas;
import meng.cli;
import meng.audio;
import meng.video;
import meng.video.tool;
import :typescript;
import hanim.document;
import :templates;
import mlibs.quote;

namespace mstudio::cli {

namespace {

using omui::Value;
namespace os = mcpplibs::os;

struct Opened {
    mlibs::project::Project project;
    mlibs::project::Package package;
};
// The project `dir` is in, and its package.
std::expected<Opened, std::string> opened(const std::filesystem::path& dir) {
    const auto root = mlibs::xdef::project_of(dir / "mcpp.toml");
    auto project = mlibs::project::read(root);
    if (!project) return std::unexpected(std::format("{}: {}; `mstudio new NAME` makes a project", os::fs::utf8(root), project.error()));
    const auto own = std::ranges::find(project->packages, std::string(), &mlibs::project::Package::relative);
    if (own == project->packages.end()) return std::unexpected(std::format("{} is a workspace: name the project in it (`dir`)", os::fs::utf8(root)));
    auto package = *own;
    return Opened{std::move(*project), std::move(package)};
}

// Where an entry is: `<project>/src/film.ts#teaser`.
std::string address_of(const mlibs::project::Package& package, const mlibs::project::Entry& entry) {
    const std::string file = os::fs::utf8(package.dir / os::fs::from_utf8(entry.file));
    return entry.value.empty() ? file : std::format("{}#{}", file, entry.value);
}

// The types of what a project's modules import by name, and how they are checked, in `.mstudio/types/` (made here, not
// kept): the project's tsconfig.json extends it, so an editor and `tsc` read the modules as the tools do.
void write_types(const std::filesystem::path& project) {
    const auto dir = project / ".mstudio" / "types";
    std::error_code error;
    std::filesystem::create_directories(os::fs::extended(dir / "meng"), error);
    std::filesystem::create_directories(os::fs::extended(dir / "mstudio"), error);
    for (const auto& [file, text] : {std::pair{"hanim.d.ts", hanim::document::typescript_types()}, std::pair{"meng/audio.d.ts", meng::audio::typescript_types()},
                                     std::pair{"meng/video.d.ts", meng::video::typescript_types()},
                                     std::pair{"mstudio/work.d.ts", typescript_files.front().second},
                                     std::pair{"tsconfig.json", std::string_view(R"({
  "compilerOptions": {
    "strict": true, "noEmit": true, "target": "ES2023", "lib": ["ES2023"], "module": "ESNext", "moduleResolution": "bundler",
    "allowImportingTsExtensions": true, "erasableSyntaxOnly": true, "types": [],
    "paths": { "hanim": ["./hanim.d.ts"], "meng/audio": ["./meng/audio.d.ts"], "meng/video": ["./meng/video.d.ts"] }
  },
  "include": ["./mstudio/work.d.ts", "../../src/**/*.ts"]
}
)")}})
        (void)os::fs::write_atomic(dir / os::fs::from_utf8(file), text);
}

// The project's modules type-checked by `tsc`: a problem each, at its place; none when it is not installed (said).
std::optional<std::vector<Value>> type_problems(const std::filesystem::path& project) {
    const auto tsc = os::env::find_executable("tsc");
    std::error_code error;
    if (!tsc || !std::filesystem::exists(os::fs::extended(project / "src"), error)) return std::nullopt;
    os::process::spawn_options options;
    options.program = *tsc;
    options.args = {"-p", os::fs::utf8(project / ".mstudio" / "types" / "tsconfig.json"), "--pretty", "false"};
    options.cwd = project;
    const auto ran = os::process::run(std::move(options));
    if (!ran) return std::nullopt;
    std::vector<Value> out;
    for (const auto part : std::views::split(ran->out, '\n')) {
        // src/film.ts(23,7): error TS2322: …
        const std::string_view line(part.begin(), part.end());
        const auto says = line.find("): error TS"), open = line.rfind('(', says);
        if (says == std::string_view::npos || open == std::string_view::npos) continue;
        std::string place(line.substr(open + 1, says - open - 1));
        std::ranges::replace(place, ',', ':');
        out.push_back(Value{}.set("rule", "types").set("where", std::format("{}:{}", line.substr(0, open), place)).set("problem", std::string(line.substr(says + 9))));
    }
    return out;
}

// What the engine's films answer to one request: the record they give, or why not.
struct Asked {
    std::string data, error;
    int code = 1;
};
Asked ask(const std::string& request) {
    meng::video::tool::Video films{film_sources()};
    meng::agent::SubjectSession session({&films});
    Asked asked;
    for (const std::string& record : meng::agent::answer_to(session, request, std::chrono::hours(24)).records) {
        const auto read = mlibs::json::Document::parse(record, "record");
        if (!read) continue;
        const auto kind = read->root()["kind"].text();
        if (kind == "data") asked.data = read->root()["data"].dump();
        if (kind == "error") asked.error = read->root()["text"].text().value_or("");
        if (kind == "result") asked.code = static_cast<int>(read->root()["exitCode"].integer().value_or(1));
    }
    return asked;
}

}  // namespace

// A project's name, as its package's: lowercase words of letters and digits, `-` between.
bool project_name(std::string_view name) {
    if (name.empty() || name.front() < 'a' || name.front() > 'z' || name.back() == '-' || name.contains("--")) return false;
    return std::ranges::all_of(name, [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '-'; });
}

std::expected<std::vector<std::string>, std::string> write_project(const std::filesystem::path& dir, std::string_view kind, std::string_view name) {
    std::vector<std::string> written;
    std::error_code error;
    for (const auto& [path, text] : template_files) {
        if (!path.starts_with(std::format("{}/", kind))) continue;
        std::string filled(text);
        constexpr std::string_view place = "{{name}}";
        for (auto at = filled.find(place); at != std::string::npos; at = filled.find(place, at + name.size())) filled.replace(at, place.size(), name);
        std::string below(path.substr(kind.size() + 1));
        if (below.ends_with(".in")) below.resize(below.size() - 3);  // a manifest among the templates is no package's
        const auto file = dir / os::fs::from_utf8(below);
        if (std::filesystem::exists(os::fs::extended(file), error)) continue;
        std::filesystem::create_directories(os::fs::extended(file.parent_path()), error);
        if (auto wrote = os::fs::write_atomic(file, filled); !wrote) return std::unexpected(std::format("{}: {}", os::fs::utf8(file), wrote.error().message()));
        written.push_back(std::move(below));
    }
    return written;
}

int project_new(const meng::agent::Arguments& a, const openas::Actor& actor, std::ostream& out, std::ostream& err) {
    const std::string name = a.value("name").value_or(""), kind = a.value("kind").value_or("film");
    // An application's template is omui's, a plugin's the plugin suite's; what is written here is in templates/.
    if (kind == "plugin") return plugin_new(a, actor, out, err);
    if (kind == "app") {
        std::vector<std::string> words{"omui", "new", name};
        if (const auto dir = a.value("dir")) words.insert(words.end(), {"--dir", *dir});
        return omui::cli::run(words, out, err);
    }
    if (!project_name(name)) {
        err << std::format("`{}` is no project's name: lowercase words of letters and digits, `-` between (one-dot)\n", name);
        return 2;
    }
    const auto dir = std::filesystem::absolute(os::fs::from_utf8(a.value("dir").value_or(name)));
    std::error_code error;
    if (std::filesystem::exists(os::fs::extended(dir), error) && !std::filesystem::is_empty(os::fs::extended(dir), error)) {
        err << std::format("{} is there already and holds files: a new project goes into a directory of its own\n", os::fs::utf8(dir));
        return 1;
    }
    const auto files = write_project(dir, kind, name);
    if (!files) {
        err << files.error() << '\n';
        return 1;
    }
    Value::List written(files->begin(), files->end());
    write_types(dir);
    out << Value{}.set("project", name).set("kind", kind).set("dir", os::fs::utf8(dir)).set("files", Value(std::move(written))).set("next", "mstudio render").json() << '\n';
    return 0;
}

std::string missing_entry(const std::filesystem::path& dir) {
    const auto made = opened(dir);
    if (!made || !made->package.entries.empty()) return {};
    std::error_code error;
    std::vector<std::string> modules;
    for (const auto& file : std::filesystem::directory_iterator(os::fs::extended(made->package.dir / "src"), error))
        if (file.path().extension() == ".ts") modules.push_back(os::fs::utf8(file.path().stem()));
    if (modules.empty()) return {};
    std::ranges::sort(modules);
    return std::format("[package.metadata.openmui.entries]\n{0} = \"src/{0}.ts\"", modules.front());
}

int project_check(const meng::agent::Arguments& a, std::ostream& out, std::ostream& err) {
    const auto made = opened(os::fs::from_utf8(a.value("dir").value_or(".")));
    if (!made) {
        err << made.error() << '\n';
        return 1;
    }
    bool ok = true;
    // The layout and the rules every project keeps, and those of the profiles it declares.
    std::vector<mlibs::project::Profile> profiles{mlibs::project::general()};
    if (auto own = mlibs::project::profiles_in(made->project.root)) std::ranges::move(*own, std::back_inserter(profiles));
    for (const auto& problem : made->project.problems) ok = false, out << Value{}.set("problem", problem).json() << '\n';
    for (const auto& finding : mlibs::project::check(made->project, profiles)) {
        ok = false;
        out << Value{}.set("rule", finding.rule).set("where", finding.where).set("problem", finding.text).set("fix", finding.fix).json() << '\n';
    }
    // The modules' types, where the project has code of ours to read.
    write_types(made->package.dir);
    if (const auto problems = type_problems(made->package.dir)) {
        for (const Value& problem : *problems) ok = false, out << problem.json() << '\n';
    } else {
        out << Value{}.set("types", "not checked: tsc is not installed (xlings install typescript)").json() << '\n';
    }
    // Each entry read whole: what its module gives, and every problem in it, by the engine's films.
    for (const auto& entry : made->package.entries) {
        const auto checked = ask(std::format(R"({{"op":"video.check","file":{}}})", mlibs::quote::json(address_of(made->package, entry))));
        ok = ok && checked.code == 0;
        out << std::format(R"({{"entry":{},"ok":{},"read":{}}})", mlibs::quote::json(entry.name), checked.code == 0,
                           checked.data.empty() ? mlibs::quote::json(checked.error) : checked.data) << '\n';
    }
    if (made->package.entries.empty()) {
        const std::string missing = missing_entry(made->package.dir);
        out << Value{}.set("rule", "entries").set("where", "mcpp.toml").set("problem", "the project names no entry: its code is not read")
                   .set("fix", missing.empty() ? "[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"" : missing).json() << '\n';
        ok = ok && missing.empty();  // (a project of data alone starts from none)
    }
    return ok ? 0 : 1;
}

int project_render(const meng::agent::Arguments& a, std::ostream& out, std::ostream& err) {
    const auto made = opened(os::fs::from_utf8(a.value("dir").value_or(".")));
    if (!made) {
        err << made.error() << '\n';
        return 1;
    }
    const auto& entries = made->package.entries;
    std::string wanted = a.value("entry").value_or("");
    if (wanted.empty() && entries.size() == 1) wanted = entries.front().name;
    const auto entry = mlibs::project::entry_of(made->package, wanted);
    if (!entry) {
        err << entry.error() << '\n';
        return 1;
    }
    // `out/film.webm` in the project, unless said.
    const std::string named = entry->name.empty() ? os::fs::utf8(os::fs::from_utf8(entry->file).stem()) : entry->name;
    const std::string to = a.value("out").value_or(os::fs::utf8(made->package.dir / "out" / os::fs::from_utf8(named + ".webm")));
    std::string request = std::format(R"({{"op":"video.render","file":{},"out":{})", mlibs::quote::json(address_of(made->package, *entry)), mlibs::quote::json(to));
    for (const std::string_view word : {"size", "device"})
        if (const auto given = a.value(word)) request += std::format(R"(,"{}":{})", word, mlibs::quote::json(*given));
    for (const std::string_view number : {"quality", "seconds"})
        if (const auto given = a.value(number)) request += std::format(R"(,"{}":{})", number, *given);
    const auto rendered = ask(request + "}");
    if (!rendered.data.empty()) out << rendered.data << '\n';
    if (rendered.code != 0 && !rendered.error.empty()) err << rendered.error << '\n';
    return rendered.code;
}

}  // namespace mstudio::cli
