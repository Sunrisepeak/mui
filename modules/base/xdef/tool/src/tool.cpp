// mlibs.xdef.tool: the registry's use, snapshots, the checker and the migration (the manifests are read in native/).
module mlibs.xdef.tool;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.project;
import mlibs.ts;
import mlibs.xdef;
import mlibs.ascii;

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
        const auto text = mcpplibs::os::fs::read(here / "mcpp.toml");
        if (text && (text->starts_with("[workspace]") || text->contains("\n[workspace]"))) return here;
        if (here == here.parent_path()) break;
    }
    return std::nullopt;
}

std::expected<std::string, mlibs::ts::TsFailure> snapshot(const std::filesystem::path& file, const Registry& registry) {
    auto data = mlibs::ts::evaluate(file, {.modules = registry.modules()});
    if (!data) return std::unexpected(std::move(data.error()));
    return data->snapshot();
}

std::filesystem::path base_of(const std::filesystem::path& file) {
    const std::filesystem::path in = file.parent_path().lexically_normal();
    std::error_code error;
    if (in.filename() != "data" || !std::filesystem::is_regular_file(in / ".." / "mcpp.toml", error)) return file.parent_path();
    return in.has_parent_path() ? in.parent_path() : std::filesystem::path(".");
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
        return Content{{.kind = {}, .json = std::move(*text), .format = {}}, base_of(address.file)};
    }
    auto modules = modules_for(address.file, built_in);
    if (!modules) return std::unexpected(modules.error());
    // A data module's paths start where its snapshot's beside it do.
    const auto base = parse_name(name) ? base_of(address.file) : project_of(address.file);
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

std::expected<mlibs::ts::Contents, std::string> Made::contents(const std::map<std::filesystem::path, std::string>& texts, bool calls) const {
    if (entries.empty()) return mlibs::ts::Contents{};
    auto read = mlibs::ts::contents(entries, {.root = root, .modules = modules, .texts = texts, .calls = calls});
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

std::expected<std::string, std::string> text_in(const std::filesystem::path& file, const std::map<std::filesystem::path, std::string>& texts) {
    if (const auto held = texts.find(file); held != texts.end()) return held->second;
    auto read = mcpplibs::os::fs::read(file);
    if (!read) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::generic_utf8(file), read.error().message()));
    return std::move(*read);
}

// What is written at a place, and whether that is a value with nothing in it for code to give.
std::string_view written_at(std::string_view text, const mlibs::ts::source::Written& written) { return text.substr(written.place.begin, written.place.end - written.place.begin); }
bool plain(std::string_view source) { return mlibs::json::Document::parse(source, "value").has_value(); }

// The number a pointer's last token is (none: it names a member).
std::optional<std::size_t> index_of(std::string_view token) {
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    return token.empty() || error != std::errc{} || end != token.data() + token.size() ? std::nullopt : std::optional(value);
}

// One export's data with the literal that made each object and list of it, by pointer (none: none of the project's), and
// the calls each was made in, where the project was read with them.
struct Data {
    const mlibs::ts::Export* one = nullptr;
    mlibs::json::Document document;
    std::map<std::string, std::uint32_t, std::less<>> literals, calls;

    static std::expected<Data, std::string> read(const mlibs::ts::Export& one) {
        auto document = mlibs::json::Document::parse(one.data.json, one.address);
        if (!document) return std::unexpected(document.error().text());
        Data out{&one, std::move(*document), {}, {}};
        std::size_t next = 0;
        std::string at;
        const auto walk = [&](const auto& self, const mlibs::json::Node& node) -> void {
            if (!node.is_object() && !node.is_array()) return;
            if (!one.held.empty() && std::ranges::contains(one.held, at, &mlibs::ts::Held::pointer)) return;
            if (next >= one.made.size()) return;
            const std::size_t made = next++;
            if (one.made[made] > 0) out.literals.emplace(at, one.made[made]);
            if (made < one.called.size() && one.called[made] > 0) out.calls.emplace(at, one.called[made]);
            const std::size_t size = at.size();
            if (node.is_array()) {
                std::size_t index = 0;
                for (const mlibs::json::Node& item : node.items()) {
                    at += std::format("/{}", index++);
                    self(self, item);
                    at.resize(size);
                }
            } else {
                for (const auto& [key, member] : node.members()) {
                    at += '/';
                    at += escaped(key);
                    self(self, member);
                    at.resize(size);
                }
            }
        };
        walk(walk, out.document.root());
        return out;
    }
};

}  // namespace

struct Places::Impl {
    const Made& project;
    const mlibs::ts::Contents& read;
    std::map<std::filesystem::path, std::string> texts;
    std::map<std::string, Data, std::less<>> kept;  // by address
    // The project read once more with the calls everything was made in: only where a function made what is asked about.
    std::optional<mlibs::ts::Contents> told;
    std::map<std::string, Data, std::less<>> told_kept;

    // A value as its source has it: the export that writes it (a held value's own) and its pointer there.
    struct Site {
        const Data* data = nullptr;
        std::string at;
    };
    std::expected<Site, std::string> site(std::string_view address, std::string_view pointer) {
        const mlibs::ts::Export* one = export_at(read, address);
        if (!one) {
            std::string there;
            for (const auto& each : read.exports) there += (there.empty() ? "" : ", ") + each.address;
            return std::unexpected(std::format("the project has no `{}`; it has {}", address, there.empty() ? "no content made in code" : there));
        }
        std::string at(pointer);
        for (std::size_t hop = 0; hop < read.exports.size(); ++hop) {
            const auto held = std::ranges::find_if(one->held, [&](const mlibs::ts::Held& each) { return at.starts_with(each.pointer + "/"); });
            if (held == one->held.end()) break;
            at = at.substr(held->pointer.size());
            one = export_at(read, held->address);
        }
        if (!one->problem.empty()) return std::unexpected(std::format("{} is not data: {}", one->address, one->problem));
        if (at.empty() || at.front() != '/') return std::unexpected(std::string("the pointer names a value in what the export holds: /objects/0/fill"));
        auto data = kept.find(one->address);
        if (data == kept.end()) {
            auto made = Data::read(*one);
            if (!made) return std::unexpected(made.error());
            data = kept.emplace(one->address, std::move(*made)).first;
        }
        return Site{&data->second, std::move(at)};
    }
    // Where to look for it: from the nearest literal that holds it, or from its export. `list`: it is a list to change.
    std::expected<mlibs::ts::source::From, std::string> from(const Site& site, bool list = false) const {
        const std::string holder = list ? site.at : site.at.substr(0, site.at.rfind('/'));
        std::vector<mlibs::ts::source::Made> elements;
        if (const auto held = site.data->document.root().at(holder); held.is_array()) elements = made_of(*site.data, holder, held.size());
        for (std::string at = site.at;; at.resize(at.rfind('/'))) {
            if (const auto found = site.data->literals.find(at); found != site.data->literals.end()) {
                const mlibs::ts::Literal& literal = read.literals[found->second - 1];
                auto text = text_in(project.root / mcpplibs::os::fs::from_utf8(literal.file), texts);
                if (!text) return std::unexpected(text.error());
                return mlibs::ts::source::From{.module = {literal.file, std::move(*text)}, .exported = {}, .literal = literal.offset, .pointer = site.at.substr(at.size()), .elements = std::move(elements)};
            }
            if (at.empty()) break;
        }
        auto text = text_in(site.data->one->file, texts);
        if (!text) return std::unexpected(text.error());
        return mlibs::ts::source::From{.module = {mcpplibs::os::fs::generic_utf8(site.data->one->file.lexically_relative(project.root)), std::move(*text)},
                                       .exported = site.data->one->name, .literal = 0, .pointer = site.at, .elements = std::move(elements)};
    }
    // The project's modules as a value is followed through them: a specifier's file, inside the project alone.
    [[nodiscard]] mlibs::ts::source::Imports imports() const {
        return [this](std::string_view from, std::string_view specifier) -> std::optional<mlibs::ts::source::Module> {
            const auto file = mlibs::ts::imported_file(project.root / mcpplibs::os::fs::from_utf8(from), specifier);
            if (!file) return std::nullopt;
            const auto inside = file->lexically_relative(project.root);
            if (inside.empty() || *inside.begin() == "..") return std::nullopt;
            const auto text = text_in(*file, texts);
            return text ? std::optional(mlibs::ts::source::Module{mcpplibs::os::fs::generic_utf8(inside), *text}) : std::nullopt;
        };
    }
    // What made the object or list a value is in, where a function's literal did.
    struct Maker {
        std::string at;       // the pointer of what the literal made (none known: empty, and the rest too)
        bool shared = false;  // the same literal made another of the project's
        bool called = false;  // it was made in a call
        // Those of the calls it was made in that made no other of its export, the innermost first: what is changed there is
        // changed for it alone.
        std::vector<mlibs::ts::CalledAt> own;
    };
    // (`if_shared`: only where the literal made several is it asked in which calls.)
    Maker maker(const Site& site, bool if_shared = false) {
        Maker out;
        const auto& literals = site.data->literals;
        std::string at = site.at;
        do at.resize(at.rfind('/'));
        while (!at.empty() && !literals.contains(at));
        const auto literal = literals.find(at);
        if (literal == literals.end()) return out;
        out.at = at;
        std::size_t count = 0;
        for (const auto& one : read.exports) count += static_cast<std::size_t>(std::ranges::count(one.made, literal->second));
        out.shared = count > 1;
        if (if_shared && !out.shared) return out;
        if (!told) {
            auto with = project.contents(texts, true);
            told = with ? std::move(*with) : mlibs::ts::Contents{};
        }
        const std::string& address = site.data->one->address;
        auto data = told_kept.find(address);
        if (data == told_kept.end()) {
            const mlibs::ts::Export* one = export_at(*told, address);
            auto made = one ? Data::read(*one) : std::expected<Data, std::string>(std::unexpected(std::string()));
            if (!made) return out;
            data = told_kept.emplace(address, std::move(*made)).first;
        }
        const auto& calls = data->second.calls;
        const auto way = calls.find(at);
        if (way == calls.end()) return out;
        out.called = true;
        const auto same = [](const mlibs::ts::CalledAt& one, const mlibs::ts::CalledAt& other) {
            return one.at.line == other.at.line && one.at.column == other.at.column && one.at.file == other.at.file && one.function == other.function;
        };
        for (const mlibs::ts::CalledAt& call : told->calls.at(way->second - 1)) {
            const bool another = std::ranges::any_of(calls, [&](const auto& one) {
                if (one.first == at) return false;
                const auto made = data->second.literals.find(one.first);
                return made != data->second.literals.end() && made->second == literal->second && std::ranges::any_of(told->calls.at(one.second - 1), [&](const auto& each) { return same(each, call); });
            });
            if (!another) out.own.push_back(call);
        }
        return out;
    }
    // What made each element of a list of the data.
    [[nodiscard]] std::vector<mlibs::ts::source::Made> made_of(const Data& data, const std::string& list, std::size_t count) const {
        std::vector<mlibs::ts::source::Made> out(count);
        for (std::size_t index = 0; index < count; ++index)
            if (const auto found = data.literals.find(std::format("{}/{}", list, index)); found != data.literals.end())
                out[index] = {read.literals[found->second - 1].file, read.literals[found->second - 1].offset};
        return out;
    }
};

Places::Places(const Made& project, const mlibs::ts::Contents& read, std::map<std::filesystem::path, std::string> texts)
    : impl_(std::make_unique<Impl>(Impl{.project = project, .read = read, .texts = std::move(texts), .kept = {}, .told = {}, .told_kept = {}})) {}
Places::~Places() = default;

std::expected<mlibs::ts::source::Written, std::string> Places::written(std::string_view address, std::string_view pointer) {
    const auto site = impl_->site(address, pointer);
    if (!site) return std::unexpected(site.error());
    const auto from = impl_->from(*site);
    return from ? mlibs::ts::source::place(*from, impl_->imports()) : std::expected<mlibs::ts::source::Written, std::string>(std::unexpected(from.error()));
}

std::optional<std::string> Places::computed(std::string_view address, std::string_view pointer) {
    const auto place = written(address, pointer);
    if (!place) return std::nullopt;
    const auto site = impl_->site(address, pointer);
    const auto text = text_in(impl_->project.root / mcpplibs::os::fs::from_utf8(place->file), impl_->texts);
    if (!site || !text) return std::nullopt;
    const mlibs::json::Node value = site->data->document.root().at(site->at);
    const auto here = [&] { return std::format("{}:{}", place->file, place->place.line); };
    // Whether a call that made this one alone has something written that may give it.
    const auto by_call = [&](const Impl::Maker& maker) {
        return std::ranges::any_of(maker.own, [&](const mlibs::ts::CalledAt& one) {
            const auto in = text_in(impl_->project.root / mcpplibs::os::fs::from_utf8(one.at.file), impl_->texts);
            const auto call = in ? mlibs::ts::source::call_at(*in, one.at.line, one.at.column, one.function) : std::nullopt;
            if (!call) return false;
            if (!value || (value.is_number() && !mlibs::ts::source::numbers(*in, call->open + 1, call->end - 1).empty())) return true;
            return !mlibs::ts::source::in_call({one.at.file, *in}, *call, std::string_view(site->at).substr(maker.at.size()), "undefined", value.dump(), impl_->imports()).changed.empty();
        });
    };
    if (place->absent) {
        const Impl::Maker maker = impl_->maker(*site, true);
        return maker.shared && maker.called && !by_call(maker) ? std::optional(here()) : std::nullopt;
    }
    if (place->place.literal) {
        // A point, a size, a colour is asked whole: what code makes one of its elements is what makes it.
        if (!value.is_array() || value.size() > 16 || plain(written_at(*text, *place))) return std::nullopt;
        // (By its own expression, not by the call around it: one argument there may give several of them.)
        for (std::size_t index = 0; index < value.size(); ++index) {
            const std::string element = std::format("{}/{}", pointer, index);
            const auto by = written(address, element);
            const auto in = by && !by->absent && !by->place.literal ? text_in(impl_->project.root / mcpplibs::os::fs::from_utf8(by->file), impl_->texts) : std::expected<std::string, std::string>(std::unexpected(std::string()));
            if (in && !(value[index].is_number() && !mlibs::ts::source::numbers(*in, by->place.begin, by->place.end).empty())) return std::format("{}:{}", by->file, by->place.line);
        }
        return std::nullopt;
    }
    if (value.is_number() && !mlibs::ts::source::numbers(*text, place->place.begin, place->place.end).empty()) return std::nullopt;
    return by_call(impl_->maker(*site)) ? std::nullopt : std::optional(here());
}

namespace {

// A change being worked out: the project as it is, where its values are written, and what it is with a file changed.
struct Working {
    const Made& project;
    const Asked& asked;
    const std::map<std::filesystem::path, std::string>& texts;
    const mlibs::ts::Contents& before;
    Places::Impl places;

    [[nodiscard]] std::filesystem::path file_of(const mlibs::ts::source::Module& module) const { return project.root / mcpplibs::os::fs::from_utf8(module.file); }
    // The project with one module as it is changed, or why it is not read.
    [[nodiscard]] std::expected<mlibs::ts::Contents, std::string> with(const mlibs::ts::source::Module& module) const {
        auto changed = texts;
        changed[file_of(module)] = module.text;
        auto read = project.contents(changed);
        if (!read) return std::unexpected(std::format("with the change the project does not evaluate: {}", read.error()));
        return read;
    }
    // Kept: what it is said to be, with what else it changes beside `pointer`.
    [[nodiscard]] std::expected<Change, std::string> done(const Places::Impl::Site& site, mlibs::ts::source::Module changed, mlibs::ts::Contents after, const std::string& around, std::string pointer,
                                                          std::string was, std::string written) const {
        const std::string& address = site.data->one->address;
        auto also = also_changed(before, after, address, around);
        if (!also) return std::unexpected(also.error());
        const auto file = file_of(changed);
        auto text = text_in(file, texts);
        if (!text) return std::unexpected(text.error());
        return Change{file, std::move(*text), std::move(changed.text), address, std::move(pointer), std::move(was), std::move(written), std::move(*also), std::move(after)};
    }
    // The value at a site once the project is `after` (none: it is gone, or no data).
    [[nodiscard]] static std::optional<mlibs::json::Document> data_of(const mlibs::ts::Contents& after, const std::string& address) {
        const auto* one = export_at(after, address);
        if (!one || !one->problem.empty()) return std::nullopt;
        auto read = mlibs::json::Document::parse(one->data.json, address);
        return read ? std::optional(std::move(*read)) : std::nullopt;
    }
};

// The same value, whatever way its numbers are written (`1.0`, `1`).
bool same(const mlibs::json::Node& one, const mlibs::json::Node& other) {
    if (one.is_number() && other.is_number()) return one.number() == other.number();
    if (one.is_array() && other.is_array()) return std::ranges::equal(one.items(), other.items(), same);
    if (one.is_object() && other.is_object())
        return std::ranges::equal(one.members_by_key(), other.members_by_key(), [](const auto& a, const auto& b) { return a.first == b.first && same(a.second, b.second); });
    return one.dump() == other.dump();
}

// A number as it is written, no finer than it needs to be: the fewest decimals within `off` of it.
std::string number_text(double value, double off) {
    for (int decimals = 0; decimals < 12; ++decimals) {
        const double scale = std::pow(10.0, decimals), rounded = std::round(value * scale) / scale;
        if (std::abs(rounded - value) <= off) return std::format("{}", rounded == 0 ? 0.0 : rounded);
    }
    return std::format("{}", value);
}

// Whether a change reaches another element of a list the value at `pointer` of `address` is in (`/cues/3/at`: `/cues/4/gain`).
bool beside(const Change& change, std::string_view address, std::string_view pointer) {
    return std::ranges::any_of(change.also, [&](std::string_view one) {
        if (!one.starts_with(address) || !one.substr(address.size()).starts_with(' ')) return false;
        auto ours = std::views::split(pointer, '/'), theirs = std::views::split(one.substr(address.size() + 1), '/');
        for (auto mine = ours.begin(), other = theirs.begin(); mine != ours.end() && other != theirs.end(); ++mine, ++other)
            if (const std::string_view here(*mine), there(*other); here != there) return index_of(here) && index_of(there);
        return false;
    });
}

// The value at a site as it was asked: `asked`, or — `out` — nothing.
bool comes_out(const mlibs::ts::Contents& after, const Places::Impl::Site& site, const mlibs::json::Node& asked, bool out) {
    const auto data = Working::data_of(after, site.data->one->address);
    if (!data) return false;
    const auto result = data->root().at(site.at);
    return out ? !result : result && same(result, asked);
}

// A stretch of a module that gives a number.
struct Giving {
    const mlibs::ts::source::Module& module;
    std::size_t begin = 0, end = 0;  // what is searched for numbers
    std::string stood;               // what a change replaces, as it was written
};

// A number code gives, made `wanted` by one of the numbers written there: each is tried — moved by what is missing, then
// by how the value followed — and the one that changes least beside the value is kept; `alone`: none that changes another
// element of its list.
std::optional<Change> solved(const Working& work, const Places::Impl::Site& site, const Giving& giving, double was, double wanted, bool alone) {
    const std::string& text = giving.module.text;
    const double close = std::max(1e-6, std::abs(wanted) * 1e-9);
    std::optional<Change> best;
    auto numbers = mlibs::ts::source::numbers(text, giving.begin, giving.end);
    if (numbers.size() > 6) numbers.resize(6);
    for (const mlibs::ts::source::Number& number : numbers) {
        double from = number.value, gave = was, next = number.value + (wanted - was), slope = 1;
        for (int step = 0; step < 4 && std::isfinite(next) && next != from; ++step) {
            const std::string put = number_text(next, close / (4 * std::max(1.0, std::abs(slope))));
            // What is taken away comes back as more; a number below nothing is written in brackets.
            const std::string source = put.starts_with('-') ? std::format("({})", put) : put;
            mlibs::ts::source::Module module{giving.module.file, std::format("{}{}{}", text.substr(0, number.begin), source, text.substr(number.end))};
            auto after = work.with(module);
            if (!after) break;
            const auto data = Working::data_of(*after, site.data->one->address);
            const auto gives = data ? data->root().at(site.at).number() : std::nullopt;
            if (!gives) break;
            if (std::abs(*gives - wanted) <= close) {
                auto change = work.done(site, std::move(module), std::move(*after), site.at, site.at, site.data->document.root().at(site.at).dump(), giving.stood);
                if (change && !(alone && beside(*change, site.data->one->address, site.at)) && (!best || change->also.size() < best->also.size())) best = std::move(*change);
                break;
            }
            const double tried = std::strtod(put.c_str(), nullptr);
            slope = (*gives - gave) / (tried - from);
            if (!std::isfinite(slope) || slope == 0) break;
            from = tried, gave = *gives, next = tried + (wanted - *gives) / slope;
        }
        if (best && best->also.empty()) break;
    }
    return best;
}

// What a function made, changed in the call that made it alone: what the call is given for it, else a number there, else
// one more thing given to it; kept where the value then comes out and nothing beside it in its list does. With `written`,
// the call is put back as it was.
std::optional<Change> by_call(const Working& work, const Places::Impl::Site& site, const Places::Impl::Maker& maker, const mlibs::json::Node& now, const mlibs::json::Node& asked) {
    const bool out = asked.is_null() && (static_cast<bool>(now) || !work.asked.written.empty());
    const std::string was = now ? now.dump() : std::string();
    const std::string_view under = std::string_view(site.at).substr(maker.at.size());
    const auto called = [](std::string_view call) { return call.substr(0, call.find('(')); };
    std::optional<Change> best;
    for (const auto& [function, at] : maker.own) {
        const auto text = text_in(work.project.root / mcpplibs::os::fs::from_utf8(at.file), work.texts);
        const auto call = text ? mlibs::ts::source::call_at(*text, at.line, at.column, function) : std::nullopt;
        if (!call) continue;
        const mlibs::ts::source::Module module{at.file, *text};
        const std::string stood = text->substr(call->begin, call->end - call->begin);
        // The first that does it: they come the likelier first.
        const auto tried = [&](std::vector<mlibs::ts::source::Module> ways) {
            for (mlibs::ts::source::Module& way : ways) {
                auto after = work.with(way);
                if (!after || !comes_out(*after, site, asked, out)) continue;
                auto change = work.done(site, std::move(way), std::move(*after), site.at, site.at, was, stood);
                if (!change || beside(*change, site.data->one->address, site.at)) continue;
                if (!best || change->also.size() < best->also.size()) best = std::move(*change);
                return;
            }
        };
        if (!work.asked.written.empty()) {
            if (called(work.asked.written) == called(stood)) tried({{at.file, std::format("{}{}{}", text->substr(0, call->begin), work.asked.written, text->substr(call->end))}});
        } else {
            auto ways = mlibs::ts::source::in_call(module, *call, under, out ? std::string_view() : std::string_view(work.asked.value), was, work.places.imports());
            tried(std::move(ways.changed));
            if (!best && now.is_number() && asked.is_number())
                best = solved(work, site, {.module = module, .begin = call->open + 1, .end = call->end - 1, .stood = stood}, *now.number(), *asked.number(), true);
            if (!best) tried(std::move(ways.added));
        }
        if (best) break;
    }
    return best;
}

// A list asked whole where code gives some of it (`[STEM.x + 1.5, 2]`): each element that differs is changed where it is
// written, and what gives the others stays. None: that is not one change — it is written in more places than one.
std::optional<std::expected<Change, std::string>> by_element(const Working& work, const Places::Impl::Site& site, const mlibs::json::Node& now, const mlibs::json::Node& asked, std::string stood) {
    auto texts = work.texts;
    std::optional<Change> out;
    for (std::size_t index = 0; index < now.size(); ++index) {
        if (same(now[index], asked[index])) continue;
        auto one = change(work.project, {.address = site.data->one->address, .pointer = std::format("{}/{}", site.at, index), .value = asked[index].dump()}, texts, out ? &out->contents : &work.before);
        if (!one) return one;
        if (out && one->file != out->file) return std::nullopt;
        if (out) one->before = std::move(out->before);
        texts[one->file] = one->after;
        out = std::move(*one);
    }
    // (Where changing one element changed another, it is not the list asked.)
    if (!out || !comes_out(out->contents, site, asked, false)) return std::nullopt;
    const std::string file = mcpplibs::os::fs::generic_utf8(out->file.lexically_relative(work.project.root));
    return work.done(site, {file, std::move(out->after)}, std::move(out->contents), site.at, site.at, now.dump(), std::move(stood));
}

std::expected<Change, std::string> set_value(Working& work) {
    const auto asked = mlibs::json::Document::parse(work.asked.value, "value");
    if (!asked) return std::unexpected(std::format("the value is JSON: {}", asked.error().text()));
    if (!work.asked.written.empty() && !mlibs::ts::source::one_item(work.asked.written))
        return std::unexpected(std::format("`written` is one value as a module writes it, not `{}`", work.asked.written));
    const auto site = work.places.site(work.asked.address, work.asked.pointer);
    if (!site) return std::unexpected(site.error());
    const auto from = work.places.from(*site);
    if (!from) return std::unexpected(from.error());
    const auto imports = work.places.imports();
    const mlibs::json::Node now = site->data->document.root().at(site->at);
    const auto written = mlibs::ts::source::place(*from, imports);
    // What stands there now, to be written as it was where it is put back.
    std::string stood;
    if (written && !written->absent)
        if (const auto text = text_in(work.project.root / mcpplibs::os::fs::from_utf8(written->file), work.texts)) stood = written_at(*text, *written);
    if (written && !written->absent && written->place.literal && work.asked.written.empty() && now.is_array() && asked->root().is_array() && now.size() == asked->root().size() && !plain(stood))
        if (auto whole = by_element(work, *site, now, asked->root(), stood)) return std::move(*whole);
    const bool taken_out = asked->root().is_null() && work.asked.written.empty() && static_cast<bool>(now);
    const bool absent = written && written->absent, computed = written && !absent && !written->place.literal;
    std::expected<mlibs::ts::source::Module, std::string> changed = std::unexpected(std::string());
    // What the call that made it was changed for goes back there.
    if (!work.asked.written.empty() && (absent || computed))
        if (auto back = by_call(work, *site, work.places.maker(*site), now, asked->root())) return std::move(*back);
    if (taken_out) {
        changed = mlibs::ts::source::unset(*from, imports);
        if (!changed)
            if (auto in_its_call = by_call(work, *site, work.places.maker(*site), now, asked->root())) return std::move(*in_its_call);
    } else if (computed) {
        // Computed: put back as it was written, or by a number of its own; for it alone, then for all its function makes.
        const auto text = text_in(work.project.root / mcpplibs::os::fs::from_utf8(written->file), work.texts);
        if (!work.asked.written.empty() && text) {
            changed = mlibs::ts::source::Module{written->file, std::format("{}{}{}", text->substr(0, written->place.begin), work.asked.written, text->substr(written->place.end))};
        } else if (text) {
            std::optional<Change> by_number;
            const mlibs::ts::source::Module module{written->file, *text};
            if (now.is_number() && asked->root().is_number())
                by_number = solved(work, *site, {.module = module, .begin = written->place.begin, .end = written->place.end, .stood = stood}, *now.number(), *asked->root().number(), false);
            if (by_number && !beside(*by_number, site->data->one->address, site->at)) return std::move(*by_number);
            if (auto in_its_call = by_call(work, *site, work.places.maker(*site), now, asked->root())) return std::move(*in_its_call);
            if (by_number) return std::move(*by_number);
        }
        if (!changed) changed = mlibs::ts::source::set(*from, work.asked.value, imports);  // refused, where it is computed
    } else if (absent && work.asked.written.empty()) {
        // Not written: put where its literal is, unless a function makes several by that one.
        const auto maker = work.places.maker(*site, true);
        if (maker.shared && maker.called) {
            if (auto in_its_call = by_call(work, *site, maker, now, asked->root())) return std::move(*in_its_call);
            return std::unexpected(std::format("`{}` of {} is made by a function at {}:{}:{} that makes others by the same code: change the code there, or in the call that makes this one", site->at,
                                               site->data->one->address, written->file, written->place.line, written->place.column));
        }
        changed = mlibs::ts::source::set(*from, work.asked.value, imports);
    } else {
        changed = mlibs::ts::source::set(*from, work.asked.written.empty() ? work.asked.value : work.asked.written, imports);
    }
    if (!changed) return std::unexpected(changed.error());
    auto after = work.with(*changed);
    if (!after) return std::unexpected(after.error());
    if (!comes_out(*after, *site, asked->root(), taken_out))
        return std::unexpected(std::format("`{}` of {} is not changed by writing it at {}:{}:{}: what comes after computes it", site->at, site->data->one->address, changed->file,
                                           written ? written->place.line : 0, written ? written->place.column : 0));
    return work.done(*site, std::move(*changed), std::move(*after), site->at, site->at, now.dump(), std::move(stood));
}

std::expected<Change, std::string> change_list(Working& work) {
    using What = Asked::What;
    const Asked& asked = work.asked;
    const bool insert = asked.what == What::insert;
    const std::size_t slash = asked.pointer.rfind('/');
    const auto element = insert || slash == std::string::npos ? std::nullopt : index_of(std::string_view(asked.pointer).substr(slash + 1));
    if (!insert && !element) return std::unexpected(std::format("`{}` is no element of a list", asked.pointer));
    const auto site = work.places.site(asked.address, insert ? asked.pointer : asked.pointer.substr(0, slash));
    if (!site) return std::unexpected(site.error());
    const mlibs::json::Node now = site->data->document.root().at(site->at);
    if (!now.is_array()) return std::unexpected(std::format("`{}` of {} is no list", site->at, site->data->one->address));
    const std::vector<mlibs::json::Node> elements = now.items();
    if (element && *element >= elements.size()) return std::unexpected(std::format("`{}` of {} has no element {}", site->at, site->data->one->address, *element));
    const std::size_t index = std::min(asked.index, elements.size());
    const auto value = mlibs::json::Document::parse(insert ? std::string_view(asked.value) : std::string_view("null"), "value");
    if (!value) return std::unexpected(std::format("the value is JSON: {}", value.error().text()));
    const std::string& source = asked.written.empty() ? asked.value : asked.written;
    if (insert && !mlibs::ts::source::one_item(source)) return std::unexpected(std::format("`written` is one value as a module writes it, not `{}`", source));

    const auto from = work.places.from(*site, true);
    if (!from) return std::unexpected(from.error());
    const auto imports = work.places.imports();
    std::string taken;
    std::expected<mlibs::ts::source::Module, std::string> changed = std::unexpected(std::string());
    if (insert) {
        changed = mlibs::ts::source::insert(*from, index, source, imports);
    } else if (asked.what == What::move) {
        changed = mlibs::ts::source::move(*from, *element, index, imports);
    } else {
        auto out = mlibs::ts::source::remove(*from, *element, imports);
        if (!out) return std::unexpected(out.error());
        taken = std::move(out->item);
        changed = std::move(out->module);
    }
    if (!changed) return std::unexpected(changed.error());
    auto after = work.with(*changed);
    if (!after) return std::unexpected(after.error());
    // The list then is the one asked, element for element.
    std::vector<mlibs::json::Node> wanted = elements;
    if (element) wanted.erase(wanted.begin() + static_cast<std::ptrdiff_t>(*element));
    if (insert) wanted.insert(wanted.begin() + static_cast<std::ptrdiff_t>(index), value->root());
    else if (asked.what == What::move) wanted.insert(wanted.begin() + static_cast<std::ptrdiff_t>(index > *element ? index - 1 : index), elements[*element]);
    const auto data = Working::data_of(*after, site->data->one->address);
    if (!data || !std::ranges::equal(data->root().at(site->at).items(), wanted, same))
        return std::unexpected(std::format("the list `{}` of {} does not become what was asked by writing it in {}: what comes after computes it", site->at, site->data->one->address, changed->file));
    return work.done(*site, std::move(*changed), std::move(*after), site->at, std::format("{}/{}", site->at, insert ? index : *element), element ? elements[*element].dump() : std::string(),
                     std::move(taken));
}

std::expected<Change, std::string> turn_knob(const Working& work) {
    const std::string_view name = std::string_view(work.asked.pointer).substr(5);
    const std::string& address = work.asked.address;
    const auto asked = mlibs::json::Document::parse(work.asked.value, "value");
    if (!asked) return std::unexpected(std::format("the value is JSON: {}", asked.error().text()));
    const auto knob = std::ranges::find_if(work.before.knobs, [&](const mlibs::ts::Knob& one) { return one.name == name && one.file == address; });
    if (knob == work.before.knobs.end()) return std::unexpected(std::format("{} has no knob \"{}\" (`xdef contents` lists them)", address, name));
    if (!asked->root().is_number()) return std::unexpected(std::string("a knob is turned to a number"));
    const auto file = work.project.root / mcpplibs::os::fs::from_utf8(knob->file);
    auto text = text_in(file, work.texts);
    if (!text) return std::unexpected(text.error());
    auto changed = mlibs::ts::source::set_knob(*text, knob->line, name, work.asked.value);
    if (!changed) return std::unexpected(std::format("{}: {}", knob->file, changed.error()));
    auto after = work.with({knob->file, *changed});
    if (!after) return std::unexpected(after.error());
    auto also = also_changed(work.before, *after, "", "");  // nothing was asked by pointer: every change is said
    if (!also) return std::unexpected(also.error());
    return Change{file, std::move(*text), std::move(*changed), address, work.asked.pointer, std::format("{}", knob->value), {}, std::move(*also), std::move(*after)};
}

}  // namespace

std::expected<Change, std::string> change(const Made& project, const Asked& asked, const std::map<std::filesystem::path, std::string>& texts, const mlibs::ts::Contents* read) {
    std::optional<mlibs::ts::Contents> own;
    if (!read) {
        auto now = project.contents(texts);
        if (!now) return std::unexpected(now.error());
        read = &own.emplace(std::move(*now));
    }
    Working work{.project = project, .asked = asked, .texts = texts, .before = *read, .places = {.project = project, .read = *read, .texts = texts, .kept = {}}};
    if (asked.what != Asked::What::set) return change_list(work);
    return asked.pointer.starts_with("knob/") ? turn_knob(work) : set_value(work);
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
            const std::string text = mcpplibs::os::fs::read(file).value_or("");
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
        const auto committed = mcpplibs::os::fs::read(sibling);
        if (!committed) continue;
        auto made = snapshot(file, registry);
        if (!made) {
            problems.push_back({relative, made.error().text()});
            continue;
        }
        if (*made != *committed)
            problems.push_back({mcpplibs::os::fs::generic_utf8(sibling.lexically_relative(root)),
                                std::format("is not what {} evaluates to now: `xdef snapshot {} --write`", mcpplibs::os::fs::utf8(file.filename()), relative)});
    }
    return problems;
}

namespace {

// The texts a migration reads: sources, data, documents, scripts, manifests.
constexpr std::array text_extensions{".cpp", ".cppm", ".h", ".ts", ".mts", ".js", ".mjs", ".json", ".jsonl", ".md", ".toml", ".yml", ".yaml",
                                     ".txt", ".html", ".css", ".slang", ".sh", ".ps1", ".py", ".in", ".mcpp", ".svg", ".xml"};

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
            if (rest.starts_with(extension) &&
                (rest.size() == extension.size() || !mlibs::ascii::word(rest[extension.size()]))) {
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
            const std::string text = mcpplibs::os::fs::read(file).value_or("");
            std::size_t count = 0;
            if (!text.contains('\0'))
                if (auto changed = rewritten(text, count); count) {
                    migration.edited.push_back(relative);
                    migration.replacements += count;
                    if (write) (void)mcpplibs::os::fs::write(file, changed);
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
