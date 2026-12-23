// The rules over the repository's data and documents (moved from tools/lint/lint.py): documents, media,
// ops, skills, agent-surface, typescript, matter, shader-inputs, status, maturity and platform-table.
module mlibs.devtools.lint;

import std;
import mcpplibs.os;
import tomlplusplus;
import mlibs.ops;
import mlibs.schema.tool;
import mlibs.json;
import mlibs.xdef.tool;
import mlibs.devtools.repos;
import :tree;
import mlibs.ascii;

namespace mlibs::devtools::lint {

namespace fs = std::filesystem;

namespace {


const toml::table* table_at(const toml::table* data, std::string_view key) {
    if (!data || !data->get(key)) return nullptr;
    return data->get(key)->as_table();
}

const toml::table* openmui_metadata(const toml::table& data) { return table_at(table_at(table_at(&data, "package"), "metadata"), "openmui"); }

std::string package_name(const toml::table& data) {
    const auto* package = table_at(&data, "package");
    if (!package) return {};
    const std::string name = package->get("name") ? package->get("name")->value_or(std::string{}) : std::string{};
    const auto space = package->get("namespace") ? package->get("namespace")->value<std::string>() : std::nullopt;
    return space ? *space + "." + name : name;
}

std::string extension(std::string_view path) {
    const auto slash = path.rfind('/');
    const auto dot = path.rfind('.');
    return dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash) ? std::string{} : mlibs::ascii::lower(std::string(path.substr(dot)));
}

std::string file_name(std::string_view path) {
    const auto slash = path.rfind('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

std::string parent_of(std::string_view path) {
    const auto slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string(".") : std::string(path.substr(0, slash));
}

std::vector<std::string> all_matches(const std::string& text, const std::regex& pattern, int group = 1) {
    std::vector<std::string> out;
    for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) out.push_back((*it)[group].str());
    return out;
}

// The ordinary string literals of a C++ source with their lines; comments and raw strings skipped.
std::vector<std::pair<std::size_t, std::string>> string_literals(std::string_view text) {
    std::vector<std::pair<std::size_t, std::string>> out;
    std::size_t at = 0, line = 1;
    const std::size_t size = text.size();
    const auto lines_in = [&](std::size_t from, std::size_t to) { return static_cast<std::size_t>(std::count(text.begin() + from, text.begin() + to, '\n')); };
    while (at < size) {
        const char c = text[at];
        if (text.substr(at).starts_with("//")) {
            const auto end = text.find('\n', at);
            at = end == std::string_view::npos ? size : end;
        } else if (text.substr(at).starts_with("/*")) {
            auto end = text.find("*/", at + 2);
            end = end == std::string_view::npos ? size : end + 2;
            line += lines_in(at, end);
            at = end;
        } else if (c == 'R' && text.substr(at).starts_with("R\"") && (at == 0 || !(std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_'))) {
            const auto open = text.find('(', at + 2);
            std::size_t end = size;
            if (open != std::string_view::npos) {
                const std::string closing = std::format("){}\"", text.substr(at + 2, open - at - 2));
                const auto close = text.find(closing, open + 1);
                if (close != std::string_view::npos) end = close + closing.size();
            }
            line += lines_in(at, end);
            at = end;
        } else if (c == '"') {
            std::size_t end = at + 1;
            while (end < size && text[end] != '"' && text[end] != '\n') end += text[end] == '\\' ? 2 : 1;
            out.emplace_back(line, std::string(text.substr(at + 1, std::min(end, size) - at - 1)));
            at = end + 1;
        } else if (c == '\'' && !(at > 0 && std::isalnum(static_cast<unsigned char>(text[at - 1])))) {
            std::size_t end = at + 1;
            while (end < size && text[end] != '\'' && text[end] != '\n') end += text[end] == '\\' ? 2 : 1;
            at = end + 1;
        } else {
            line += c == '\n';
            ++at;
        }
    }
    return out;
}


const std::regex& operation_in_source() {
    static const std::regex pattern(R"lit("([a-z0-9_-]+\.[a-z0-9._-]+)"\s*,\s*openas::Effect::)lit");
    return pattern;
}
const std::regex& operation_in_catalog() {
    static const std::regex pattern(R"lit(\bname:\s*"([a-z0-9_-]+\.[a-z0-9._-]+)")lit");
    return pattern;
}

}  // namespace

bool glob_match(std::string_view pattern, std::string_view path) {
    if (pattern.empty()) return path.empty();
    if (pattern.starts_with("**/")) {
        for (std::size_t at = 0;; ) {
            if (glob_match(pattern.substr(3), path.substr(at))) return true;
            const auto slash = path.find('/', at);
            if (slash == std::string_view::npos) return false;
            at = slash + 1;
        }
    }
    if (pattern == "**") return true;
    if (pattern.front() == '*') {
        for (std::size_t at = 0; at <= path.size(); ++at) {
            if (glob_match(pattern.substr(1), path.substr(at))) return true;
            if (at < path.size() && path[at] == '/') return false;
        }
        return false;
    }
    return !path.empty() && path.front() == pattern.front() && glob_match(pattern.substr(1), path.substr(1));
}

// Every file under the root (skipping build and tool directories), as "/" paths, in order.
std::vector<std::string> every_file(const fs::path& root) {
    std::vector<std::string> out;
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, error); it != fs::recursive_directory_iterator();
         it.increment(error)) {
        if (error) break;
        const std::string name = mcpplibs::os::fs::generic_utf8(it->path().filename());
        if (it->is_directory(error)) {
            if (skipped_directory(it->path())) it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file(error)) out.push_back(mcpplibs::os::fs::generic_utf8(it->path().lexically_relative(root)));
    }
    std::ranges::sort(out);
    return out;
}

std::vector<Problem> check_data(const Workspace& workspace, std::span<const std::pair<std::string, std::string>> owed) {
    std::vector<Problem> problems;
    const auto add = [&](std::string_view rule, std::string where, std::string message) { problems.push_back({std::string(rule), std::move(where), std::move(message)}); };
    const fs::path& root = workspace.root;
    const auto done = [&](std::string_view part) {  // a rule's part of the run, when it is timed
        if (workspace.lap) workspace.lap(std::format("data: {}", part));
    };
    const auto files = every_file(root);
    const auto text_of = [&](std::string_view path) { return mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(path)).value_or(""); };

    // data-format (D-209): every declared data file's kind registered by one owner, every committed snapshot
    // what its module evaluates to now (mlibs.xdef, the container's checker).
    if (auto registry = mlibs::xdef::Registry::read(root); !registry)
        add("data-format", "mcpp.toml", registry.error());
    else
        for (auto& problem : mlibs::xdef::check(root, *registry)) add("data-format", std::move(problem.file), std::move(problem.text));

    done("data-format");
    // documents: the data files a committed schema governs.
    struct Governed {
        std::string_view suffix, schema, how;
    };
    for (const Governed governed : {Governed{".view.xdef.json", "view.schema.json", "omui schema --out spec/schema/view.schema.json"},
                                    Governed{".scenario.xdef.json", "scenario.schema.json", "spec/conformance/S/README.md describes it"},
                                    Governed{".trace.xdef.json", "scenario.schema.json", "spec/conformance/S/README.md describes it"}}) {
        std::vector<std::string> documents;
        for (const auto& file : files)
            if (file.ends_with(governed.suffix)) documents.push_back(file);
        if (documents.empty()) continue;
        // The specification's schemas: in the tree (a submodule) or beside it (a repository's checkout of it).
        std::error_code missing;
        const std::string_view spec = workspace.own.empty() || fs::exists(root / "spec" / "schema", missing) ? "spec" : "../spec";
        const std::string schema_path = std::format("{}/schema/{}", spec, governed.schema);
        const auto schema_text = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(schema_path));
        if (!schema_text) {
            add("documents", schema_path, std::format("missing ({})", governed.how));
            continue;
        }
        const auto schema = mlibs::json::Document::parse(*schema_text, schema_path);
        if (!schema) {
            add("documents", schema_path, schema.error().message);
            continue;
        }
        for (const auto& path : documents) {
            const auto document = mlibs::json::Document::parse(text_of(path), path);
            if (!document) {
                add("documents", std::format("{}:{}:{}", path, document.error().line, document.error().column), document.error().message);
                continue;
            }
            for (const auto& problem : mlibs::json::validate(*schema, *document))
                add("documents", std::format("{} {}", problem.file == schema_path ? schema_path : path, problem.at.empty() ? "/" : problem.at),
                    problem.message.substr(0, 200));
        }
    }

    done("documents");
    // media: a picture stays under 1 MB; every showcase shows its own picture from media/.
    constexpr std::array pictures{".png", ".gif", ".jpg", ".jpeg", ".webp", ".apng"};
    for (const auto& file : files) {
        if (!std::ranges::contains(pictures, extension(file))) continue;
        std::error_code error;
        const auto size = fs::file_size(root / mcpplibs::os::fs::from_utf8(file), error);
        if (!error && size > 1024 * 1024) add("media", file, std::format("{} KB: a picture stays under 1 MB (smaller, fewer frames)", size / 1024));
    }
    {
        std::error_code error;
        std::vector<fs::path> showcases;
        for (const auto& entry : fs::directory_iterator(root / "showcase", error))
            if (fs::exists(entry.path() / "mcpp.toml")) showcases.push_back(entry.path());
        std::ranges::sort(showcases);
        static const std::regex shown(R"(!\[[^\]]*\]\((media/[^)\s]+)\))");
        for (const auto& directory : showcases) {
            const std::string text = mcpplibs::os::fs::read(directory / "README.md").value_or("");
            const auto found = all_matches(text, shown);
            if (std::ranges::none_of(found, [&](const std::string& path) { return fs::exists(directory / mcpplibs::os::fs::from_utf8(path)); }))
                add("media", mcpplibs::os::fs::generic_utf8(directory.lexically_relative(root)) + "/README.md", "shows no picture of its own from media/ (the media command)");
        }
    }

    done("media");
    // ops: a package that declares operations (a name with an openas effect) has their catalogs, with tasks; a
    // whole name a catalog gives another's (`omui/ui.capture`) is one of that catalog's operations.
    std::map<std::string, std::set<std::string>> operations_of;  // a catalog's product → its operations
    std::vector<std::pair<std::string, std::string>> referred;   // (catalog, whole name)
    for (const auto& member : workspace.members) {
        const std::string base = member.path == "." ? std::string() : member.path + "/";
        std::map<std::string, std::string> declared;
        std::vector<std::string> catalogs;
        for (const auto& file : files) {
            if (!owns(member.path, file)) continue;
            const std::string within(within_member(member.path, file));
            if (!within.contains('/') && (within.ends_with(".ops.omui.toml") || within.ends_with(".ops.xdef.ts"))) catalogs.push_back(file);
            const std::string ext = extension(file);
            if (ext != ".cppm" && ext != ".cpp" && ext != ".ixx" && ext != ".cc" && ext != ".cxx" && ext != ".h" && ext != ".hpp" && ext != ".hh" && ext != ".hxx" &&
                ext != ".inl")
                continue;
            auto parts = std::views::split(std::string_view(within), '/');
            bool skipped = false;
            for (auto part : parts) skipped = skipped || std::string_view(part.begin(), part.end()) == "tests" || std::string_view(part.begin(), part.end()) == "generated";
            // A member inside this one declares its own operations, with its own catalog.
            for (const auto& other : workspace.members) skipped = skipped || (other.path.starts_with(base) && file.starts_with(other.path + "/"));
            if (skipped) continue;
            const std::string text = text_of(file);  // names are string literals: not blanked
            if (!text.contains("openas::Effect::")) continue;  // the pattern's literal part: no search where it is not
            for (const auto& name : all_matches(text, operation_in_source())) declared.try_emplace(name, file);
        }
        if (declared.empty() && catalogs.empty()) continue;
        if (catalogs.empty()) {
            std::string first;
            for (std::size_t shown = 0; const auto& [name, _] : declared) {
                if (shown++ == 3) break;
                first += (first.empty() ? "" : ", ") + name;
            }
            add("ops", base, std::format("declares operations ({}…) but has no catalog: a <product>.ops.omui.toml or .ops.xdef.ts", first));
            continue;
        }
        std::set<std::string> listed;
        bool with_tasks = false;  // the procedure (D-322): what an agent new to it begins with
        for (const auto& catalog : catalogs) {
            const std::string text = text_of(catalog);
            if (catalog.ends_with(".ts")) {
                for (auto& name : all_matches(text, operation_in_catalog())) listed.insert(std::move(name));
                // Its outputs, where the catalog says beside it, are what ops-gen makes of it now.
                const auto read = mlibs::ops::read_catalog_file(root / mcpplibs::os::fs::from_utf8(catalog));
                if (!read) {
                    add("ops", catalog, read.error().empty() ? std::string("does not read") : read.error().front());
                    continue;
                }
                with_tasks = with_tasks || !read->tasks.empty();
                for (const auto& operation : read->operations) operations_of[read->product].insert(operation.name);
                for (const auto& whole : read->refers) referred.emplace_back(catalog, whole);
                const fs::path out = (root / mcpplibs::os::fs::from_utf8(catalog)).parent_path() / mcpplibs::os::fs::from_utf8(read->generated);
                const auto current = [&](const fs::path& file, const std::string& now) {
                    if (mcpplibs::os::fs::read(file).value_or("") != now)
                        add("ops", mcpplibs::os::fs::generic_utf8(file.lexically_relative(root)),
                            std::format("not what {} makes now: ops-gen {} --out {}", file_name(catalog), catalog, mcpplibs::os::fs::generic_utf8(out.lexically_relative(root))));
                };
                if (!read->module.empty()) current(out / mcpplibs::os::fs::from_utf8(read->partition + ".cppm"), mlibs::ops::emit_catalog_cpp(*read, file_name(catalog)));
                current(out / mcpplibs::os::fs::from_utf8(read->product + ".ops.json"), mlibs::ops::emit_catalog_json(*read));
                current(out / mcpplibs::os::fs::from_utf8(read->product + ".ops.md"), mlibs::ops::emit_catalog_markdown(*read));
                continue;
            }
            try {
                const auto data = toml::parse(text);
                if (const auto* operations = data.get("operation") ? data.get("operation")->as_array() : nullptr)
                    for (const auto& operation : *operations)
                        if (const auto* table = operation.as_table(); table && table->get("name")) listed.insert(table->get("name")->value_or(std::string{}));
            } catch (const toml::parse_error& failure) {
                add("ops", catalog, std::string(failure.description()));
            }
        }
        std::string names;
        for (const auto& catalog : catalogs) names += (names.empty() ? "" : " or ") + file_name(catalog);
        for (const auto& [name, where] : declared)
            if (!listed.contains(name)) add("ops", where, std::format("operation `{}` is not in {}", name, names));
        if (!with_tasks && std::ranges::any_of(catalogs, [](const std::string& catalog) { return catalog.ends_with(".ts"); }))
            add("ops", base, "has operations but no tasks: what an agent new to it begins with, each step a request (D-322)");
        // One source of an agent's guidance (D-321): the procedure is the catalog's tasks, not a page beside it.
        if (fs::exists(root / mcpplibs::os::fs::from_utf8(member.path) / "skill.omui.md"))
            add("ops", base + "skill.omui.md", "a hand-written skill: its practice goes into the catalog's tasks (doc and steps), and the page is generated");
    }
    // A product this tree does not hold is another repository's: checked where both are (its lower repositories beside).
    for (const auto& [catalog, whole] : referred) {
        const std::string product = whole.substr(0, whole.find('/')), name = whole.substr(whole.find('/') + 1);
        const auto found = operations_of.find(product);
        if (found != operations_of.end() && !found->second.contains(name))
            add("ops", catalog, std::format("names `{}`: `{}` has no operation `{}`", whole, product, name));
    }

    done("ops");
    // schema: a schema's declaration (`<name>.schema.xdef.ts`) that names where its code goes has that code current —
    // what schema-gen makes of it now (the world plan's WO2).
    for (const auto& file : files) {
        if (!file.ends_with(".schema.xdef.ts")) continue;
        const auto schema = mlibs::schema::tool::read_file(root / mcpplibs::os::fs::from_utf8(file));
        if (!schema) {
            add("schema", file, schema.error().empty() ? std::string("does not read") : schema.error().front());
            continue;
        }
        if (schema->generated().empty()) continue;  // data alone: nothing generated
        for (const auto& [output, text] : mlibs::schema::tool::outputs(*schema, root / mcpplibs::os::fs::from_utf8(file)))
            if (mcpplibs::os::fs::read(output).value_or("") != text)
                add("schema", mcpplibs::os::fs::generic_utf8(output.lexically_relative(root)), std::format("not what {} makes now: schema-gen {}", file_name(file), file));
    }
    done("schema");
    // agent-surface (D-174): every package of a project says how an agent reaches what it holds — the packages under
    // the paths its repository's identity names (`lint.agentSurface`).
    {
        struct Declared {
            std::string member;
            const toml::node* said;
        };
        std::map<std::string, Declared> declared;
        std::vector<std::string> projects;
        for (const auto& member : workspace.members) {
            if (!member.data || !says_agent_surface(workspace, member.path)) continue;
            projects.push_back(member.path);
            const auto* metadata = openmui_metadata(*member.data);
            declared[package_name(*member.data)] = {member.path, metadata ? metadata->get("agent") : nullptr};
        }
        const auto is_owed = [&](std::string_view path) { return std::ranges::any_of(owed, [&](const auto& row) { return row.first == path; }); };
        std::set<std::string> owed_packages, subjects;
        for (const auto& [name, one] : declared) {
            if (is_owed(one.member)) owed_packages.insert(name);
            if (one.said && one.said->value<std::string>() == "subject") subjects.insert(name);
        }
        // A subject of a repository below, beside this one (omui.agent for meng's, oweb's and Meng Studio's parts).
        for (const auto& external : workspace.externals)
            if (const auto* metadata = external.data ? openmui_metadata(*external.data) : nullptr;
                metadata && metadata->get("agent") && metadata->get("agent")->value<std::string>() == "subject")
                subjects.insert(package_name(*external.data));
        for (const auto& [path, _] : owed)
            if (!std::ranges::contains(projects, path)) {
                const Place at = workspace.place(path);
                add("agent-surface", at.repository && !at.repository->identity.empty() ? at.repository->identity : path,
                    std::format("the owed list (`lint.owed`) names {}, which is no member that says its agent surface", path));
            }
        // Path dependencies of every project member (tests' and features' too), for where a subject's suite may run.
        const auto takes = [&](const Member& member, std::string_view other) {
            for (const auto* table : {table_at(&*member.data, "dependencies"), table_at(&*member.data, "dev-dependencies")})
                if (table)
                    for (const auto& [name, node] : flatten(*table))
                        if (const auto* spec = node->as_table(); spec && dependency_at(workspace, member.path, name, *spec) == other)
                            return true;
            if (const auto* features = table_at(&*member.data, "feature-deps"))
                for (const auto& [_, table] : *features)
                    if (const auto* one = table.as_table())
                        for (const auto& [name, node] : flatten(*one))
                            if (const auto* spec = node->as_table(); spec && dependency_at(workspace, member.path, name, *spec) == other)
                                return true;
            return false;
        };
        static const std::regex heading(R"((^|\n)#{2,3} Agent surface\b)");
        static const std::regex suite(R"((^|\n)\s*import\s+meng\.agent\.cts\s*;)");
        std::vector<std::pair<std::string, Declared>> ordered(declared.begin(), declared.end());
        std::ranges::sort(ordered, {}, [](const auto& entry) { return entry.second.member; });
        for (const auto& [name, one] : ordered) {
            const std::string where = one.member + "/mcpp.toml";
            const auto catalogs = [&] {
                return std::ranges::any_of(files, [&](const std::string& file) {
                    return owns(one.member, file) && !within_member(one.member, file).contains('/') && file.ends_with(".ops.xdef.ts");
                });
            };
            if (is_owed(one.member)) {
                if (one.said) add("agent-surface", where, "declares its agent surface and is still owed: take it off the lint's owed list");
                continue;
            }
            const auto text = one.said ? one.said->value<std::string>() : std::nullopt;
            const auto* table = one.said ? one.said->as_table() : nullptr;
            if (!one.said) {
                add("agent-surface", where,
                    "says nothing of its agent surface: [package.metadata.openmui] agent = \"subject\", \"tool\", { part = \"<package>\" } or { library = \"<why>\" } "
                    "(D-174: the surface is designed first)");
            } else if (text == "subject") {
                if (!catalogs()) add("agent-surface", where, "is a subject without a catalog of its own (<product>.ops.xdef.ts)");
                // The package's README as its repository has it (hanim's package is a directory of its own there, its
                // README a file of the project's repository/ here).
                const Place landed = workspace.place(one.member);
                const std::string readme = (landed.repository ? workspace.here(landed.repository->name, landed.path.empty() ? "README.md" : landed.path + "/README.md")
                                                              : std::nullopt)
                                               .value_or(one.member + "/README.md");
                if (!std::regex_search(mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(readme)).value_or(""), heading))
                    add("agent-surface", readme,
                        "is a subject's and has no \"Agent surface\" section (subject and addresses, observation, operations and effects, causes, preview and "
                        "time, budgets and tiers, what it cannot do)");
                std::vector<std::string> holders{one.member};
                for (const auto& member : workspace.members)
                    if (member.data && member.path != one.member && says_agent_surface(workspace, member.path) && takes(member, one.member))
                        holders.push_back(member.path);
                const bool run = std::ranges::any_of(files, [&](const std::string& file) {
                    return file.ends_with(".cpp") && std::ranges::any_of(holders, [&](const std::string& holder) { return file.starts_with(holder + "/tests/"); }) &&
                           std::regex_search(text_of(file), suite);
                });
                if (!run)
                    add("agent-surface", where,
                        "is a subject no test runs the contract suite on (import meng.agent.cts; contract::run(probe)): in its own tests, or in those of a member that takes it");
            } else if (text == "tool") {
                if (!catalogs()) add("agent-surface", where, "is a tool without a catalog (<product>.ops.xdef.ts)");
            } else if (table && table->size() == 1 && table->get("part") && table->get("part")->value<std::string>()) {
                const std::string part = *table->get("part")->value<std::string>();
                if (part == name || (!subjects.contains(part) && !owed_packages.contains(part)))
                    add("agent-surface", where, std::format("is part of `{}`, which is no subject among the projects' packages (nor one still owed)", part));
            } else if (table && table->size() == 1 && table->get("library") && table->get("library")->value<std::string>()) {
                const std::string why = *table->get("library")->value<std::string>();
                std::istringstream words(why);
                if (std::distance(std::istream_iterator<std::string>(words), std::istream_iterator<std::string>()) < 3)
                    add("agent-surface", where, "is a library and does not say why it holds nothing an agent could reach");
            } else {
                std::ostringstream shown;
                if (table) shown << *table;
                else if (text) shown << '\'' << *text << '\'';
                add("agent-surface", where, std::format("`agent = {}` is none of \"subject\", \"tool\", {{ part = \"<package>\" }}, {{ library = \"<why>\" }}", shown.str()));
            }
        }
    }

    done("agent-surface");
    // typescript (D-139): no `*.omui.toml` data file is read any more.
    for (const auto& file : files)
        if (file.ends_with(".omui.toml")) {
            const std::string name = file_name(file);
            add("typescript", file, std::format("is TOML: write it as {}.ts (a data module, export default define…)", name.substr(0, name.size() - 5)));
        }

    done("typescript");
    // matter (D-165): no law names a material; no kernel source names one.
    {
        constexpr std::string_view standard_path = "modules/projects/meng/kernel/matter/standard.matter.xdef.json";
        constexpr std::array kernels{"modules/projects/meng/kernel/matter/src", "modules/projects/meng/kernel/cellular/src",
                                     "modules/projects/meng/kernel/dynamics/src"};
        std::set<std::string> standard;
        static const std::regex token(R"([A-Za-z_]\w*)");
        for (const auto& file : files) {
            if (!file.ends_with(".matter.xdef.json")) continue;
            const auto document = mlibs::json::Document::parse(text_of(file), file);
            const auto matter = document ? document->root()["matter"] : mlibs::json::Node{};
            if (!document || !document->root().is_object() || (matter && !matter.is_object())) {
                add("matter", file, "is not a matter definition's snapshot (xdef snapshot writes it)");
                continue;
            }
            std::set<std::string> materials;
            if (const auto list = matter["materials"]; list.is_object())
                for (const auto& [name, _] : list.members()) materials.insert(name);
            if (file == standard_path) standard = materials;
            std::size_t recipes = 0;
            const auto laws = matter["laws"];
            for (std::size_t index = 0; laws.is_array() && index < laws.size(); ++index) {
                const auto law = laws[index];
                if (law["recipe"].boolean().value_or(false) || (law["recipe"] && !law["recipe"].is_boolean() && !law["recipe"].is_null())) {
                    ++recipes;
                    continue;
                }
                const auto as_text = [](const mlibs::json::Node& node) { return node.text() ? *node.text() : (node ? node.dump() : std::string{}); };
                std::vector<std::pair<std::string, std::string>> texts{{"when", as_text(law["when"])}, {"become", as_text(law["become"])}};
                for (const std::string kind : {"add", "take", "set", "raise", "lower"})
                    if (const auto amounts = law[kind]; amounts.is_object())
                        for (const auto& [target, amount] : amounts.members()) texts.emplace_back(kind + "/" + target, as_text(amount));
                for (const auto& [where, text] : texts)
                    for (const auto& word : all_matches(text, token, 0))
                        if (materials.contains(word))
                            add("matter", file,
                                std::format("/laws/{}/{}: `{}` is a material — a law reads properties, and a thing becomes what its own column says; a special case "
                                            "says `recipe: true` and is counted (D-165)", index, where, word));
            }
            if (recipes > 0)
                add("matter", file, std::format("{} law(s) marked `recipe: true`, 0 allowed: say each one's reason in the lint's recipes, or write it as properties", recipes));
        }
        if (!standard.empty())
            for (const auto& file : files) {
                if (std::ranges::none_of(kernels, [&](std::string_view base) { return file.starts_with(std::string(base) + "/"); })) continue;
                // A suite kept as its owner's feature (src/cts/) builds its cases' worlds of named materials, as tests do.
                if (!extension(file).starts_with(".cpp") || file.contains("/generated/") || file.contains("/src/cts/")) continue;
                for (const auto& [line, literal] : string_literals(text_of(file)))
                    if (standard.contains(literal))
                        add("matter", std::format("{}:{}", file, line),
                            std::format("names the material `{}`: a kernel knows columns, channels and numbers — what a material does is its row's and the laws' to say (D-165)",
                                        literal));
            }
    }

    done("matter");
    // licenses, for assets (the design 2026-12-20 §15.2): each asset's description says its licence — an SPDX
    // identifier, no GPL or AGPL (D-83) — and a generated one its rights.
    for (const auto& file : files) {
        if (!file.ends_with(".asset.xdef.json")) continue;
        const auto document = mlibs::json::Document::parse(text_of(file), file);
        const auto asset = document ? document->root()["asset"] : mlibs::json::Node{};
        if (!document || document->root()["$format"].text() != "asset@1" || !asset.is_object()) {
            add("licenses", file, "is not an asset's description (asset@1)");
            continue;
        }
        const std::string licence = asset["license"].text().value_or("");
        if (licence.empty()) add("licenses", file, "states no licence: every asset states one, an SPDX identifier (asset.set with `license`)");
        else if (licence.starts_with("GPL-") || licence.starts_with("AGPL-")) add("licenses", file, std::format("{}: no GPL or AGPL in openmui's assets (D-83)", licence));
        if (asset["origin"]["by"].text() == "generated" && asset["rights"].text().value_or("").empty())
            add("licenses", file, "a generated asset states its rights (asset.set with `rights`)");
    }
    // shader-inputs: a vertex struct's TEXCOORD places from 0, in order.
    {
        static const std::regex structure(R"(struct\s+VIn\s*\{([\s\S]*?)\};)");
        static const std::regex place(R"(:\s*TEXCOORD(\d+))");
        for (const auto& file : files) {
            if (!file.starts_with("modules/") || !file.ends_with(".slang")) continue;
            const std::string text = text_of(file);
            for (std::sregex_iterator it(text.begin(), text.end(), structure), end; it != end; ++it) {
                const std::string body = (*it)[1].str();
                std::vector<int> numbers;
                for (const auto& number : all_matches(body, place)) numbers.push_back(std::stoi(number));
                bool ordered = true;
                for (std::size_t at = 0; at < numbers.size(); ++at) ordered = ordered && numbers[at] == static_cast<int>(at);
                if (ordered) continue;
                std::string list = "[";
                for (std::size_t at = 0; at < numbers.size(); ++at) list += std::format("{}{}", at ? ", " : "", numbers[at]);
                const auto line = std::count(text.begin(), text.begin() + it->position(), '\n') + 1;
                add("shader-inputs", std::format("{}:{}", file, line),
                    std::format("vertex inputs at TEXCOORD {}]: declare each place from 0 in order, unread ones too (Slang numbers them as declared, so one after a gap "
                                "reads the place before it)", list));
            }
        }
    }

    done("shader-inputs");
    // status (D-202): at most 200 lines of at most 600 characters; a task done (RC…, a node, the implementation plan's
    // A1…H4, or the 0.1.0 plan's groups: QA0, FE1, UI3…) names its evidence.
    if (const auto status = mcpplibs::os::fs::read(root / ".agents/docs/STATUS.md")) {
        constexpr std::string_view where = ".agents/docs/STATUS.md";
        std::vector<std::string> lines;
        for (auto part : std::views::split(std::string_view(*status), '\n')) lines.emplace_back(part.begin(), part.end());
        if (!lines.empty() && lines.back().empty()) lines.pop_back();
        if (lines.size() > 200)
            add("status", std::string(where), std::format("{} lines; at most 200 (finished stages and closed rows go to the archive)", lines.size()));
        static const std::regex task(R"(^\| (RC\d+(?:\.\d+[a-z]?)?|N\d[a-z]?|[A-H]\d+[a-z]?|(?:QA|FE|UI|ST|CF|AG|EN|RL|RM)\d+)\b[^|]*\| *([^|]*?) *\| *([^|]*?) *\|$)");
        static const std::regex evidence(R"(`[^`]+`|\b[0-9a-f]{8,40}\b|\brun \d{8,}|\bthis file\b|\bAGENTS\b)");
        for (std::size_t number = 1; number <= lines.size(); ++number) {
            const std::string& line = lines[number - 1];
            // characters, as the script counts them: code points
            const auto length = std::ranges::count_if(line, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
            if (length > 600)
                add("status", std::format("{}:{}", where, number), std::format("{} characters; a line holds at most 600 (the details go in the commit body)", length));
            std::smatch found;
            if (std::regex_match(line, found, task) && mlibs::ascii::lower(found[2].str()) == "done" && !std::regex_search(found[3].str(), evidence))
                add("status", std::format("{}:{}", where, number), std::format("{} is done without evidence: name a commit, a run, a case or a benchmark", found[1].str()));
        }
    }

    done("status");
    // maturity (D-189, D-199): every package's label; a library depends by default only at its label or above.
    {
        const std::map<std::string, int> rank{{"stable", 2}, {"preview", 1}, {"experimental", 0}};
        std::map<std::string, std::string> label_of;  // the members' and the packages beside the tree they reach
        for (const auto* group : {&workspace.members, &workspace.externals})
            for (const auto& member : *group)
                if (member.data)
                    if (const auto* metadata = openmui_metadata(*member.data); metadata && metadata->get("maturity"))
                        label_of[member.path] = metadata->get("maturity")->value_or(std::string{});
        static const std::regex section(R"((^|\n)#+ .*\bExperimental\b)");
        for (const auto& member : workspace.members) {
            if (!member.data || member.path == "spec") continue;
            const auto label = label_of.find(member.path);
            if (label == label_of.end() || !rank.contains(label->second)) {
                add("maturity", member.path + "/mcpp.toml", "[package.metadata.openmui] maturity is stable, preview or experimental (release plan §2.1)");
                continue;
            }
            // Its path in its repository: where a library lies there (modules/, tools/), and how far up its project's README is.
            const Place at = workspace.place(member.path);
            const std::string own = at.repository ? at.path : member.path;
            if (label->second == "experimental") {
                bool said = false;
                // Up to its repository's root (or to the project's directory, in a tree that holds several).
                const std::string top = at.repository && !at.repository->identity.empty() ? parent_of(at.repository->identity) : std::string(".");
                std::string directory = member.path;
                while (!said) {
                    const std::string text = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(directory) / "README.md").value_or("");
                    if (std::smatch found; std::regex_search(text, found, section)) {
                        // The section itself, to the next heading: each of the four said there (D-199).
                        const std::size_t begin = static_cast<std::size_t>(found.position(0) + found.length(0));
                        const std::string_view body = std::string_view(text).substr(begin, text.find("\n#", begin) - begin);
                        said = std::ranges::all_of(std::array<std::string_view, 4>{"**Target**", "**Gap**", "**Limits**", "**Graduation"},
                                                   [&](std::string_view part) { return body.contains(part); });
                        break;
                    }
                    if (directory == "." || directory == top) break;
                    directory = parent_of(directory);
                }
                if (!said)
                    add("maturity", member.path,
                        "experimental: its README or its project's has an Experimental section with its Target, the Gap, its Limits and what Graduates it (D-199)");
            }
            if (!(own.starts_with("modules/") || own.starts_with("tools/") || own.starts_with("src/") || own.starts_with("mcpp/") || own.starts_with("components/")))
                continue;
            std::vector<const toml::table*> tables{table_at(&*member.data, "dependencies")};
            if (const auto* targets = table_at(&*member.data, "target"))
                for (const auto& [_, target] : *targets) tables.push_back(table_at(target.as_table(), "dependencies"));
            for (const auto& feature : features_on(*member.data, {}, true)) tables.push_back(table_at(table_at(&*member.data, "feature-deps"), feature));
            std::set<std::string> lower_parts, used;
            if (const auto* metadata = openmui_metadata(*member.data); metadata && metadata->get("lower"))
                if (const auto* list = metadata->get("lower")->as_array())
                    for (const auto& item : *list)
                        if (auto one = item.value<std::string>()) lower_parts.insert(*one);
            for (const auto* table : tables) {
                if (!table) continue;
                for (const auto& [dependency, node] : flatten(*table)) {
                    const auto* spec = node->as_table();
                    const auto at = spec ? dependency_at(workspace, member.path, dependency, *spec) : std::nullopt;
                    if (!at) continue;
                    const std::string& target = *at;
                    const auto theirs = label_of.find(target);
                    if (theirs == label_of.end() || !rank.contains(theirs->second) || rank.at(theirs->second) >= rank.at(label->second)) continue;
                    const Member* other = workspace.find(target);
                    const std::string name = other && other->data ? package_name(*other->data) : target;
                    if (lower_parts.contains(name)) {
                        used.insert(name);
                        continue;
                    }
                    add("maturity", member.path + "/mcpp.toml",
                        std::format("{} depends on {} ({}); raise it, drop it, or name it in `lower` and mark it in the README", label->second, name, theirs->second));
                }
            }
            for (const auto& name : lower_parts)
                if (!used.contains(name))
                    add("maturity", member.path + "/mcpp.toml", std::format("`lower` names {}, which it does not use or which is not below {}", name, label->second));
        }
    }

    done("maturity");
    // compose (D-238–D-243): what a manifest says of slots and providers (`[package.metadata.openmui.compose]`:
    // `slots`, the ids this package owns; `provides`, the slots it has a provider of; `root = true`, a program's
    // root that chooses providers) holds together. A slot has one owner, is named after it, and its id is in the
    // owner's sources (the `Slot` constant); a provider names a declared slot; only a root — a product, or a
    // package that says so — depends on a provider's package outside its tests; and a manifest does not choose
    // one set of sources by a feature and by a target's exclusion at once (red 136).
    {
        const auto strings_of = [](const toml::table* table, std::string_view key) {
            std::vector<std::string> out;
            if (const auto* list = table && table->get(key) ? table->get(key)->as_array() : nullptr)
                for (const auto& item : *list)
                    if (auto one = item.value<std::string>()) out.push_back(*one);
            return out;
        };
        std::map<std::string, std::string> owner_of;          // a slot → the member that declares it
        std::set<std::string>              providers;         // members that provide
        std::set<std::string>              roots;             // members that say `root = true`
        std::set<std::string>              installable;       // packages that say `provides`, by name
        // The packages beside the tree first (their own repository checks them): the slots they own and what they provide.
        for (const auto& external : workspace.externals) {
            if (!external.data) continue;
            const auto* compose = table_at(openmui_metadata(*external.data), "compose");
            for (const std::string& slot : strings_of(compose, "slots")) owner_of.emplace(slot, external.path);
            const std::vector<std::string> own = strings_of(compose, "slots");
            if (std::ranges::any_of(strings_of(compose, "provides"), [&](const std::string& slot) { return !std::ranges::contains(own, slot); }))
                providers.insert(external.path);
            if (!strings_of(compose, "provides").empty()) installable.insert(package_name(*external.data));
            if (compose && compose->get("root") && compose->get("root")->value_or(false)) roots.insert(external.path);
        }
        for (const auto& member : workspace.members) {
            if (!member.data) continue;
            const auto* compose = table_at(openmui_metadata(*member.data), "compose");
            const std::string name = package_name(*member.data);
            for (const std::string& slot : strings_of(compose, "slots")) {
                if (const auto [found, fresh] = owner_of.emplace(slot, member.path); !fresh) {
                    add("compose", member.path + "/mcpp.toml", std::format("declares the slot {}, which {} owns: a slot has one owner", slot, found->second));
                    continue;
                }
                if (!slot.starts_with(name + "."))
                    add("compose", member.path + "/mcpp.toml", std::format("the slot {} is not named after its owner ({}.<name>)", slot, name));
                bool in_sources = false;
                std::error_code error;
                for (fs::recursive_directory_iterator file(root / mcpplibs::os::fs::from_utf8(member.path) / "src", error), end; !error && file != end && !in_sources; file.increment(error))
                    if (file->is_regular_file(error) && (file->path().extension() == ".cppm" || file->path().extension() == ".cpp"))
                        in_sources = mcpplibs::os::fs::read(file->path()).value_or("").contains("\"" + slot + "\"");
                if (!in_sources)
                    add("compose", member.path + "/mcpp.toml", std::format("declares the slot {}, and no source of it has that id (its `mlibs::compose::Slot`)", slot));
            }
            // A provider's package: one that provides at a slot another package owns. An owner that provides at its
            // own slot (no dependency to keep apart) is depended on as any owner is; only a root calls its install.
            const std::vector<std::string> own = strings_of(compose, "slots");
            if (std::ranges::any_of(strings_of(compose, "provides"), [&](const std::string& slot) { return !std::ranges::contains(own, slot); }))
                providers.insert(member.path);
            if (!strings_of(compose, "provides").empty()) installable.insert(name);
            if (compose && compose->get("root") && compose->get("root")->value_or(false)) roots.insert(member.path);
        }
        for (const auto& member : workspace.members) {
            if (!member.data) continue;
            const auto* metadata = openmui_metadata(*member.data);
            const auto* compose = table_at(metadata, "compose");
            for (const std::string& slot : strings_of(compose, "provides"))
                if (!owner_of.contains(slot))
                    add("compose", member.path + "/mcpp.toml", std::format("provides {}, a slot no package declares (`slots` of its owner's manifest)", slot));
            const std::string separate = metadata && metadata->get("separate") ? metadata->get("separate")->value_or(std::string{}) : std::string{};
            const bool is_root = separate.starts_with("product") || (compose && compose->get("root") && compose->get("root")->value_or(false));
            std::vector<const toml::table*> tables{table_at(&*member.data, "dependencies")};
            if (const auto* targets = table_at(&*member.data, "target"))
                for (const auto& [_, target] : *targets) tables.push_back(table_at(target.as_table(), "dependencies"));
            if (const auto* by_feature = table_at(&*member.data, "feature-deps"))
                for (const auto& [_, feature] : *by_feature) tables.push_back(feature.as_table());
            // A library is a member under modules/ (in its repository) that is not a product: a world is an application's
            // to choose, and features merge over the whole graph — a library depending on a root would bring its default
            // world back.
            const Place at = workspace.place(member.path);
            const std::string_view own = at.repository ? std::string_view(at.path) : std::string_view(member.path);
            const bool is_library = (own.starts_with("modules/") || own.starts_with("components/")) && !separate.starts_with("product");
            std::set<std::string> depended;  // the packages it depends on outside its tests, by name
            for (const auto* table : tables) {
                if (!table) continue;
                for (const auto& [dependency, node] : flatten(*table)) {
                    const auto* spec = node->as_table();
                    const auto at = spec ? dependency_at(workspace, member.path, dependency, *spec) : std::nullopt;
                    if (!at) continue;
                    const std::string& target = *at;
                    const Member* other = workspace.find(target);
                    const std::string name = other && other->data ? package_name(*other->data) : target;
                    depended.insert(name);
                    if (providers.contains(target) && !is_root)
                        add("compose", member.path + "/mcpp.toml",
                            std::format("depends on {}, a provider: only a program's root chooses providers — depend on the slot's owner, or say "
                                        "`[package.metadata.openmui.compose] root = true`",
                                        name));
                    if (roots.contains(target) && is_library && !roots.contains(member.path))
                        add("compose", member.path + "/mcpp.toml",
                            std::format("a library depends on {}, a composition root: its world is an application's to choose (features merge "
                                        "over the graph, and this would bring the default world back)",
                                        name));
                }
            }
            // The tiers a root offers (compose design §13.1): its worlds are a chain that only adds, so no world may
            // imply, however far down, a reduction — a feature that takes away (a third-party library's inner switch,
            // forwarded): it would pass up the chain to the default. `worlds` and `reductions` name features it has.
            if (roots.contains(member.path)) {
                const auto* features = table_at(&*member.data, "features");
                const std::vector<std::string> worlds = strings_of(compose, "worlds"), reductions = strings_of(compose, "reductions");
                for (const std::string& name : worlds)
                    if (!features || !features->get(name)) add("compose", member.path + "/mcpp.toml", std::format("`worlds` names `{}`, which [features] does not have", name));
                for (const std::string& name : reductions)
                    if (!features || !features->get(name)) add("compose", member.path + "/mcpp.toml", std::format("`reductions` names `{}`, which [features] does not have", name));
                for (const std::string& world : worlds) {
                    std::set<std::string> seen;
                    std::vector<std::string> open{world};
                    while (!open.empty() && features) {
                        const std::string feature = std::move(open.back());
                        open.pop_back();
                        if (!seen.insert(feature).second) continue;
                        if (std::ranges::contains(reductions, feature))
                            add("compose", member.path + "/mcpp.toml",
                                std::format("the world `{}` implies `{}`, a reduction: reductions take away and stay out of the worlds' chain "
                                            "(an application names them, or a feature no world implies)",
                                            world, feature));
                        const auto* one = features->get(feature) ? features->get(feature)->as_table() : nullptr;
                        for (const std::string& implied : strings_of(one, "implies")) open.push_back(implied);
                    }
                }
            }
            // What a root's manifest says it installs (`installs`: a provider's package → its feature and targets; a
            // build's report reads it) is what its build program's rows say, and names features the manifest has.
            if (const auto* rows = table_at(compose, "installs")) {
                const std::string program = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(member.path) / "build.mcpp").value_or("");
                for (const auto& [key, row] : *rows) {
                    const std::string name(key.str());
                    const std::string feature = row.as_table() && row.as_table()->get("feature") ? row.as_table()->get("feature")->value_or(std::string{}) : std::string{};
                    if (feature.empty() || !program.contains("\"" + name + "\"") || !program.contains("\"" + feature + "\""))
                        add("compose", member.path + "/mcpp.toml", std::format("`installs` lists {} by feature `{}`, and build.mcpp has no such row", name, feature));
                    else if (const auto* features = table_at(&*member.data, "features"); !features || !features->get(feature))
                        add("compose", member.path + "/mcpp.toml", std::format("`installs` names the feature `{}`, which [features] does not have", feature));
                }
            }
            // A root's build program names the providers its unit installs (mlibs.build.compose: `.package = "…"`): each
            // is a package this manifest depends on that says `provides`.
            if (roots.contains(member.path)) {
                static const std::regex named(R"(\.package\s*=\s*"([^"]+)\")");
                const std::string program = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(member.path) / "build.mcpp").value_or("");
                for (std::sregex_iterator found(program.begin(), program.end(), named), end; found != end; ++found) {
                    const std::string name = (*found)[1].str();
                    const bool provides = installable.contains(name);
                    if (const auto* rows = table_at(compose, "installs"); !rows || !rows->get(name))
                        add("compose", member.path + "/build.mcpp",
                            std::format("installs {}, which the manifest's `[package.metadata.openmui.compose.installs]` does not list (a build's "
                                        "report reads it)",
                                        name));
                    if (!depended.contains(name) && name != package_name(*member.data))
                        add("compose", member.path + "/build.mcpp", std::format("installs {}, which the manifest does not depend on", name));
                    else if (!provides)
                        add("compose", member.path + "/build.mcpp",
                            std::format("installs {}, whose manifest says no `provides` ([package.metadata.openmui.compose])", name));
                }
            }
            bool feature_sources = false, target_exclusion = false;
            if (const auto* features = table_at(&*member.data, "features"))
                for (const auto& [_, feature] : *features)
                    feature_sources = feature_sources || (feature.as_table() && feature.as_table()->get("sources"));
            if (const auto* targets = table_at(&*member.data, "target"))
                for (const auto& [_, target] : *targets)
                    for (const std::string& source : strings_of(table_at(target.as_table(), "build"), "sources"))
                        target_exclusion = target_exclusion || source.starts_with("!");
            if (feature_sources && target_exclusion)
                add("compose", member.path + "/mcpp.toml",
                    "chooses sources by a feature and by a target's exclusion (`!`): what a program carries, and which implementation a "
                    "platform has, are chosen in different packages (a provider's package holds the platform's choice)");
        }
    }

    done("compose");
    // packages (D-194 as revised 2026-11-17, plan §4.2): every member says why it is a package of its own,
    // `separate = "<reason>: <one sentence>"`. The plan's five isolations — platform, build-stage, suite (a CTS
    // more than one package runs), closure (one lint `closure` proves apart), dependency (a heavy dependency or a
    // licence kept from the others) — and D-99's two: library (a library reused on its own: two members or more
    // use it) and product (a program or a work: a program target, or an example, showcase, test or the site).
    // A suite counts its own tests among its runners.
    {
        static const std::set<std::string, std::less<>> reasons{"platform", "build-stage", "suite", "closure", "dependency", "library", "product"};
        std::map<std::string, std::set<std::string>> used_by;
        for (const auto& member : workspace.members) {
            if (!member.data) continue;
            std::vector<const toml::table*> tables{table_at(&*member.data, "dependencies"), table_at(&*member.data, "dev-dependencies"),
                                                   table_at(&*member.data, "build-dependencies")};
            if (const auto* targets = table_at(&*member.data, "target"))
                for (const auto& [_, target] : *targets)
                    for (const auto kind : {"dependencies", "dev-dependencies"}) tables.push_back(table_at(target.as_table(), kind));
            if (const auto* features = table_at(&*member.data, "feature-deps"))
                for (const auto& [_, feature] : *features) tables.push_back(feature.as_table());
            for (const auto* table : tables) {
                if (!table) continue;
                for (const auto& [dependency, node] : flatten(*table)) {
                    const auto* spec = node->as_table();
                    const auto at = spec ? dependency_at(workspace, member.path, dependency, *spec) : std::nullopt;
                    if (!at) continue;
                    const std::string& target = *at;
                    if (target != member.path) used_by[target].insert(member.path);
                }
            }
        }
        for (const auto& member : workspace.members) {
            if (!member.data || member.path == "spec") continue;  // the standard's own repository, a submodule
            const auto* metadata = openmui_metadata(*member.data);
            const std::string said = metadata && metadata->get("separate") ? metadata->get("separate")->value_or(std::string{}) : std::string{};
            const std::string where = member.path + "/mcpp.toml";
            const auto colon = said.find(':');
            const std::string reason = said.substr(0, colon == std::string::npos ? said.size() : colon);
            if (said.empty() || colon == std::string::npos || !reasons.contains(reason) || said.find_first_not_of(' ', colon + 1) == std::string::npos) {
                add("packages", where,
                    "[package.metadata.openmui] separate = \"<reason>: <why>\", the reason platform, build-stage, suite, closure, dependency, library "
                    "or product (plan §4.2); a package with none is merged into its owner or its one consumer");
                continue;
            }
            auto users = used_by.contains(member.path) ? used_by.at(member.path).size() : std::size_t{0};
            // A suite's own tests that run it (against a reference, or on another backend) are a runner too.
            std::error_code missing;
            if (reason == "suite" && std::filesystem::is_directory(root / mcpplibs::os::fs::from_utf8(member.path) / "tests", missing)) ++users;
            // Its users are counted where every repository's packages are (the system's tree): a repository of its own sees its own alone.
            if ((reason == "library" || reason == "suite") && users < 2 && workspace.own.empty())
                add("packages", where,
                    std::format("separate says {}, but {} member(s) use it: a {} stands apart when two or more do; merge it into its consumer "
                                "or say the isolation it keeps",
                                reason, users, reason));
            if (reason == "product") {
                // A work by where it lies, in this tree or in its repository (omui's gallery, the showcase's works and benchmarks).
                const Place at = workspace.place(member.path);
                const auto work = [](std::string_view path) {
                    return path.starts_with("examples/") || path.starts_with("showcase/") || path.starts_with("tests/") || path.starts_with("gallery/") ||
                           path.starts_with("works/") || path == "bench" || path.starts_with("bench/") || path == "site";
                };
                bool program = work(member.path) || (at.repository && work(at.path));
                if (const auto* targets = table_at(&*member.data, "targets"))
                    for (const auto& [_, target] : *targets)
                        if (const auto* one = target.as_table())
                            if (const auto kind = one->get("kind") ? one->get("kind")->value_or(std::string{}) : std::string{};
                                kind == "bin" || kind == "app" || kind == "entry")
                                program = true;
                if (!program) add("packages", where, "separate says product, but it has no program and is no example, showcase, test or site");
            }
        }
    }

    done("packages");
    // platform-table (D-201): each cell real, software, unverified or unsupported, with what it rests on or lacks.
    if (const auto table_text = mcpplibs::os::fs::read(root / "docs/release.platforms.xdef.json")) {
        constexpr std::string_view where = "docs/release.platforms.xdef.json";
        const auto table = mlibs::json::Document::parse(*table_text, std::string(where));
        if (!table) {
            add("platform-table", std::string(where), std::format("not JSON: {}", table.error().message));
        } else {
            std::set<std::string> ids;
            for (const auto& platform : table->root()["platforms"].items())
                if (auto id = platform["id"].text()) ids.insert(*id);
            for (const auto& capability : table->root()["capability"].items()) {
                const std::string name = capability["id"].text().value_or(capability["name"].text().value_or("?"));
                const auto label = capability["label"].text();
                if (!label || (*label != "stable" && *label != "preview" && *label != "experimental"))
                    add("platform-table", std::string(where), std::format("{}: label is stable, preview or experimental", name));
                for (const auto& [platform, cell] : capability["cells"].members()) {
                    const std::string at = std::format("{} on {}", name, platform);
                    if (!ids.contains(platform)) add("platform-table", std::string(where), std::format("{}: no such platform", at));
                    const std::string status = cell["status"].text().value_or("");
                    const auto empty = [](const mlibs::json::Node& node) {
                        return !node || node.is_null() || node.text() == std::string{} || node.boolean() == false || ((node.is_array() || node.is_object()) && node.size() == 0);
                    };
                    if (status != "real" && status != "software" && status != "unverified" && status != "unsupported")
                        add("platform-table", std::string(where), std::format("{}: status is real, software, unverified or unsupported", at));
                    else if ((status == "real" || status == "software") && empty(cell["evidence"]))
                        add("platform-table", std::string(where), std::format("{}: {} says what it rests on (`evidence`)", at, status));
                    else if (status == "unverified" && empty(cell["needs"]))
                        add("platform-table", std::string(where), std::format("{}: unverified says what is missing (`needs`)", at));
                }
            }
        }
    }

    done("platform-table");
    // tooling (plan §4.5): an engine or library does not import a toolkit (a member whose kind is "tool"); tools sit
    // on top, and what more than one of them needs goes down into a library.
    {
        const auto kind_of = [](const Member& member) -> std::string {
            if (!member.data) return {};
            const auto* metadata = openmui_metadata(*member.data);
            return metadata && metadata->get("kind") ? metadata->get("kind")->value_or(std::string{}) : std::string{};
        };
        std::set<std::string> tools;
        for (const auto& member : workspace.members)
            if (kind_of(member) == "tool") tools.insert(member.path);
        for (const auto& member : workspace.members) {
            if (!member.data) continue;
            const std::string kind = kind_of(member);
            if (kind == "tool" || kind == "rules" || kind == "app" || kind == "showcase" || kind == "example" || member.path.starts_with("tools/") || member.path.starts_with("showcase/") ||
                member.path.starts_with("examples/") || member.path.starts_with("site"))
                continue;  // only a library or an engine is held (build plugins, kind "rules", are the toolchain)
            for (const std::string_view section : {"dependencies", "dev-dependencies"}) {
                const auto* table = table_at(&*member.data, section);
                if (!table) continue;
                for (const auto& [name, node] : flatten(*table)) {
                    const auto* entry = node->as_table();
                    const auto at = entry ? dependency_at(workspace, member.path, name, *entry) : std::nullopt;
                    if (!at) continue;
                    const std::string& target = *at;
                    if (tools.contains(target))
                        add("tooling", member.path + "/mcpp.toml",
                            std::format("[{}] {} is a toolkit ({}): a library or engine does not import a tool; what both need belongs in a library below", section, name, target));
                }
            }
        }
    }

    done("tooling");
    // splittable (plan §4.5, D-55): a project names nothing of the repository's own tools/ — no manifest, source or
    // document of it reaches there by a relative path — so it can leave as a repository of its own. A tool that lands
    // in a repository of the split (system.repos.xdef.ts: mlibs' tools/devtools) is that repository's, reached as any of
    // its packages is (lint repo-dag holds the edge); what lands in the table's own repository, or nowhere, is not.
    {
        constexpr std::array texts{".md", ".toml", ".cpp", ".cppm", ".ts", ".json", ".mcpp", ".slang"};
        static const std::regex climbing(R"(((?:\.\./)+)tools(/[A-Za-z0-9_./-]*)?)");
        const auto table = repos::read(root);
        const auto system = table && *table ? (**table).place(repos::table_file) : std::nullopt;
        const auto of_a_repository = [&](std::string_view path) {
            const auto landed = table && *table ? (**table).place(path) : std::nullopt;
            return landed && (!system || landed->repository != system->repository);
        };
        for (const auto& file : files) {
            if (!file.starts_with("modules/projects/") || !std::ranges::contains(texts, extension(file))) continue;
            const std::string text = text_of(file);
            if (!text.contains("../tools")) continue;  // what every match holds: no search where it is not
            for (std::sregex_iterator it(text.begin(), text.end(), climbing), end; it != end; ++it) {
                // Where the path lands, from the file's directory.
                std::vector<std::string> parts;
                for (const auto part : std::views::split(std::string_view(parent_of(file)), '/')) parts.emplace_back(part.begin(), part.end());
                const std::size_t ups = (*it)[1].length() / 3;
                if (ups != parts.size()) continue;  // lands somewhere other than the root
                if (of_a_repository(std::format("tools{}", (*it)[2].str()))) continue;
                const auto line = static_cast<std::size_t>(std::count(text.begin(), text.begin() + it->position(), '\n')) + 1;
                add("splittable", std::format("{}:{}", file, line),
                    std::format("`{}` reaches the repository's tools/: a project names only what it declares (say the tool by its command, without a path)", it->str()));
            }
        }
    }

    done("splittable");
    // scripts (D-206): a script is one its repository keeps (its identity's `lint.scripts`, a glob of its own paths),
    // of one of the kinds, each with its reason; one still being moved into C++ names the checkpoint that removes it
    // (`until`), and an entry naming nothing is stale. The kinds:
    //   platform-glue       what a platform requires in its own language (the browser host's JavaScript and its tests
    //                       under node, a workflow's one line calling a tool)
    //   competitor-runtime  a competitor's own runtime in a comparison, pinned and driven by C++
    //   client-sdk          a client library for another language, and its worked examples
    //   reference           an independent reference implementation, deliberately in another language than the code it checks
    //   script-module       what an owner's module gives the scripts that import it ("hanim", D-426), named in its manifest
    //   application         application code in omui's own languages (TS/JS, D-138): not a tool
    {
        constexpr std::array suffixes{".py", ".sh", ".bash", ".mjs", ".cjs", ".js", ".ps1", ".rb", ".pl", ".lua"};
        constexpr std::array kinds{"platform-glue", "competitor-runtime", "client-sdk", "reference", "script-module", "application"};
        struct Entry {
            const RepositoryData* repository;
            const RepositoryData::Script* script;
            bool used = false;
        };
        std::vector<Entry> entries;
        for (const RepositoryData* data : workspace.checked())
            for (const auto& script : data->scripts) {
                if (script.until.empty() && (!std::ranges::contains(kinds, std::string_view(script.kind)) || script.why.empty()))
                    add("scripts", data->identity,
                        std::format("{}: an entry names one of the kinds (platform-glue, competitor-runtime, client-sdk, reference, script-module, application) "
                                    "and says why, or the checkpoint that moves it into C++ (`until`)",
                                    script.pattern));
                entries.push_back({data, &script});
            }
        for (const auto& file : files) {
            if (file.starts_with("spec/") || !std::ranges::contains(suffixes, extension(file))) continue;
            const Place at = workspace.place(file);
            bool kept = false;
            for (auto& entry : entries)
                if (entry.repository == at.repository && glob_match(entry.script->pattern, at.path)) kept = entry.used = true;
            if (!kept)
                add("scripts", file,
                    "a script: tools are C++ under mcpp (a repository's devtools or the project's toolkit), or its repository's identity keeps it "
                    "(`lint.scripts`) with its kind and reason (D-206)");
        }
        for (const auto& entry : entries)
            if (!entry.used) add("scripts", entry.repository->identity, std::format("{} names no script: remove the entry", entry.script->pattern));
    }

    done("scripts");
    // claims (release plan §6.4, D-193): a public document's ratio against another project (N×, N times, N 倍 beside
    // a comparison) carries `claim:<id>`; every mark is a claim of the ledger; every claim is marked where it says it,
    // and its evidence exists — a test by its name, a benchmark by its name in a budget, a lead ledger row by its metric.
    // The lead pages (docs/<language>/lead.md) are the lead ledger's own, checked by `lead`.
    {
        constexpr std::string_view where = "docs/release.claims.xdef.json";
        static const std::regex ratio(R"((\d(\.\d+)?×(?!\s?\d))|(\d+(\.\d+)?\s?倍)|(\d+(\.\d+)? times (faster|slower|smaller|larger|nearer|fewer|less|more)))");
        static const std::regex compared(R"(\bthan\b|\bagainst\b|\bbeside\b|\bvs\.?\b|\bversus\b|\bleads?\b|\bahead\b|\bbehind\b|\bpar\b|level with|领先|持平|落后|比)");
        static const std::regex mark(R"(claim:([a-z0-9][a-z0-9.-]*))");
        const auto is_public = [](std::string_view file) {
            if (!file.ends_with(".md") || file.contains("/target/") || file.contains("node_modules/")) return false;
            if (file.starts_with("docs/")) return !file.ends_with("/lead.md");
            return file == "README.md" || (file.starts_with("modules/projects/") && file.ends_with("/README.md")) ||
                   (file.starts_with("showcase/") && file.ends_with("/README.md")) || (file.starts_with("examples/") && file.ends_with("/README.md"));
        };
        std::map<std::string, std::string> claimed;  // id → where it is said
        // The ledger is the system's (the system's tree keeps it): a repository of its own still marks each ratio, and the system's tree checks the marks.
        const auto ledger_text = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(where));
        const bool ledger_here = ledger_text.has_value() || workspace.own.empty();
        const auto ledger = mlibs::json::Document::parse(ledger_text.value_or("{}"), std::string(where));
        if (!ledger) {
            add("claims", std::string(where), std::format("not JSON: {}", ledger.error().message));
        } else {
            const std::string lead_rows = text_of(".agents/docs/evaluation/lead.ledger.xdef.jsonl");
            std::string budgets;
            for (const auto& file : files)
                if (file.starts_with("tests/bench/") && file.ends_with(".json")) budgets += text_of(file);
            std::string tests;
            for (const auto& file : files)
                if (file.contains("/tests/") && file.ends_with(".cpp")) tests += text_of(file);
            constexpr std::array kinds{"speed", "quality", "size", "feature", "experience"};
            for (const auto& claim : ledger->root()["claims"].items()) {
                const std::string id = claim["id"].text().value_or("");
                const std::string said = claim["where"].text().value_or("");
                if (id.empty() || claimed.contains(id)) {
                    add("claims", std::string(where), std::format("`{}`: a claim has an id of its own", id));
                    continue;
                }
                claimed[id] = said;
                const auto kind = claim["kind"].text().value_or("");
                if (claim["says"].text().value_or("").empty() || !std::ranges::contains(kinds, kind) || claim["date"].text().value_or("").empty() ||
                    claim["hardware"].text().value_or("").empty())
                    add("claims", std::string(where), std::format("{}: a claim says what it claims, its kind (speed, quality, size, feature, experience), its date and the hardware", id));
                if (!text_of(said).contains(std::format("claim:{}", id)))
                    add("claims", std::string(where), std::format("{}: {} does not carry `claim:{}` where it says it", id, said.empty() ? std::string("(no place)") : said, id));
                std::size_t evidence = 0;
                for (const auto& one : claim["evidence"].items()) {
                    ++evidence;
                    if (const auto metric = one["ledger"].text()) {
                        if (!lead_rows.contains(std::format("\"metric\":\"{}\"", *metric)))
                            add("claims", std::string(where), std::format("{}: no row of the lead ledger measures `{}`", id, *metric));
                    } else if (const auto test = one["test"].text()) {
                        if (!tests.contains(std::format("\"{}\"_test", *test))) add("claims", std::string(where), std::format("{}: no test is named \"{}\"", id, *test));
                    } else if (const auto bench = one["bench"].text()) {
                        if (!budgets.contains(std::format("\"name\": \"{}\"", *bench)) && !budgets.contains(std::format("\"name\":\"{}\"", *bench)))
                            add("claims", std::string(where), std::format("{}: no benchmark budget names `{}`", id, *bench));
                    } else {
                        add("claims", std::string(where), std::format("{}: evidence is a test, a bench or a ledger row", id));
                    }
                }
                if (!evidence) add("claims", std::string(where), std::format("{}: a claim without evidence", id));
            }
        }
        for (const auto& file : files) {
            if (!is_public(file)) continue;
            std::size_t number = 0;
            for (const auto part : std::views::split(std::string_view(text_of(file)), '\n')) {
                ++number;
                const std::string line(part.begin(), part.end());
                if (line.contains("claim:"))
                    for (auto at = std::sregex_iterator(line.begin(), line.end(), mark); at != std::sregex_iterator(); ++at)
                        if (ledger_here && !claimed.contains((*at)[1].str()))
                            add("claims", std::format("{}:{}", file, number), std::format("`claim:{}` is no claim of {}", (*at)[1].str(), where));
                // A ratio is written 3.5× (a spaced × multiplies: 64 × 50); a signed one (−5×) is a speed, not a comparison.
                // Searched only where one of its literal parts is.
                if (!line.contains("×") && !line.contains("倍") && !line.contains(" times ")) continue;
                const bool any_ratio = std::ranges::any_of(std::ranges::subrange(std::sregex_iterator(line.begin(), line.end(), ratio), std::sregex_iterator()),
                                                           [&](const std::smatch& found) {
                                                               const std::string_view before = std::string_view(line).substr(0, found.position());
                                                               return !before.ends_with("−") && !before.ends_with("-");
                                                           });
                if (any_ratio && std::regex_search(line, compared) && !line.contains("claim:"))
                    add("claims", std::format("{}:{}", file, number),
                        std::format("a ratio against another project with no `claim:<id>`: register it in {} with its evidence (D-193)", where));
            }
        }
    }
    done("claims");
    return problems;
}

std::vector<std::pair<std::string, std::string>> repository_owed(const Workspace& workspace) {
    // What existed before the agent-surface rule and still owes its surface, with what brings it (each repository's
    // identity, `lint.owed`); a package listed may not also declare, so the lists only shrink.
    std::vector<std::pair<std::string, std::string>> out;
    for (const RepositoryData* data : workspace.checked())
        for (const auto& [path, why] : data->owed) out.emplace_back(workspace.here(data->name, path).value_or(std::format("{}:{}", data->name, path)), why);
    return out;
}

}  // namespace mlibs::devtools::lint
