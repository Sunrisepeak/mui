// meng.agent.documents.code — see code.cppm.
module meng.agent.documents.code;

import std;
import openas;
import mlibs.hash;
import mlibs.json;
import mcpplibs.os;

namespace meng::agent::documents::code {

namespace {

namespace os = mcpplibs::os;
namespace fs = std::filesystem;

// What stands in a module taken away while it is checked: a text no import of it reads, so one still importing it says so.
constexpr std::string_view taken_away = "}";

// The most passages one `code.edit` takes.
constexpr std::size_t most_edits = 200;

std::string joined_key(std::string_view pointer, std::string_view key) {
    std::string out(pointer);
    out += '/';
    for (const char letter : key)
        if (letter == '~') out += "~0";
        else if (letter == '/') out += "~1";
        else out += letter;
    return out;
}

using Differences = std::vector<std::pair<std::string, std::string>>;
using Export = mlibs::ts::Export;

void differ(const mlibs::json::Node& before, const mlibs::json::Node& after, const std::string& pointer, Differences& out);

// Two lists: the items that are the same, kept in order (the longest run of them), found first; between two of those,
// what is left is paired in order, and what has no pair was taken out or put in.
void differ_lists(const mlibs::json::Node& before, const mlibs::json::Node& after, const std::string& pointer, Differences& out) {
    const std::vector<mlibs::json::Node> was = before.items(), is = after.items();
    std::vector<std::string> old, fresh;
    for (const auto& one : was) old.push_back(one.dump());
    for (const auto& one : is) fresh.push_back(one.dump());
    std::size_t start = 0, tail = 0;
    while (start < old.size() && start < fresh.size() && old[start] == fresh[start]) ++start;
    while (tail < old.size() - start && tail < fresh.size() - start && old[old.size() - 1 - tail] == fresh[fresh.size() - 1 - tail]) ++tail;
    const std::size_t left = old.size() - start - tail, right = fresh.size() - start - tail;
    // The pairs that are the same, in the middle (too long a middle is paired by place).
    std::vector<std::pair<std::size_t, std::size_t>> same;
    if (left * right > 0 && left * right <= 4'000'000) {
        std::vector<std::uint32_t> length((left + 1) * (right + 1), 0);
        const auto at = [&](std::size_t one, std::size_t other) -> std::uint32_t& { return length[one * (right + 1) + other]; };
        for (std::size_t one = left; one-- > 0;)
            for (std::size_t other = right; other-- > 0;)
                at(one, other) = old[start + one] == fresh[start + other] ? at(one + 1, other + 1) + 1 : std::max(at(one + 1, other), at(one, other + 1));
        for (std::size_t one = 0, other = 0; one < left && other < right;) {
            if (old[start + one] == fresh[start + other] && at(one, other) == at(one + 1, other + 1) + 1) same.emplace_back(one++, other++);
            else if (at(one + 1, other) >= at(one, other + 1)) ++one;
            else ++other;
        }
    }
    same.emplace_back(left, right);
    std::size_t one = 0, other = 0;
    for (const auto& [next_one, next_other] : same) {
        for (; one < next_one && other < next_other; ++one, ++other)
            differ(was[start + one], is[start + other], std::format("{}/{}", pointer, start + other), out);
        for (; one < next_one; ++one) out.emplace_back(std::format("{}/{}", pointer, start + one), "remove");
        for (; other < next_other; ++other) out.emplace_back(std::format("{}/{}", pointer, start + other), "insert");
        one = next_one + 1, other = next_other + 1;
    }
}

void differ(const mlibs::json::Node& before, const mlibs::json::Node& after, const std::string& pointer, Differences& out) {
    if (before.is_object() && after.is_object()) {
        for (const auto& [key, value] : after.members())
            if (const auto was = before[key]) differ(was, value, joined_key(pointer, key), out);
            else out.emplace_back(joined_key(pointer, key), "insert");
        for (const auto& [key, value] : before.members())
            if (!after[key]) out.emplace_back(joined_key(pointer, key), "remove");
        return;
    }
    if (before.is_array() && after.is_array()) return differ_lists(before, after, pointer, out);
    if (before.dump() != after.dump()) out.emplace_back(pointer, "set");
}

// Where a passage stands in a text: each place it begins at.
std::vector<std::size_t> places_in(std::string_view text, std::string_view passage) {
    std::vector<std::size_t> out;
    for (std::size_t at = text.find(passage); at != std::string_view::npos && !passage.empty(); at = text.find(passage, at + 1)) out.push_back(at);
    return out;
}

std::size_t line_of(std::string_view text, std::size_t at) { return 1 + static_cast<std::size_t>(std::ranges::count(text.substr(0, at), '\n')); }

// The fewest whole lines around the `length` bytes at `at` of `text` that stand in it once: what takes a change back by
// its passage, so that a change of those lines since is found.
std::pair<std::size_t, std::size_t> lines_once(std::string_view text, std::size_t at, std::size_t length) {
    const auto begin_of = [&](std::size_t place) {
        const std::size_t found = place == 0 ? std::string_view::npos : text.rfind('\n', place - 1);
        return found == std::string_view::npos ? std::size_t{0} : found + 1;
    };
    const auto end_of = [&](std::size_t place) {
        const std::size_t found = text.find('\n', place);
        return found == std::string_view::npos ? text.size() : found + 1;
    };
    std::size_t start = begin_of(at), end = length == 0 ? end_of(at) : end_of(at + length - 1);
    if (start == end && start > 0) start = begin_of(start - 1);  // past the last line: the last line
    while (places_in(text, text.substr(start, end - start)).size() != 1 && (start > 0 || end < text.size())) {
        if (start > 0) start = begin_of(start - 1);
        if (end < text.size()) end = end_of(end);
    }
    return {start, end};
}

std::string write_request(std::string_view file, std::string_view was, std::string_view now) {
    return std::format(R"({{"file":{},"was":{},"now":{}}})", json_text(file), json_text(was), json_text(now));
}

std::string read_request(std::string_view file) { return std::format(R"({{"op":"code.read","file":{}}})", json_text(file)); }

// A value changed, as `also` says it.
std::string word_of(const Changed& change) { return std::format("{} {} {}", change.subject, change.place.address, change.pointer); }

// The project's permissions — what agents may do (D-148) — are its person's: no request writes them.
bool persons_own(const fs::path& file) {
    std::string name = os::fs::utf8(file.filename());
    for (char& letter : name)
        if (letter >= 'A' && letter <= 'Z') letter = static_cast<char>(letter - 'A' + 'a');
    return name.starts_with("omui.config.");
}
std::string persons_reason(std::string_view path) { return std::format("{} holds what agents may do here (D-148): its person changes it, no request writes it", path); }

// An export's address in the code's tree: a default export's own address is its module's.
std::string tree_address(const mlibs::ts::Export& one) { return one.name == "default" ? one.address + "#default" : one.address; }

constexpr Card card{.name = "code",
                    .interface_name = "meng.code@0.1",
                    .capabilities = {.observation = true, .control = true},
                    .operations = catalog::catalog,
                    .listing = catalog::listing,
                    .guide = catalog::guide};

}  // namespace

Differences differing(std::string_view before, std::string_view after) {
    Differences out;
    const auto one = mlibs::json::Document::parse(before, "before"), other = mlibs::json::Document::parse(after, "after");
    if (!one || !other) {
        if (before != after) out.emplace_back("", "set");
        return out;
    }
    differ(one->root(), other->root(), {}, out);
    return out;
}

namespace {

// Where a project is, whichever way it was given (`.` from inside it): its modules are found by their paths from there.
fs::path rooted(const fs::path& directory) { return directory.empty() ? fs::path() : directory_of(fs::absolute(directory)); }

}  // namespace

Project::Project(fs::path directory, std::vector<mlibs::ts::NamedModule> modules) : directory_(rooted(directory)), modules_(std::move(modules)) {}

std::uint64_t Project::key_of(const mlibs::ts::Contents& contents) const {
    mlibs::hash::Fnv1a hash;
    hash.u64(hash_through(writes_.get(), now_->made.root / "mcpp.toml").value_or(0));
    for (const auto& file : contents.files) hash.u64(hash_through(writes_.get(), file).value_or(0));
    return hash.value() | 1;
}

std::uint64_t Project::sources_key(const mlibs::ts::Contents& contents) const {
    std::set<fs::path> files(contents.files.begin(), contents.files.end());
    std::error_code error;
    const fs::path sources = os::fs::extended(directory_ / "src");
    for (fs::recursive_directory_iterator entry(sources, error), end; !error && entry != end; entry.increment(error))
        if (std::error_code other; entry->is_regular_file(other)) files.insert(directory_ / "src" / entry->path().lexically_relative(sources));
    for (const auto& [file, text] : unwritten()) files.insert(file);
    mlibs::hash::Fnv1a hash;
    hash.u64(hash_through(writes_.get(), directory_ / "mcpp.toml").value_or(0));
    for (const auto& file : files) hash.str(os::fs::generic_utf8(file)).u64(hash_through(writes_.get(), file).value_or(0));
    return hash.value() | 1;
}

const Project::Now* Project::now() {
    if (const std::uint64_t look = Look::here(); look == 0 || look != look_) {
        const Now* const read = read_now();
        look_ = look;
        return read;
    }
    return now_ ? &*now_ : nullptr;
}

const Project::Now* Project::read_now() {
    if (directory_.empty()) return nullptr;
    // The manifest, opened again when it changes: a project's entries are its words, and one that did not open is tried
    // then.
    const std::optional<std::uint64_t> manifest = hash_through(writes_.get(), directory_ / "mcpp.toml");
    const std::uint64_t of = manifest ? *manifest | 1 : 0;
    if (of != manifest_) {
        manifest_ = of, key_ = 0, failed_ = 0, shut_ = false;
        if (!manifest) {
            now_.reset();
        } else if (auto made = mlibs::xdef::Made::open(directory_, modules_); !made) {
            if (!now_) now_.emplace();
            now_->problem = made.error();
            shut_ = true;
        } else if (made->entries.empty()) {
            now_.reset();
        } else {
            if (!now_) now_.emplace();
            now_->made = std::move(*made);
            now_->problem.clear();
        }
    }
    if (!now_ || shut_ || now_->made.entries.empty()) return now_ ? &*now_ : nullptr;
    if (key_ == 0 || key_ != key_of(now_->contents)) {
        // As it failed last: nothing it could read has changed since.
        if (failed_ != 0 && sources_key(now_->contents) == failed_) return &*now_;
        ++evaluations_;
        if (auto read = now_->made.contents(unwritten())) {
            key_ = key_of(*read), failed_ = 0;
            now_->contents = std::move(*read);
            now_->problem.clear();
            ++revision_;
        } else {
            now_->problem = read.error();
            key_ = 0, failed_ = sources_key(now_->contents);
        }
    }
    return &*now_;
}

std::optional<fs::path> Project::module_file(std::string_view path) const {
    const fs::path relative = os::fs::from_utf8(path);
    const std::string extension = os::fs::generic_utf8(relative.extension());
    if (!below(path) || (extension != ".ts" && extension != ".js" && extension != ".json")) return std::nullopt;
    for (const auto& part : relative)
        if (const std::string word = os::fs::generic_utf8(part); word.empty() || word.front() == '.') return std::nullopt;
    return directory_ / relative;
}

std::string Project::module_path(const fs::path& file) const { return os::fs::generic_utf8(file.lexically_relative(directory_)); }

std::map<std::string, std::string> Project::modules() {
    std::map<std::string, std::string> out;
    const Now* in = now();
    if (!in) return out;
    for (const auto& file : in->contents.files) {
        const fs::path inside = file.lexically_relative(directory_);
        if (!inside.empty() && *inside.begin() != "..") out.emplace(os::fs::generic_utf8(inside), text(file).value_or(""));
    }
    return out;
}

std::uint64_t Project::state() {
    if (!now()) return 0;
    if (key_ != 0) return key_;  // (just read)
    mlibs::hash::Fnv1a hash;  // what does not evaluate has no key: as its files are
    for (const auto& [path, text] : modules()) hash.str(path).str(text);
    return hash.value();
}

std::optional<std::string> Project::text(const fs::path& file) const {
    auto read = read_through(writes_.get(), file);
    return read ? std::optional<std::string>(std::move(*read)) : std::nullopt;
}

std::map<fs::path, std::string> Project::unwritten() const {
    std::map<fs::path, std::string> out;
    if (writes_)
        for (auto& [file, text] : writes_->pending(directory_))
            if (const fs::path extension = file.extension(); text && (extension == ".ts" || extension == ".js" || extension == ".json")) out.emplace(file, std::move(*text));
    return out;
}

std::optional<std::string> Project::refusal(const mlibs::ts::Contents& contents) const {
    if (!now_) return std::nullopt;
    for (const auto& one : contents.exports) {
        const auto was = std::ranges::find(now_->contents.exports, one.address, &mlibs::ts::Export::address);
        const bool stood = was != now_->contents.exports.end();
        if (!one.problem.empty() && (!stood || was->problem.empty())) return std::format("{} would not be data: {}", one.address, one.problem);
        if (!one.problem.empty() || (stood && was->data.json == one.data.json)) continue;
        if (const Reader* of = reader(one.data.kind); of && of->refused)
            if (const auto why = of->refused(one)) return std::format("{} would not read: {}", one.address, *why);
    }
    return std::nullopt;
}

void Project::carry(std::span<const mlibs::ts::NamedModule> modules) {
    for (const auto& module : modules) {
        if (std::ranges::contains(modules_, module.name, &mlibs::ts::NamedModule::name)) continue;
        modules_.push_back(module);
        manifest_ = 0, look_ = 0;  // opened again with it
        now_.reset();
    }
}

std::shared_ptr<Project> Projects::of(const std::filesystem::path& directory, std::span<const mlibs::ts::NamedModule> modules) {
    const std::filesystem::path at = rooted(directory);
    if (auto open = open_[at].lock()) {
        open->carry(modules);
        return open;
    }
    auto out = std::make_shared<Project>(at, std::vector<mlibs::ts::NamedModule>(modules.begin(), modules.end()));
    open_[at] = out;
    return out;
}

std::expected<mlibs::ts::Contents, std::string> Project::with(const std::map<fs::path, std::optional<std::string>>& texts) {
    const Now* in = now();
    if (!in || in->made.entries.empty()) return std::unexpected(std::string(in ? in->problem : "this directory is no project with content made in code"));
    std::map<fs::path, std::string> given = unwritten();
    std::string removed;
    for (const auto& [file, text] : texts) {
        given.insert_or_assign(file, text.value_or(std::string(taken_away)));
        if (!text) removed += std::format("{}{}", removed.empty() ? "" : ", ", module_path(file));
    }
    auto read = in->made.contents(given);
    if (!read) {
        if (!removed.empty()) return std::unexpected(std::format("{} would be left empty and taken away, and the project does not read without it: {}", removed, read.error()));
        return std::unexpected(read.error());
    }
    if (auto why = refusal(*read)) return std::unexpected(std::move(*why));
    return std::move(*read);
}

std::expected<void, std::string> Project::keep(const std::map<fs::path, std::optional<std::string>>& texts, mlibs::ts::Contents contents) {
    if (writes_)
        if (auto settled = writes_->settle(directory_); !settled) return std::unexpected(settled.error());
    for (const auto& [file, text] : texts)
        if (persons_own(file)) return std::unexpected(persons_reason(module_path(file)));
    for (const auto& [file, text] : texts) {
        if (!text) {
            if (writes_) writes_->write(file, std::nullopt);
            else {
                std::error_code error;
                fs::remove(os::fs::extended(file), error);
                disk_texts().written(file), Look::again();
                if (error) return std::unexpected(std::format("{}: {}", module_path(file), error.message()));
            }
            continue;
        }
        std::error_code error;
        fs::create_directories(os::fs::extended(file.parent_path()), error);
        if (error) return std::unexpected(std::format("{}: {}", module_path(file), error.message()));
        if (auto written = write_through(writes_.get(), file, *text); !written) return std::unexpected(std::format("{}: {}", module_path(file), written.error()));
    }
    if (now_) {
        key_ = key_of(contents);
        now_->contents = std::move(contents);
        now_->problem.clear();
        ++revision_;
    }
    return {};
}

std::vector<Changed> Project::changed(const mlibs::ts::Contents& before, const mlibs::ts::Contents& after) const {
    std::vector<Changed> out;
    const auto add = [&](const mlibs::ts::Export& one, const std::string& pointer, const std::string& kind) {
        const auto reader = std::ranges::find(readers_, one.data.kind, &Reader::kind);
        Design::Place place = reader != readers_.end() && reader->node ? reader->node(one, pointer) : Design::Place{.address = tree_address(one), .property = pointer, .reach = {}};
        out.push_back({.subject = reader != readers_.end() ? reader->subject : std::string("code"), .export_address = one.address, .pointer = pointer, .kind = kind, .place = std::move(place)});
    };
    for (const auto& one : after.exports) {
        const auto was = std::ranges::find(before.exports, one.address, &mlibs::ts::Export::address);
        if (was == before.exports.end()) {
            add(one, "", "insert");
            continue;
        }
        if (was->data.kind != one.data.kind) {
            add(one, "", "set");
            continue;
        }
        if (was->data.json == one.data.json) continue;
        for (const auto& [pointer, kind] : differing(was->data.json, one.data.json)) {
            // What another export holds changes there: told under its own address, unless another is held there now.
            const bool held = std::ranges::any_of(one.held, [&](const mlibs::ts::Held& inside) {
                if (pointer != inside.pointer && !pointer.starts_with(inside.pointer + "/")) return false;
                return std::ranges::any_of(was->held, [&](const mlibs::ts::Held& then) { return then.pointer == inside.pointer && then.address == inside.address; });
            });
            if (!held) add(kind == "remove" ? *was : one, pointer, kind);  // a removal is where it stood
        }
    }
    for (const auto& one : before.exports)
        if (std::ranges::find(after.exports, one.address, &mlibs::ts::Export::address) == after.exports.end()) add(one, "", "remove");
    return out;
}

void Project::write_behind(bool on) {
    if constexpr (os::is_emscripten) on = false;
    if (on == static_cast<bool>(writes_)) return;
    if (writes_) writes_->flush();
    writes_ = on ? std::make_unique<Writes>() : nullptr;
}

std::vector<std::string> tell(Answer& answer, std::string_view own, std::span<const Changed> changes) {
    std::vector<std::string> also;
    std::set<std::string> said, listed;
    for (const Changed& change : changes) {
        if (std::string word = word_of(change); listed.insert(word).second) also.push_back(std::move(word));
        if (!said.insert(change.subject + " " + change.place.address + " " + change.place.property + " " + change.kind).second) continue;
        if (change.subject == own) answer.changed(change.place.address, change.place.property, change.kind);
        else answer.changed_in(change.subject, change.place.address, change.place.property, change.kind);
    }
    return also;
}

const mlibs::ts::Contents& Changing::contents() const {
    static const mlibs::ts::Contents none;
    if (contents_) return *contents_;
    const Project::Now* in = project_.now();
    return in ? in->contents : none;
}

std::map<std::filesystem::path, std::string> Changing::texts() const {
    std::map<std::filesystem::path, std::string> out = project_.unwritten();
    for (const auto& [file, text] : texts_) out.insert_or_assign(file, text);
    return out;
}

std::expected<Changing::Done, std::string> Changing::change(mlibs::xdef::Asked asked, std::string_view prefix) {
    const Project::Now* in = project_.now();
    if (!in || !in->problem.empty()) return std::unexpected(in ? in->problem : std::string("this directory is no project with content made in code"));
    using What = mlibs::xdef::Asked::What;
    // A value put in is written as its module writes one.
    if (asked.what == What::insert && asked.written.empty())
        if (const auto put = mlibs::json::Document::parse(asked.value, "value")) asked.written = inline_text(put->root(), true);
    auto changed = mlibs::xdef::change(in->made, asked, texts(), &contents());
    if (!changed) return std::unexpected(changed.error());
    const std::string was = changed->was.empty() ? std::string("null") : changed->was;
    const std::string written = changed->written.empty() ? std::string() : std::format(R"(,"written":{})", json_text(changed->written));
    const std::string list = changed->pointer.substr(0, changed->pointer.rfind('/'));
    const auto back = [&](std::string_view verb, std::string_view pointer, const std::string& more) {
        ops_.push_back(std::format("{}.{}", prefix, verb));
        back_.push_back(std::format(R"("file":{},"pointer":{}{})", json_text(changed->address), json_text(pointer), more));
    };
    switch (asked.what) {
        case What::set: back("set", changed->pointer, std::format(R"(,"value":{}{})", was, written)); break;
        case What::insert: back("remove", changed->pointer, {}); break;
        case What::remove: back("insert", list, std::format(R"(,"index":{},"value":{}{})", changed->pointer.substr(list.size() + 1), was, written)); break;
        case What::move: {
            std::size_t place = 0;
            const std::string from = asked.pointer.substr(asked.pointer.rfind('/') + 1);
            std::from_chars(from.data(), from.data() + from.size(), place);
            const std::size_t ended = asked.index > place ? asked.index - 1 : asked.index;
            back("move", std::format("{}/{}", list, ended), std::format(R"(,"index":{})", place > ended ? place + 1 : place));
            break;
        }
    }
    Done out{.change = *changed, .module = project_.module_path(changed->file), .value = asked.value};
    texts_.insert_or_assign(changed->file, std::move(changed->after));
    contents_ = std::move(changed->contents);
    return out;
}

std::expected<std::vector<Changed>, std::string> Changing::keep() {
    const Project::Now* in = project_.now();
    if (!in || !contents_) return std::vector<Changed>{};
    if (auto why = project_.refusal(*contents_)) return std::unexpected(std::move(*why));
    std::vector<Changed> changes = project_.changed(in->contents, *contents_);
    std::map<std::filesystem::path, std::optional<std::string>> texts;
    // A change taken back is the text it was made of, the comments beside what it took out with it.
    std::vector<std::pair<std::string, std::string>> steps;
    for (auto& [file, text] : texts_) {
        std::string was = project_.text(file).value_or(std::string());
        std::string now = project_.replaced().back(std::move(text), was, mlibs::ts::source::same_code);
        steps.emplace_back(std::move(was), now);
        texts.emplace(file, std::move(now));
    }
    if (auto kept = project_.keep(texts, std::move(*contents_)); !kept) return std::unexpected(kept.error());
    for (auto& [was, now] : steps) project_.replaced().step(std::move(was), now);
    texts_.clear(), contents_.reset();
    return changes;
}

std::string Changing::undo(std::string_view prefix) const {
    if (back_.size() == 1) return std::format(R"({{"op":{},{}}})", json_text(ops_.front()), back_.front());
    std::string edits;
    for (std::size_t index = back_.size(); index-- > 0;) edits += std::format(R"({}{{"op":{},{}}})", edits.empty() ? "" : ",", json_text(ops_[index]), back_[index]);
    return std::format(R"({{"op":"{}.edit","edits":[{}]}})", prefix, edits);
}

namespace {

// One change a request of `<prefix>` asks, as `mlibs.xdef.tool` takes it; `said`: what was asked, for the answer.
std::expected<Changing::Done, std::string> one_change(Changing& changing, std::string_view prefix, const mlibs::json::Node& asked, std::string_view op, const Locate& locate) {
    using What = mlibs::xdef::Asked::What;
    if (!op.starts_with(std::format("{}.", prefix))) return std::unexpected(std::format("`{}` is no change of `{}`", op, prefix));
    const std::string_view verb = op.substr(prefix.size() + 1);
    mlibs::xdef::Asked change;
    if (const auto node = asked["node"].text()) {
        auto at = locate(*node);
        if (!at) return std::unexpected(at.error());
        change.address = std::move(at->address);
        change.pointer = std::move(at->pointer);
        if (const auto property = asked["property"].text(); property && verb == "set") change.pointer += "/" + *property;
    } else if (const auto file = asked["file"].text(); file && asked["pointer"].text()) {
        change.address = *file;
        change.pointer = *asked["pointer"].text();
    } else {
        return std::unexpected(std::format("`{}` needs `node` (and `property`), or `file` and `pointer`", op));
    }
    change.written = asked["written"].text().value_or("");
    const auto value = asked["value"];
    const Export* there = nullptr;
    for (const auto& one : changing.contents().exports)
        if (one.address == change.address) there = &one;
    if (!there) return std::unexpected(std::format("the project exports nothing at `{}`", change.address));
    const auto data = mlibs::json::Document::parse(there->data.json, change.address);
    const auto length_of = [&](std::string_view list) { return data ? static_cast<std::int64_t>(data->root().at(list).size()) : std::int64_t{0}; };
    if (verb == "set") {
        if (!value) return std::unexpected(std::format("`{}` needs `value` (null: an optional member taken out)", op));
        change.value = inline_text(value);
    } else if (verb == "insert") {
        if (!value) return std::unexpected(std::format("`{}` needs `value`: the item", op));
        if (const auto list = asked["list"].text(); list && asked["node"].text()) change.pointer += "/" + *list;
        change.what = What::insert;
        const std::int64_t length = length_of(change.pointer);
        change.index = static_cast<std::size_t>(std::clamp<std::int64_t>(asked["index"].integer().value_or(length), 0, length));
        change.value = inline_text(value);
    } else if (verb == "remove") {
        change.what = What::remove;
    } else if (verb == "move") {
        const auto index = asked["index"].integer();
        if (!index || *index < 0) return std::unexpected(std::format("`{}` needs `index`, 0 or more", op));
        change.what = What::move;
        change.index = static_cast<std::size_t>(*index);
    } else {
        return std::unexpected(std::format("`{}` is no change here", op));
    }
    return changing.change(std::move(change), prefix);
}

}  // namespace

namespace {

// The node and property one change writes (an export and a pointer: as the export's domain reads them).
std::optional<Design::Place> place_in(Project& project, const mlibs::json::Node& asked) {
    if (const auto node = asked["node"].text()) return Design::Place{.address = *node, .property = asked["property"].text().value_or(""), .reach = {}};
    const auto file = asked["file"].text(), pointer = asked["pointer"].text();
    const Project::Now* in = project.now();
    if (!file || !pointer || !in) return std::nullopt;
    for (const auto& one : in->contents.exports)
        if (one.address == *file)
            if (const Reader* reader = project.reader(one.data.kind); reader && reader->node) return reader->node(one, *pointer);
    return std::nullopt;
}

}  // namespace

std::optional<Design::Place> place_of(Project& project, std::string_view prefix, const Request& request) {
    // Only the writes of a node name a place: what else a subject does (hearing, seeing) is never held.
    constexpr std::array writes{".set", ".insert", ".remove", ".move"};
    if (!request.op.starts_with(prefix) || !std::ranges::contains(writes, std::string_view(request.op).substr(prefix.size()))) return std::nullopt;
    return place_in(project, request.document->root());
}

std::optional<std::vector<Design::Reached>> places_of(Project& project, std::string_view prefix, const Request& request) {
    if (request.op != std::format("{}.edit", prefix)) return std::nullopt;
    std::vector<Design::Reached> out;
    for (const auto& one : request["edits"].items())
        if (auto place = place_in(project, one)) out.push_back({.subject = {}, .place = std::move(*place)});
    return out;
}

void edit(Project& project, std::string_view prefix, std::string_view own, const Request& request, Answer& answer, const Locate& locate) {
    const std::string next = std::format("[{}]", way_out("the project as it is", std::format(R"({{"op":"tree","subject":{}}})", json_text(own))));
    const auto wrong = [&](const std::string& why) { answer.fail(openas::error_code::invalid_argument, why, openas::exit_code::failed, next); };
    const Project::Now* in = project.now();
    if (!in || !in->problem.empty()) return wrong(in ? in->problem : std::string("this directory is no project with content made in code"));
    Changing changing(project);
    std::string said;
    // Each item put in, taken out or moved, told as that node: a list's change is not read back from its values.
    std::vector<Changed> marks;
    std::vector<std::pair<std::string, std::string>> lists;  // the export and list pointer each was done in
    std::vector<std::pair<std::string, std::string>> asked_at;  // the export and pointer each was asked of
    const auto done = [&](const mlibs::json::Node& asked, std::string_view op) -> bool {
        const mlibs::ts::Contents before = changing.contents();
        auto made = one_change(changing, prefix, asked, op, locate);
        if (!made) {
            wrong(made.error());
            return false;
        }
        asked_at.emplace_back(made->change.address, made->change.pointer);
        if (const std::string_view verb = op.substr(prefix.size() + 1); verb != "set") {
            const std::string list = made->change.pointer.substr(0, made->change.pointer.rfind('/'));
            // The node: after an insert, where it went; before a removal or a move, where it was.
            const mlibs::ts::Contents& read = verb == "insert" ? changing.contents() : before;
            const auto one = std::ranges::find(read.exports, made->change.address, &Export::address);
            if (one != read.exports.end()) {
                const Reader* reader = project.reader(one->data.kind);
                Design::Place place = reader && reader->node ? reader->node(*one, made->change.pointer) : Design::Place{.address = tree_address(*one), .property = made->change.pointer, .reach = {}};
                marks.push_back({.subject = std::string(own), .export_address = made->change.address, .pointer = made->change.pointer, .kind = std::string(verb), .place = std::move(place)});
                lists.emplace_back(made->change.address, list + "/");
            }
        }
        said += std::format(R"({}{{"file":{},"pointer":{},"before":{},"value":{},"module":{}}})", said.empty() ? "" : ",", json_text(made->change.address), json_text(made->change.pointer),
                            made->change.was.empty() ? std::string("null") : made->change.was, made->value.empty() ? std::string("null") : made->value, json_text(made->module));
        return true;
    };
    if (request.op == std::format("{}.edit", prefix)) {
        const auto edits = request["edits"];
        if (!edits.is_array() || edits.size() == 0 || edits.size() > most_edits) return wrong(std::format("`edits` is 1 to {} changes", most_edits));
        for (const auto& one : edits.items())
            if (!done(one, one["op"].text().value_or(""))) return;
    } else if (!done(request.document->root(), request.op)) {
        return;
    }
    const std::string undo = changing.undo(prefix);
    auto changes = changing.keep();
    if (!changes) return answer.fail(openas::error_code::failed, changes.error());
    std::erase_if(*changes, [&](const Changed& change) {
        return change.subject == own && change.kind != "set" &&
               std::ranges::any_of(lists, [&](const auto& one) { return one.first == change.export_address && change.pointer.starts_with(one.second); });
    });
    changes->insert(changes->begin(), marks.begin(), marks.end());
    tell(answer, own, *changes);
    std::erase_if(*changes, [&](const Changed& change) {
        return change.subject == own && std::ranges::any_of(asked_at, [&](const auto& one) {
                   return one.first == change.export_address && (change.pointer == one.second || change.pointer.starts_with(one.second + "/"));
               });
    });
    std::string also;
    std::set<std::string> listed;
    for (const Changed& change : *changes)
        if (const std::string word = word_of(change); listed.insert(word).second)
            also += std::format("{}{}", also.empty() ? "" : ",", json_text(word));
    answer.undo(undo);
    answer.data(std::format(R"({{"changes":[{}],"also":[{}]}})", said, also));
    answer.result();
}

std::expected<std::string, std::string> apply_modules(Project& project, const std::map<std::string, std::string>& texts) {
    const auto now = project.modules();
    std::map<fs::path, std::optional<std::string>> differ;
    std::string changed, removed;
    for (const auto& [path, text] : texts) {
        const auto file = project.module_file(path);
        if (!file) return std::unexpected(std::format("{} is no module of this project", path));
        if (const auto was = now.find(path); was != now.end() && was->second == text) continue;
        if (project.text(*file) == text) continue;
        differ.emplace(*file, text);
        changed += std::format("{}{}", changed.empty() ? "" : ",", json_text(path));
    }
    // One of the project's that is not among them was not there.
    for (const auto& [path, text] : now)
        if (const auto file = texts.contains(path) ? std::nullopt : project.module_file(path)) {
            differ.emplace(*file, std::nullopt);
            removed += std::format("{}{}", removed.empty() ? "" : ",", json_text(path));
        }
    if (!differ.empty()) {
        auto contents = project.with(differ);
        if (!contents) return std::unexpected(contents.error());
        if (auto kept = project.keep(differ, std::move(*contents)); !kept) return std::unexpected(kept.error());
    }
    return std::format(R"({{"changed":[{}],"removed":[{}]}})", changed, removed);
}

Code::Code(std::shared_ptr<Project> project, bool keeps) : Carded<DesignSubject>(card), project_(std::move(project)), keeps_(keeps) {}

std::expected<Code::Worked, Code::Refused> Code::work(const Request& request) {
    const Project::Now* in = project_->now();
    if (!in || in->made.entries.empty())
        return std::unexpected(Refused{openas::error_code::failed, in ? in->problem : std::string("this directory is no project with content made in code (mcpp.toml's [package.metadata.openmui.entries])")});
    struct Edit {
        std::string file;
        std::optional<std::string> was;  // none: the whole module
        std::string now;
    };
    std::vector<Edit> edits;
    const auto read_edit = [&](const mlibs::json::Node& one) -> std::optional<std::string> {
        const auto file = one["file"].text(), was = one["was"].text(), now = one["now"].text();
        if (!file || !now || (one["was"] && !was)) return "each passage is {\"file\", \"was\", \"now\"}, strings (`was` left out: the whole module)";
        edits.push_back({*file, was, *now});
        return std::nullopt;
    };
    if (request.op == "code.edit") {
        const auto list = request["edits"];
        if (!list.is_array() || list.size() == 0 || list.size() > most_edits)
            return std::unexpected(Refused{openas::error_code::invalid_argument, std::format("`edits` is 1 to {} passages", most_edits)});
        for (const auto& one : list.items())
            if (auto why = read_edit(one)) return std::unexpected(Refused{openas::error_code::invalid_argument, *why});
    } else if (auto why = read_edit(request.document->root())) {
        return std::unexpected(Refused{openas::error_code::invalid_argument, *why});
    }
    Worked out;
    std::vector<std::string> undos;
    for (const auto& [name, was, now] : edits) {
        const auto file = project_->module_file(name);
        if (!file)
            return std::unexpected(Refused{openas::error_code::invalid_argument,
                                           std::format("`{}` is no module of this project: a .ts, .js or .json file below it, by its path from the root (`src/film.ts`)", name)});
        if (persons_own(*file)) return std::unexpected(Refused{openas::error_code::refused, persons_reason(name), name});
        const auto staged = out.texts.find(*file);
        const std::optional<std::string> current = staged != out.texts.end() ? staged->second : project_->text(*file);
        if (was ? *was == now : current && *current == now) return std::unexpected(Refused{openas::error_code::invalid_argument, std::format("{}: `now` is `was`, nothing to change", name), name});
        std::string after;
        std::size_t at = 0;
        if (!was) {
            if (!current) return std::unexpected(Refused{openas::error_code::not_found, std::format("there is no {}: a new file is written with `was` empty", name)});
            after = now;
        } else if (was->empty()) {
            if (current) return std::unexpected(Refused{openas::error_code::stale, std::format("{} is there already: name a passage of it in `was`", name), name});
            after = now;
            if (!out.fresh.contains(*file)) out.fresh.emplace(*file, true);
        } else {
            if (!current) return std::unexpected(Refused{openas::error_code::not_found, std::format("there is no {}: a new file is written with `was` empty", name)});
            const std::vector<std::size_t> places = places_in(*current, *was);
            if (places.size() != 1) {
                std::string lines;
                for (const std::size_t place : places | std::views::take(8)) lines += std::format("{}{}", lines.empty() ? "" : ", ", line_of(*current, place));
                return std::unexpected(Refused{places.empty() ? openas::error_code::stale : openas::error_code::invalid_argument,
                                               places.empty() ? std::format("`was` stands in {} 0 times: it may have changed since it was read", name)
                                                              : std::format("`was` stands in {} {} times (lines {}): give more of what is around it, so it stands once", name, places.size(), lines),
                                               name});
            }
            at = places.front();
            after = *current;
            after.replace(at, was->size(), now);
        }
        // What takes it back: the lines it changed, as they are after it, made what they were.
        if (was && was->empty()) {
            undos.push_back(write_request(name, after, ""));
        } else if (after.empty()) {
            undos.push_back(write_request(name, "", *current));
        } else if (!was) {
            undos.push_back(write_request(name, after, *current));
        } else {
            const auto [start, end] = lines_once(after, at, now.size());
            std::string back = after.substr(start, at - start);
            back += *was;
            back += after.substr(at + now.size(), end - (at + now.size()));
            undos.push_back(write_request(name, std::string_view(after).substr(start, end - start), back));
        }
        out.texts.insert_or_assign(*file, after.empty() ? std::nullopt : std::optional(std::move(after)));
    }
    auto contents = project_->with(out.texts);
    if (!contents) return std::unexpected(Refused{openas::error_code::invalid_argument, contents.error()});
    out.contents = std::move(*contents);
    out.changes = project_->changed(in->contents, out.contents);
    if (undos.size() == 1) {
        out.undo = std::format(R"({{"op":"code.write",{})", std::string_view(undos.front()).substr(1));
    } else {
        std::string back;
        for (const std::string& one : undos | std::views::reverse) back += (back.empty() ? "" : ",") + one;
        out.undo = std::format(R"({{"op":"code.edit","edits":[{}]}})", back);
    }
    return out;
}

std::expected<Code::Worked, Code::Refused> Code::worked(const Request& request) {
    (void)project_->now();
    std::string asked = request.op + request.document->root().dump();
    if (!held_ || asked != asked_ || on_ != project_->revision()) {
        auto made = work(request);
        held_ = std::move(made);
        asked_ = std::move(asked);
        on_ = project_->revision();
    }
    return *held_;
}

std::optional<Design::Place> Code::place_of(const Request&) const { return std::nullopt; }

std::optional<std::vector<Design::Reached>> Code::places_of(const Request& request) {
    if (request.op != "code.write" && request.op != "code.edit") return std::nullopt;
    const auto made = worked(request);
    if (!made) return std::nullopt;  // it refuses itself
    std::vector<Reached> out;
    const auto add = [&](std::string subject, std::string address, std::string property) {
        for (const Reached& one : out)
            if (one.subject == subject && one.place.address == address && one.place.property == property) return;
        out.push_back({.subject = std::move(subject), .place = {.address = std::move(address), .property = std::move(property), .reach = {}}});
    };
    for (const auto& [file, text] : made->texts) add({}, project_->module_path(file), {});
    for (const Changed& change : made->changes) {
        const auto one = std::ranges::find(made->contents.exports, change.export_address, &mlibs::ts::Export::address);
        if (one != made->contents.exports.end()) add({}, tree_address(*one), {});
        if (change.subject != "code") add(change.subject, change.place.address, change.place.property);
    }
    return out;
}

void Code::write(const Request& request, Answer& answer) {
    auto made = worked(request);
    held_.reset();
    if (!made) {
        const std::string next = made.error().file.empty()
                                     ? std::format("[{}]", way_out("the project's modules", R"({"op":"tree","subject":"code"})"))
                                     : std::format("[{}]", way_out("the module as it is", read_request(made.error().file)));
        return answer.fail(made.error().code, made.error().text, openas::exit_code::failed, next);
    }
    std::set<fs::path> were;
    for (const auto& [file, text] : made->texts)
        if (project_->text(file)) were.insert(file);
    if (auto kept = project_->keep(made->texts, std::move(made->contents)); !kept) return answer.fail(openas::error_code::failed, kept.error());
    std::string written;
    for (const auto& [file, text] : made->texts) {
        const std::string path = project_->module_path(file);
        written += std::format("{}{}", written.empty() ? "" : ",", json_text(path));
        if (!text) answer.changed(path, {}, "remove");
        else if (!were.contains(file)) answer.changed(path, {}, "insert");
        else answer.changed(path, "text", "set");
    }
    // Each export whose data changed, and each place in it: the domains' nodes told under their own subjects.
    std::map<std::string, std::string> exports;  // by address: its pointers
    for (const Changed& change : made->changes) {
        std::string& pointers = exports[change.export_address];
        pointers += std::format("{}{}", pointers.empty() ? "" : ",", json_text(change.pointer));
    }
    std::string also;
    for (const std::string& word : tell(answer, "code", made->changes)) also += std::format("{}{}", also.empty() ? "" : ",", json_text(word));
    std::string list;
    for (const auto& [address, pointers] : exports) list += std::format(R"({}{{"address":{},"at":[{}]}})", list.empty() ? "" : ",", json_text(address), pointers);
    answer.undo(made->undo);
    answer.data(std::format(R"({{"written":[{}],"exports":[{}],"also":[{}]}})", written, list, also));
    answer.result();
}

void Code::read(const Request& request, Answer& answer) {
    const std::string path = request["file"].text().value_or("");
    const auto file = project_->module_file(path);
    const auto text = file ? project_->text(*file) : std::nullopt;
    if (!text)
        return answer.fail(openas::error_code::not_found, std::format("there is no module `{}` here", path), openas::exit_code::failed,
                           std::format("[{}]", way_out("the project's modules", R"({"op":"tree","subject":"code"})")));
    std::vector<std::size_t> starts{0};
    for (std::size_t at = 0; at < text->size(); ++at)
        if ((*text)[at] == '\n' && at + 1 < text->size()) starts.push_back(at + 1);
    const auto lines = static_cast<std::int64_t>(starts.size());
    const std::int64_t from = std::clamp<std::int64_t>(request["from"].integer().value_or(1), 1, lines);
    const std::int64_t count = std::clamp<std::int64_t>(request["lines"].integer().value_or(lines), 0, lines - from + 1);
    const std::size_t start = starts[static_cast<std::size_t>(from - 1)];
    const std::size_t end = from - 1 + count < lines ? starts[static_cast<std::size_t>(from - 1 + count)] : text->size();
    answer.data(std::format(R"({{"file":{},"lines":{},"from":{},"text":{}}})", json_text(path), lines, from, json_text(std::string_view(*text).substr(start, end - start))));
    answer.result();
}

void Code::operate(std::string_view operation, const Request& request, Answer& answer) {
    if (operation == "code.read") return read(request, answer);
    if (operation == "code.write" || operation == "code.edit") return write(request, answer);
    answer.fail(openas::error_code::not_found, std::format("`{}` is no operation of `code`", operation));
}

std::uint64_t Code::state_hash() const { return project_->state(); }

std::expected<std::vector<DesignNode>, std::string> Code::children(std::string_view address) {
    const Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const auto modules = project_->modules();
    const auto exports_of = [&](std::string_view path) {
        std::vector<const mlibs::ts::Export*> out;
        for (const auto& one : in->contents.exports)
            if (project_->module_path(one.file) == path) out.push_back(&one);
        return out;
    };
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const auto& [path, text] : modules) out.push_back({.address = path, .kind = "module", .label = path, .children = exports_of(path).size()});
        return out;
    }
    if (modules.contains(std::string(address))) {
        for (const auto* one : exports_of(address))
            out.push_back({.address = tree_address(*one), .kind = "export", .label = std::format("{}: {}", one->name, one->data.kind), .children = 0});
        return out;
    }
    for (const auto& one : in->contents.exports)
        if (tree_address(one) == address) return out;
    return std::unexpected(std::format("no node `{}` here (ask `tree`)", address));
}

std::expected<std::vector<DesignProperty>, std::string> Code::properties(std::string_view address) {
    const Project::Now* in = project_->now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const auto modules = project_->modules();
    std::vector<DesignProperty> out;
    const auto add = [&](std::string name, ValueType type, std::string value) {
        out.push_back(DesignProperty{.name = std::move(name), .type = type, .value = std::move(value), .values = {}, .unit = {}, .minimum = {}, .maximum = {}, .write = {}, .computed = {}});
    };
    if (address.empty()) {
        if (!in->problem.empty()) add("problem", ValueType::text, json_text(in->problem));
        return out;
    }
    if (const auto found = modules.find(std::string(address)); found != modules.end()) {
        add("text", ValueType::text, json_text(found->second));
        // An editor writes it as `code.write` of the whole text: the one write path.
        out.back().write = std::format(R"({{"op":"code.write","file":{},"now":{{"$value":{{}}}}}})", json_text(address));
        add("lines", ValueType::integer, std::to_string(std::ranges::count(found->second, '\n')));
        return out;
    }
    for (const auto& one : in->contents.exports)
        if (tree_address(one) == address) {
            add("kind", ValueType::text, json_text(one.data.kind));
            add("value", ValueType::json, one.data.json.empty() ? std::string("null") : one.data.json);
            if (!one.problem.empty()) add("problem", ValueType::text, json_text(one.problem));
            return out;
        }
    return std::unexpected(std::format("no node `{}` here (ask `tree`)", address));
}

std::map<std::string, std::string> Code::texts() { return project_->modules(); }

std::expected<std::string, std::string> Code::apply(const std::map<std::string, std::string>& texts, Reason) { return apply_modules(*project_, texts); }

std::string Code::state() { return std::format("{:016x}", state_hash()); }

std::expected<std::shared_ptr<const mlibs::json::Document>, std::string> value_of(const mlibs::ts::Export& one) {
    if (!one.problem.empty()) return std::unexpected(std::format("{}: {}", one.address, one.problem));
    auto document = mlibs::json::Document::parse(one.data.json, one.address);
    if (!document) return std::unexpected(document.error().text());
    return std::make_shared<const mlibs::json::Document>(std::move(*document));
}

std::expected<const mlibs::ts::Export*, std::string> holder_of(Project& project, std::string_view address, const std::function<bool(std::string_view)>& of_kind) {
    const Project::Now* const in = project.now();
    if (!in) return std::unexpected(std::string("this directory is no project with content made in code"));
    const mlibs::ts::Export* best = nullptr;
    for (const auto& one : in->contents.exports)
        if (of_kind(one.data.kind) && (address == one.address || (address.starts_with(one.address) && address.size() > one.address.size() && address[one.address.size()] == '/')))
            if (!best || one.address.size() > best->address.size()) best = &one;
    if (!best) return std::unexpected(std::format("no node `{}` here (ask `tree`)", address));
    return best;
}

mlibs::xdef::Places places_of(Project& project) {
    const Project::Now& in = *project.now();
    return {in.made, in.contents, project.unwritten()};
}

std::vector<DesignProperty> problem_of(Project& project) {
    const Project::Now* const in = project.now();
    if (!in || in->problem.empty()) return {};
    return {{.name = "problem", .type = ValueType::text, .value = json_text(in->problem), .values = {}, .unit = {}, .minimum = {}, .maximum = {}, .write = {}, .computed = {}}};
}

}  // namespace meng::agent::documents::code
