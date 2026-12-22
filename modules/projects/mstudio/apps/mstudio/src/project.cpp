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
import :templates;

namespace mstudio::cli {

namespace {

using omui::Value;
namespace os = mcpplibs::os;

// A project's name, as its package's: lowercase words of letters and digits, `-` between.
bool project_name(std::string_view name) {
    if (name.empty() || name.front() < 'a' || name.front() > 'z' || name.back() == '-' || name.contains("--")) return false;
    return std::ranges::all_of(name, [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '-'; });
}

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

// What the engine's films answer to one request: the record they give, or why not.
struct Asked {
    std::string data, error;
    int code = 1;
};
Asked ask(const std::string& request) {
    const auto films = meng::cli::films();
    meng::agent::SubjectSession session({films.get()});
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
    if (std::filesystem::exists(dir, error) && !std::filesystem::is_empty(dir, error)) {
        err << std::format("{} is there already and holds files: a new project goes into a directory of its own\n", os::fs::utf8(dir));
        return 1;
    }
    Value::List written;
    for (const auto& [path, text] : template_files) {
        if (!path.starts_with(kind + "/")) continue;
        std::string filled(text);
        constexpr std::string_view place = "{{name}}";
        for (auto at = filled.find(place); at != std::string::npos; at = filled.find(place, at + name.size())) filled.replace(at, place.size(), name);
        const std::string below(path.substr(kind.size() + 1));
        const auto file = dir / os::fs::from_utf8(below);
        std::filesystem::create_directories(os::fs::extended(file.parent_path()), error);
        if (auto wrote = os::fs::write_atomic(file, filled); !wrote) {
            err << std::format("{}: {}\n", os::fs::utf8(file), wrote.error().message());
            return 1;
        }
        written.emplace_back(below);
    }
    out << Value{}.set("project", name).set("kind", kind).set("dir", os::fs::utf8(dir)).set("files", Value(std::move(written))).set("next", "mstudio render").json() << '\n';
    return 0;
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
    // Each entry read whole: what its module gives, and every problem in it, by the engine's films.
    for (const auto& entry : made->package.entries) {
        const auto checked = ask(std::format(R"({{"op":"video.check","file":{}}})", mlibs::json::quote(address_of(made->package, entry))));
        ok = ok && checked.code == 0;
        out << std::format(R"({{"entry":{},"ok":{},"read":{}}})", mlibs::json::quote(entry.name), checked.code == 0,
                           checked.data.empty() ? mlibs::json::quote(checked.error) : checked.data) << '\n';
    }
    if (made->package.entries.empty()) err << "it names no entry: [package.metadata.openmui.entries] film = \"src/film.ts\" says what it starts from\n";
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
    std::string request = std::format(R"({{"op":"video.render","file":{},"out":{})", mlibs::json::quote(address_of(made->package, *entry)), mlibs::json::quote(to));
    if (const auto size = a.value("size")) request += std::format(R"(,"size":{})", mlibs::json::quote(*size));
    for (const std::string_view number : {"quality", "seconds"})
        if (const auto given = a.value(number)) request += std::format(R"(,"{}":{})", number, *given);
    const auto rendered = ask(request + "}");
    if (!rendered.data.empty()) out << rendered.data << '\n';
    if (rendered.code != 0 && !rendered.error.empty()) err << rendered.error << '\n';
    return rendered.code;
}

}  // namespace mstudio::cli
