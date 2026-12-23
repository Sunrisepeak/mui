// mlibs.xdef.tool: the registry's use, snapshots, the checker and the migration (the manifests are read in native/).
module mlibs.xdef.tool;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.project;
import mlibs.ts;
import mlibs.xdef;

namespace mlibs::xdef {

namespace {

constexpr std::array build_trees{"target", ".git", ".mcpp", ".xlings", ".cache", "node_modules", ".venv", "__pycache__"};

}  // namespace

const Kind* Registry::find(std::string_view kind) const {
    const auto found = std::ranges::find(kinds, kind, &Kind::name);
    return found == kinds.end() ? nullptr : &*found;
}

std::vector<mlibs::ts::NamedModule> Registry::modules() const {
    std::map<std::string, std::vector<mlibs::ts::DefinedKind>> by_module;
    for (const auto& kind : kinds)
        if (!kind.module.empty()) by_module[kind.module].push_back({kind.name, kind.major});
    std::vector<mlibs::ts::NamedModule> out = offered;
    for (const auto& [module, names] : by_module)
        out.push_back({module, std::format("// {}: its owner's kinds (mlibs.xdef registry).\n", module) + mlibs::ts::define_module(names)});
    return out;
}

std::optional<std::filesystem::path> workspace_of(const std::filesystem::path& path) {
    std::error_code error;
    auto here = std::filesystem::absolute(path, error).lexically_normal();
    if (!std::filesystem::is_directory(here, error)) here = here.parent_path();
    for (; !here.empty(); here = here.parent_path()) {
        std::ifstream in(here / "mcpp.toml", std::ios::binary);
        if (in) {
            const std::string text{std::istreambuf_iterator<char>(in), {}};
            if (text.starts_with("[workspace]") || text.contains("\n[workspace]")) return here;
        }
        if (here == here.parent_path()) break;
    }
    return std::nullopt;
}

std::expected<std::string, mlibs::ts::TsFailure> snapshot(const std::filesystem::path& file, const Registry& registry) {
    auto data = mlibs::ts::evaluate(file, {.modules = registry.modules()});
    if (!data) return std::unexpected(std::move(data.error()));
    return data->snapshot();
}

std::filesystem::path project_of(const std::filesystem::path& file) {
    std::error_code error;
    const auto own = std::filesystem::absolute(file, error).lexically_normal().parent_path();
    for (auto here = own; !here.empty(); here = here.parent_path()) {
        if (std::filesystem::is_regular_file(here / "mcpp.toml", error)) return here;
        if (here == here.parent_path()) break;
    }
    return own;
}

namespace {

// What a module in `near` imports by name: `built_in` (a program's own), then what the workspace it is in offers,
// else the one the program runs in.
std::expected<std::vector<mlibs::ts::NamedModule>, std::string> modules_for(const std::filesystem::path& near,
                                                                           std::span<const mlibs::ts::NamedModule> built_in) {
    std::vector<mlibs::ts::NamedModule> modules(built_in.begin(), built_in.end());
    auto workspace = workspace_of(near);
    if (!workspace) workspace = workspace_of(std::filesystem::current_path());
    if (workspace) {
        auto registry = Registry::read(*workspace);
        if (!registry) return std::unexpected(registry.error());
        for (auto& module : registry->modules())
            if (!std::ranges::contains(modules, module.name, &mlibs::ts::NamedModule::name)) modules.push_back(std::move(module));
    }
    return modules;
}

}  // namespace

std::expected<Content, std::string> content(std::string_view written, std::span<const mlibs::ts::NamedModule> built_in) {
    const mlibs::ts::Address address = mlibs::ts::address_of(written);
    const std::string name = mcpplibs::os::fs::utf8(address.file.filename());
    if (!name.ends_with(".ts")) {
        auto text = mcpplibs::os::fs::read(address.file);
        if (!text) return std::unexpected(std::format("{}: {}", written, text.error().message()));
        return Content{{.kind = {}, .json = std::move(*text), .format = {}}, address.file.parent_path()};
    }
    auto modules = modules_for(address.file, built_in);
    if (!modules) return std::unexpected(modules.error());
    // A data module's paths are from its own directory, as its snapshot's beside it are.
    const auto base = parse_name(name) ? address.file.parent_path() : project_of(address.file);
    auto data = mlibs::ts::evaluate(address.file, {.root = project_of(address.file), .modules = std::move(*modules), .exported = address.exported});
    if (!data) return std::unexpected(data.error().text());
    return Content{std::move(*data), base};
}

std::expected<Made, std::string> Made::open(const std::filesystem::path& project, std::span<const mlibs::ts::NamedModule> built_in) {
    const auto model = mlibs::project::read(project);
    if (!model) return std::unexpected(model.error());
    Made made{.root = model->root, .entries = {}, .modules = {}};
    for (const auto& package : model->packages)
        for (const auto& entry : package.entries)
            if (entry.file.ends_with(".ts")) made.entries.push_back(package.dir / mcpplibs::os::fs::from_utf8(entry.file));
    if (made.entries.empty()) return made;
    auto modules = modules_for(made.entries.front(), built_in);
    if (!modules) return std::unexpected(modules.error());
    made.modules = std::move(*modules);
    return made;
}

std::expected<mlibs::ts::Contents, std::string> Made::contents(const std::map<std::filesystem::path, std::string>& texts) const {
    if (entries.empty()) return mlibs::ts::Contents{};
    auto read = mlibs::ts::contents(entries, {.root = root, .modules = modules, .texts = texts});
    if (!read) return std::unexpected(read.error().text());
    return std::move(*read);
}

std::expected<mlibs::ts::Contents, std::string> contents(const std::filesystem::path& project, std::span<const mlibs::ts::NamedModule> built_in) {
    return Made::open(project, built_in).and_then([](const Made& made) { return made.contents(); });
}

namespace {

const mlibs::ts::Export* export_at(const mlibs::ts::Contents& contents, std::string_view address) {
    const auto found = std::ranges::find(contents.exports, address, &mlibs::ts::Export::address);
    return found == contents.exports.end() ? nullptr : &*found;
}

std::string escaped(std::string_view token) {
    std::string out;
    for (const char letter : token) out += letter == '~' ? std::string("~0") : letter == '/' ? std::string("~1") : std::string(1, letter);
    return out;
}

// Where two values differ, deepest first found; what `held` covers is another export's, listed as its own.
void differences(mlibs::json::Node was, mlibs::json::Node now, const std::string& pointer, const std::vector<mlibs::ts::Held>& held,
                 std::vector<std::string>& out) {
    if (std::ranges::any_of(held, [&](const mlibs::ts::Held& one) { return one.pointer == pointer; })) return;
    if (was.is_object() && now.is_object()) {
        std::set<std::string> keys;
        for (const auto& [key, value] : was.members()) keys.insert(key);
        for (const auto& [key, value] : now.members()) keys.insert(key);
        for (const std::string& key : keys) differences(was[key], now[key], pointer + "/" + escaped(key), held, out);
    } else if (was.is_array() && now.is_array() && was.size() == now.size()) {
        for (std::size_t index = 0; index < was.size(); ++index) differences(was[index], now[index], std::format("{}/{}", pointer, index), held, out);
    } else if (was.dump() != now.dump()) {
        out.push_back(pointer);
    }
}

// What the change changes beside what was asked (`address`, `pointer`), over every export.
std::expected<std::vector<std::string>, std::string> also_changed(const mlibs::ts::Contents& was, const mlibs::ts::Contents& now, std::string_view address,
                                                                  std::string_view pointer) {
    std::vector<std::string> out;
    for (const auto& one : was.exports) {
        const auto* after = export_at(now, one.address);
        if (!after) return std::unexpected(std::format("with the change {} is not there", one.address));
        if (!one.problem.empty()) continue;
        if (!after->problem.empty()) return std::unexpected(std::format("with the change {} is not data: {}", one.address, after->problem));
        const auto old = mlibs::json::Document::parse(one.data.json, one.address);
        const auto changed = mlibs::json::Document::parse(after->data.json, one.address);
        if (!old || !changed) return std::unexpected(std::format("{} does not read as JSON", one.address));
        std::vector<std::string> pointers;
        differences(old->root(), changed->root(), "", one.held, pointers);
        for (const std::string& at : pointers)
            if (one.address != address || (at != pointer && !at.starts_with(std::string(pointer) + "/"))) out.push_back(std::format("{} {}", one.address, at));
    }
    return out;
}

// A value of a project's content as its source has it: the export that writes it (a held value's own), its pointer
// there, the ids on the way, and the modules it is followed through.
struct Site {
    const mlibs::ts::Export* one = nullptr;
    std::string at;
    std::optional<mlibs::json::Document> data;
    std::vector<std::string> ids;
};

std::expected<Site, std::string> site_of(const mlibs::ts::Contents& read, std::string_view address, std::string_view pointer) {
    Site site{.one = export_at(read, address), .at = std::string(pointer), .data = {}, .ids = {}};
    if (!site.one) {
        std::string there;
        for (const auto& each : read.exports) there += (there.empty() ? "" : ", ") + each.address;
        return std::unexpected(std::format("the project has no `{}`; it has {}", address, there.empty() ? "no content made in code" : there));
    }
    // A value held from another export is changed in that one.
    for (std::size_t hop = 0; hop < read.exports.size(); ++hop) {
        const auto held = std::ranges::find_if(site.one->held, [&](const mlibs::ts::Held& each) { return site.at.starts_with(each.pointer + "/"); });
        if (held == site.one->held.end()) break;
        site.at = site.at.substr(held->pointer.size());
        site.one = export_at(read, held->address);
    }
    if (!site.one->problem.empty()) return std::unexpected(std::format("{} is not data: {}", site.one->address, site.one->problem));
    if (site.at.empty() || site.at.front() != '/') return std::unexpected(std::string("the pointer names a value in what the export holds: /objects/0/fill"));
    auto data = mlibs::json::Document::parse(site.one->data.json, site.one->address);
    if (!data) return std::unexpected(data.error().text());
    for (std::size_t end = site.at.find('/', 1);; end = site.at.find('/', end + 1)) {
        site.ids.push_back(data->root().at(site.at.substr(0, end))["id"].text().value_or(""));
        if (end == std::string::npos) break;
    }
    site.data = std::move(*data);
    return site;
}

std::expected<std::string, std::string> text_in(const std::filesystem::path& file, const std::map<std::filesystem::path, std::string>& texts) {
    if (const auto held = texts.find(file); held != texts.end()) return held->second;
    auto read = mcpplibs::os::fs::read(file);
    if (!read) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::generic_utf8(file), read.error().message()));
    return std::move(*read);
}

// The project's modules as the placement follows them: a specifier's file, inside the project alone.
mlibs::ts::source::Imports imports_of(const std::filesystem::path& root, const std::map<std::filesystem::path, std::string>& texts) {
    return [&root, &texts](std::string_view from, std::string_view specifier) -> std::optional<mlibs::ts::source::Module> {
        const auto file = mlibs::ts::imported_file(root / mcpplibs::os::fs::from_utf8(from), specifier);
        if (!file) return std::nullopt;
        const auto inside = file->lexically_relative(root);
        if (inside.empty() || *inside.begin() == "..") return std::nullopt;
        const auto read = text_in(*file, texts);
        return read ? std::optional(mlibs::ts::source::Module{mcpplibs::os::fs::generic_utf8(inside), *read}) : std::nullopt;
    };
}

}  // namespace

std::expected<mlibs::ts::source::Written, std::string> written_at(const Made& project, const mlibs::ts::Contents& read, std::string_view address,
                                                                 std::string_view pointer, const std::map<std::filesystem::path, std::string>& texts) {
    const auto site = site_of(read, address, pointer);
    if (!site) return std::unexpected(site.error());
    const auto text = text_in(site->one->file, texts);
    if (!text) return std::unexpected(text.error());
    const mlibs::ts::source::Module module{mcpplibs::os::fs::generic_utf8(site->one->file.lexically_relative(project.root)), *text};
    return mlibs::ts::source::place(module, site->one->name, site->at, imports_of(project.root, texts), site->ids);
}

std::optional<std::string> computed_at(const Made& project, const mlibs::ts::Contents& read, std::string_view address, std::string_view pointer,
                                       const std::map<std::filesystem::path, std::string>& texts) {
    const auto written = written_at(project, read, address, pointer, texts);
    if (!written || written->absent || written->place.literal) return std::nullopt;
    return std::format("{}:{}", written->file, written->place.line);
}

std::expected<Change, std::string> change(const Made& project, const Asked& request, const std::map<std::filesystem::path, std::string>& texts,
                                          const mlibs::ts::Contents* read) {
    const std::filesystem::path& root = project.root;
    const std::string_view address = request.address, pointer = request.pointer, value = request.value;
    const auto asked = mlibs::json::Document::parse(value, "value");
    if (!asked) return std::unexpected(std::format("the value is JSON: {}", asked.error().text()));
    std::optional<mlibs::ts::Contents> own;
    if (!read) {
        auto now = project.contents(texts);
        if (!now) return std::unexpected(now.error());
        own = std::move(*now);
        read = &*own;
    }
    const mlibs::ts::Contents* before = read;
    // What is put in the source: the value, or the literal asked to be written — one literal and nothing more.
    const std::string source = request.written.empty() ? std::string(value) : request.written;
    if (!request.written.empty()) {
        const std::string probe = std::format("export default d({{ a: {} }});", source);
        if (mlibs::ts::source::value_at(probe, "/a") != std::optional<std::string_view>(source))
            return std::unexpected(std::format("`written` is one literal as a module writes it, not `{}`", source));
    }
    const auto text_of = [&](const std::filesystem::path& file) { return text_in(file, texts); };
    const auto relative = [&](const std::filesystem::path& file) { return mcpplibs::os::fs::generic_utf8(file.lexically_relative(root)); };
    // The project with the file changed, or why it is not read.
    const auto with = [&](const std::filesystem::path& file, const std::string& text) {
        auto changed = texts;
        changed[file] = text;
        return project.contents(changed);
    };

    if (pointer.starts_with("knob/")) {
        const std::string_view name = pointer.substr(5);
        const auto knob = std::ranges::find_if(before->knobs, [&](const mlibs::ts::Knob& one) { return one.name == name && one.file == address; });
        if (knob == before->knobs.end()) return std::unexpected(std::format("{} has no knob \"{}\" (`xdef contents` lists them)", address, name));
        if (!asked->root().is_number()) return std::unexpected(std::string("a knob is turned to a number"));
        const auto file = root / mcpplibs::os::fs::from_utf8(knob->file);
        auto text = text_of(file);
        if (!text) return std::unexpected(text.error());
        auto changed = mlibs::ts::source::set_knob(*text, knob->line, name, source);
        if (!changed) return std::unexpected(std::format("{}: {}", knob->file, changed.error()));
        const auto after = with(file, *changed);
        if (!after) return std::unexpected(std::format("with the change the project does not evaluate: {}", after.error()));
        auto also = also_changed(*before, *after, "", "");  // nothing was asked by pointer: every change is said
        if (!also) return std::unexpected(also.error());
        const std::string was = std::format("{}", knob->value);
        return Change{file, std::move(*text), std::move(*changed), std::string(address), std::string(pointer), was, {}, std::move(*also), std::move(*after)};
    }

    auto site = site_of(*before, address, pointer);
    if (!site) return std::unexpected(site.error());
    const mlibs::ts::Export* one = site->one;
    const std::string& at = site->at;
    const mlibs::json::Document* data = &*site->data;
    const std::vector<std::string>& ids = site->ids;
    auto text = text_of(one->file);
    if (!text) return std::unexpected(text.error());
    const auto imports = imports_of(root, texts);
    const mlibs::ts::source::Module module{relative(one->file), *text};
    const bool taken_out = asked->root().is_null() && request.written.empty() && static_cast<bool>(data->root().at(at));
    const auto written = mlibs::ts::source::place(module, one->name, at, imports, ids);
    auto changed = taken_out ? mlibs::ts::source::unset(module, one->name, at, imports, ids) : mlibs::ts::source::set(module, one->name, at, source, imports, ids);
    if (!changed) return std::unexpected(changed.error());
    const auto file = root / mcpplibs::os::fs::from_utf8(changed->file);
    auto was_text = text_of(file);
    if (!was_text) return std::unexpected(was_text.error());
    std::string replaced;  // the literal there, as it was written
    if (written && written->place.literal && written->file == changed->file) replaced = was_text->substr(written->place.begin, written->place.end - written->place.begin);
    auto after = with(file, changed->text);
    if (!after) return std::unexpected(std::format("with the change the project does not evaluate: {}", after.error()));
    const auto* now = export_at(*after, one->address);
    const auto result = now ? mlibs::json::Document::parse(now->data.json, now->address) : mlibs::json::Document::parse("null", "gone");
    const bool came_out = now && now->problem.empty() && result &&
                          (taken_out ? !result->root().at(at) : result->root().at(at).dump() == asked->root().dump());
    if (!came_out)
        return std::unexpected(std::format("`{}` of {} is not changed by writing it at {}:{}:{}: what comes after computes it", at, one->address, changed->file,
                                           written ? written->place.line : 0, written ? written->place.column : 0));
    auto also = also_changed(*before, *after, one->address, at);
    if (!also) return std::unexpected(also.error());
    return Change{file, std::move(*was_text), std::move(changed->text), one->address, at, data->root().at(at).dump(), std::move(replaced), std::move(*also), std::move(*after)};
}

std::vector<Problem> check(const std::filesystem::path& root, const Registry& registry) {
    std::vector<Problem> problems;
    for (const auto& problem : registry.problems) problems.push_back({"mcpp.toml", problem});
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (auto walker = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, error);
         walker != std::filesystem::recursive_directory_iterator(); walker.increment(error)) {
        if (error) break;
        const auto leaf = mcpplibs::os::fs::utf8(walker->path().filename());
        if (walker->is_directory(error)) {
            // Build trees, a test's fixtures (wrong on purpose), and another repository (a submodule) are skipped.
            const bool other_repository = std::filesystem::exists(walker->path() / ".git", error);
            if (std::ranges::contains(build_trees, leaf) || leaf == "fixtures" || other_repository || (leaf.starts_with('.') && leaf != ".agents"))
                walker.disable_recursion_pending();
            continue;
        }
        if (parse_name(leaf)) files.push_back(walker->path());
    }
    std::ranges::sort(files);
    for (const auto& file : files) {
        const auto relative = mcpplibs::os::fs::generic_utf8(file.lexically_relative(root));
        const auto name = *parse_name(mcpplibs::os::fs::utf8(file.filename()));
        if (name.container != container) {
            problems.push_back({relative, std::format("named with the earlier container's suffix (.{}.): `xdef migrate` renames it .{}.", name.container, container)});
            continue;
        }
        const Kind* kind = registry.find(name.kind);
        if (!kind) {
            problems.push_back({relative, std::format("a {} file, and no package registers the kind {} ([[package.metadata.openmui.xdef]] kinds)",
                                                      name.kind, name.kind)});
            continue;
        }
        // Declared data has a define module; what has none is made in code (`src/<name>.ts`) or written by tools (D-421).
        if (name.extension == "ts" && kind->module.empty()) {
            problems.push_back({relative, std::format("a {} is not declared data: {}'s module makes it in code, in a file of its own name (`{}.ts`)", name.kind, kind->owner, name.name)});
            continue;
        }
        if (name.extension == "json") {
            // A snapshot (`{"<kind>": value}`) names its format: the reader's first check, held for committed files too.
            std::ifstream in(file, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(in), {}};
            // A document in its owner's own shape that already says `$format` says it right too.
            const auto document = mlibs::json::Document::parse(text, relative);
            if (!document || !document->root().is_object()) continue;
            const auto root = document->root();
            const bool snapshot_shaped = root[name.kind] && std::ranges::all_of(root.members(), [&](const auto& member) {
                return member.first == name.kind || member.first == format_key;
            });
            if (snapshot_shaped || root[format_key])
                if (const auto wrong = format_problem(root[format_key].text(), name.kind, kind->major)) problems.push_back({relative, *wrong});
            continue;
        }
        if (name.extension != "ts") continue;
        // A module with a committed snapshot beside it: the snapshot is what the module says now.
        auto sibling = file;
        sibling.replace_extension(".json");
        std::ifstream in(sibling, std::ios::binary);
        if (!in) continue;
        const std::string committed{std::istreambuf_iterator<char>(in), {}};
        auto made = snapshot(file, registry);
        if (!made) {
            problems.push_back({relative, made.error().text()});
            continue;
        }
        if (*made != committed)
            problems.push_back({mcpplibs::os::fs::generic_utf8(sibling.lexically_relative(root)),
                                std::format("is not what {} evaluates to now: `xdef snapshot {} --write`", mcpplibs::os::fs::utf8(file.filename()), relative)});
    }
    return problems;
}

namespace {

// The texts a migration reads: sources, data, documents, scripts, manifests.
constexpr std::array text_extensions{".cpp", ".cppm", ".h", ".ts", ".mts", ".js", ".mjs", ".json", ".jsonl", ".md", ".toml", ".yml", ".yaml",
                                     ".txt", ".html", ".css", ".slang", ".sh", ".ps1", ".py", ".in", ".mcpp", ".svg", ".xml"};

bool identifier(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// `.xdef.ts`, `.xdef.json`, `.xdef.jsonl` (not followed by more of a word) become `.xdef.…`.
std::string rewritten(std::string_view text, std::size_t& count) {
    const std::string from = std::format(".{}.", earlier_container), to = std::format(".{}.", container);
    std::string out;
    out.reserve(text.size());
    std::size_t at = 0;
    while (true) {
        const auto found = text.find(from, at);
        if (found == std::string_view::npos) break;
        const auto rest = text.substr(found + from.size());
        std::size_t length = 0;
        for (const std::string_view extension : {"jsonl", "json", "ts"})
            if (rest.starts_with(extension) && (rest.size() == extension.size() || !identifier(rest[extension.size()]))) {
                length = extension.size();
                break;
            }
        out.append(text.substr(at, found - at));
        out.append(length ? to : from);
        count += length ? 1 : 0;
        at = found + from.size();
    }
    out.append(text.substr(at));
    return out;
}

}  // namespace

Migration migrate(const std::filesystem::path& root, const Registry& registry, bool write, std::span<const std::string> notes) {
    Migration migration;
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (auto walker = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, error);
         walker != std::filesystem::recursive_directory_iterator(); walker.increment(error)) {
        if (error) break;
        const auto leaf = mcpplibs::os::fs::utf8(walker->path().filename());
        if (walker->is_directory(error)) {
            // Build trees, tools' caches, and another repository (a submodule: its own `.git`) are not this tree's.
            const bool other_repository = std::filesystem::exists(walker->path() / ".git", error);
            if (std::ranges::contains(build_trees, leaf) || other_repository || (leaf.starts_with('.') && leaf != ".agents" && leaf != ".github"))
                walker.disable_recursion_pending();
            continue;
        }
        if (walker->is_regular_file(error)) files.push_back(walker->path());
    }
    std::ranges::sort(files);
    for (const auto& file : files) {
        const auto relative = mcpplibs::os::fs::generic_utf8(file.lexically_relative(root));
        const auto extension = mcpplibs::os::fs::utf8(file.extension());
        const bool note = extension == ".md" && std::ranges::any_of(notes, [&](const std::string& prefix) { return relative.starts_with(prefix); });
        if (!note && std::ranges::contains(text_extensions, extension)) {
            std::ifstream in(file, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(in), {}};
            std::size_t count = 0;
            if (!text.contains('\0'))
                if (auto changed = rewritten(text, count); count) {
                    migration.edited.push_back(relative);
                    migration.replacements += count;
                    if (write) std::ofstream(file, std::ios::binary) << changed;
                }
        }
        const auto name = parse_name(mcpplibs::os::fs::utf8(file.filename()));
        if (!name || name->container != earlier_container || !registry.find(name->kind)) continue;
        auto moved = file;
        moved.replace_filename(mcpplibs::os::fs::from_utf8(std::format("{}.{}.{}.{}", name->name, name->kind, container, name->extension)));
        migration.renamed.emplace_back(relative, mcpplibs::os::fs::generic_utf8(moved.lexically_relative(root)));
        if (write) std::filesystem::rename(file, moved, error);
    }
    return migration;
}

}  // namespace mlibs::xdef
