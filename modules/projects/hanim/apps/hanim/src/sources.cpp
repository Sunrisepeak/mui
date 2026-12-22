// hanim.studio:sources (sources.cppm): animation documents as a design's sources.
module hanim.studio;

import std;
import meng.agent.documents;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.ts;
import hanim.timeline;

namespace hanim::studio {

namespace {

constexpr std::string_view suffix = ".animation.xdef.json";
constexpr int moments = 16;

std::string utf8_name(const std::filesystem::path& path) {
    const std::u8string text = path.filename().u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::string joined(const std::vector<std::string>& names) {
    std::string out = "[";
    for (const std::string& name : names) out += std::format("{}\"{}\"", out.size() > 1 ? "," : "", name);
    return out + "]";
}

}  // namespace

std::filesystem::path directory_of(std::filesystem::path given) {
    std::filesystem::path out = given.lexically_normal();
    if (!out.has_filename() && out.has_relative_path()) out = out.parent_path();  // `proj/` is `proj`
    return out;
}

// ── the writer ──────────────────────────────────────────────────────────────────────────────────────────────────

struct DocumentWrites::State {
    mutable std::mutex mutex;
    std::condition_variable_any wake;
    std::condition_variable done;
    std::map<std::filesystem::path, std::optional<std::string>> pending;  // the latest text a file is to have
    std::deque<std::filesystem::path> order;                                // the files, in the order written
    std::map<std::filesystem::path, std::string> failed;                    // a file whose last write failed: why
    std::size_t writing = 0;
};

DocumentWrites::DocumentWrites() : state_(std::make_shared<State>()) {
    writer_ = std::jthread([state = state_](std::stop_token stop) {
        std::unique_lock lock(state->mutex);
        while (true) {
            state->wake.wait(lock, stop, [&] { return !state->order.empty(); });
            if (state->order.empty()) return;  // stopped, nothing left
            const std::filesystem::path file = std::move(state->order.front());
            state->order.pop_front();
            const auto found = state->pending.find(file);
            if (found == state->pending.end()) {  // written already, by an earlier turn
                state->done.notify_all();
                continue;
            }
            const std::optional<std::string> text = found->second;
            ++state->writing;
            lock.unlock();
            std::string why;
            if (text) {
                if (auto written = mcpplibs::os::fs::write_atomic(file, *text); !written) why = written.error().message();
            } else {
                std::error_code error;
                std::filesystem::remove(file, error);
                if (error) why = error.message();
            }
            const bool kept = why.empty();
            lock.lock();
            --state->writing;
            if (kept) state->failed.erase(file);
            else state->failed.insert_or_assign(file, std::move(why));
            // Taken off unless a newer text came meanwhile (its turn is queued); one not written stays for its readers.
            if (const auto now = state->pending.find(file); kept && now != state->pending.end() && now->second == text) state->pending.erase(now);
            state->done.notify_all();
        }
    });
}

DocumentWrites::~DocumentWrites() {
    flush();
    writer_.request_stop();
}

void DocumentWrites::write(const std::filesystem::path& file, std::optional<std::string> text) {
    {
        const std::scoped_lock lock(state_->mutex);
        state_->pending.insert_or_assign(file, std::move(text));
        state_->order.push_back(file);
    }
    state_->wake.notify_one();
}

std::optional<std::string> DocumentWrites::read(const std::filesystem::path& file) const {
    {
        const std::scoped_lock lock(state_->mutex);
        if (const auto found = state_->pending.find(file); found != state_->pending.end()) return found->second;
    }
    auto text = mcpplibs::os::fs::read(file);
    return text ? std::optional<std::string>(std::move(*text)) : std::nullopt;
}

std::map<std::filesystem::path, std::optional<std::string>> DocumentWrites::pending(const std::filesystem::path& directory) const {
    std::map<std::filesystem::path, std::optional<std::string>> out;
    const std::scoped_lock lock(state_->mutex);
    for (const auto& [file, text] : state_->pending)
        if (file.parent_path() == directory) out.emplace(file, text);
    return out;
}

DocumentWrites::Waiting DocumentWrites::waiting() const {
    const std::scoped_lock lock(state_->mutex);
    Waiting out{.files = state_->pending.size(), .why = {}};
    if (!state_->failed.empty()) out.why = std::format("{}: {}", mcpplibs::os::fs::utf8(state_->failed.begin()->first.filename()), state_->failed.begin()->second);
    return out;
}

void DocumentWrites::flush() {
    std::unique_lock lock(state_->mutex);
    // Done when nothing is queued, nothing is being written, and what stays pending is only what could not be written.
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
}

std::expected<void, std::string> DocumentWrites::settle(const std::filesystem::path& directory) {
    std::unique_lock lock(state_->mutex);
    bool again = false;
    for (const auto& [file, why] : state_->failed)
        if (file.parent_path() == directory) state_->order.push_back(file), again = true;
    if (!again) return {};
    state_->wake.notify_one();  // the writer, in order with whatever is queued before
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
    for (const auto& [file, why] : state_->failed)
        if (file.parent_path() == directory)
            return std::unexpected(std::format("{} is not on disk yet ({}): readers have its latest text; it is written again with the next edit",
                                               mcpplibs::os::fs::utf8(file), why));
    return {};
}

// ── the sources ─────────────────────────────────────────────────────────────────────────────────────────────────

std::map<std::string, std::string> DocumentSources::texts() {
    // What waits is taken before the disk is read: the writer takes a text off what waits only once it is on disk,
    // so a write landing during the read is either in this list or already read. Taken after, such a write is in
    // neither — the read had the text before it (or, on Windows while the file is replaced, none).
    auto waiting = writes_ ? writes_->pending(directory_) : std::map<std::filesystem::path, std::optional<std::string>>{};
    std::map<std::string, std::string> out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error)) {
        const std::string name = utf8_name(entry.path());
        if (!entry.is_regular_file() || !name.ends_with(suffix)) continue;
        if (auto text = mcpplibs::os::fs::read(entry.path())) out.emplace(name, std::move(*text));
    }
    // What is written and not on disk yet is what the documents are.
    if (writes_)
        for (auto& [file, text] : waiting) {
            const std::string name = utf8_name(file);
            if (!name.ends_with(suffix)) continue;
            if (text) out.insert_or_assign(name, std::move(*text));
            else out.erase(name);
        }
    return out;
}

namespace {

// A file's name a document may give: beside it or below, none of its parts hidden or climbing out.
bool beside(std::string_view name) {
    if (name.empty() || name.front() == '/' || name.contains('\\') || name.contains(':')) return false;
    for (const auto part : std::views::split(name, '/'))
        if (const std::string_view word(part.begin(), part.end()); word.empty() || word.front() == '.') return false;
    return true;
}

}  // namespace

std::map<std::string, std::string> DocumentSources::files() {
    std::set<std::string> named;
    for (const auto& [file, text] : texts()) {
        const auto read = mlibs::json::Document::parse(text, file);
        if (!read) continue;
        for (const auto& node : read->root()["world"]["nodes"].items())
            if (auto mesh = node["mesh"]["gltf"].text(); mesh && beside(*mesh)) named.insert(std::move(*mesh));
    }
    // What a .gltf keeps in files of its own (its buffers, its images), beside it.
    for (const std::string& name : std::vector(named.begin(), named.end())) {
        if (!name.ends_with(".gltf")) continue;
        const auto text = mcpplibs::os::fs::read(directory_ / mcpplibs::os::fs::from_utf8(name));
        const auto read = text ? mlibs::json::Document::parse(*text, name) : std::expected<mlibs::json::Document, mlibs::json::Problem>(std::unexpect);
        if (!read) continue;
        const std::string folder = name.contains('/') ? name.substr(0, name.rfind('/') + 1) : std::string();
        for (const char* list : {"buffers", "images"})
            for (const auto& item : read->root()[list].items())
                if (const auto uri = item["uri"].text(); uri && !uri->starts_with("data:") && beside(folder + *uri)) named.insert(folder + *uri);
    }
    std::map<std::string, std::string> out;
    for (const std::string& name : named) {
        const auto file = directory_ / mcpplibs::os::fs::from_utf8(name);
        std::error_code error;
        const auto size = std::filesystem::file_size(file, error);
        const auto when = error ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(file, error);
        if (error) continue;  // named and not there: the document says so itself
        Hashed& known = hashed_[name];
        if (known.hash.empty() || known.size != size || known.when != when) {
            const auto bytes = mcpplibs::os::fs::read(file);
            if (!bytes) continue;
            known = {.size = size, .when = when, .hash = "sha256:" + mlibs::hash::sha256_hex(*bytes)};
        }
        out.emplace(name, known.hash);
    }
    return out;
}
std::expected<std::string, std::string> DocumentSources::file_bytes(std::string_view name) {
    // (What the documents name, and nothing else of the directory.)
    if (!files().contains(std::string(name))) return std::unexpected(std::format("no document names a file `{}`", name));
    auto bytes = mcpplibs::os::fs::read(directory_ / mcpplibs::os::fs::from_utf8(name));
    if (!bytes) return std::unexpected(std::format("`{}`: {}", name, bytes.error().message()));
    return std::string(std::move(*bytes));
}
std::expected<void, std::string> DocumentSources::bring_file(std::string_view name, std::string_view bytes) {
    if (!beside(name) || name.ends_with(suffix)) return std::unexpected(std::format("`{}` names no file beside the documents", name));
    const auto file = directory_ / mcpplibs::os::fs::from_utf8(name);
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (auto written = mcpplibs::os::fs::write_atomic(file, bytes); !written) return std::unexpected(std::format("`{}`: {}", name, written.error().message()));
    return {};
}

std::optional<std::string> DocumentSources::text(std::string_view name) const {
    if (!name.ends_with(suffix) || name.contains('/') || name.contains('\\')) return std::nullopt;
    const auto file = directory_ / mcpplibs::os::fs::from_utf8(name);
    // What is written and not on disk yet is what the document is.
    if (writes_) {
        auto waiting = writes_->pending(directory_);
        if (const auto found = waiting.find(file); found != waiting.end()) return std::move(found->second);
    }
    // The name as the directory has it, on every file system (one that ignores case too): its entries' names
    // compared, no file but this one read.
    std::error_code error;
    bool there = false;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error))
        if (utf8_name(entry.path()) == name) {
            there = entry.is_regular_file();
            break;
        }
    if (!there) return std::nullopt;
    auto text = mcpplibs::os::fs::read(file);
    return text ? std::optional<std::string>(std::move(*text)) : std::nullopt;
}

std::expected<std::string, std::string> DocumentSources::apply(const std::map<std::string, std::string>& texts, Reason) {
    // Checked whole first: what is written is only ever a design that reads.
    for (const auto& [path, text] : texts) {
        if (!path.ends_with(suffix) || path.contains('/') || path.contains('\\'))
            return std::unexpected(std::format("{} is no animation document of this directory (<name>{})", path, suffix));
        if (auto opened = Studio::open(text, directory_); !opened) return std::unexpected(std::format("{}: {}", path, to_text(opened.error())));
    }
    if (writes_)
        if (auto settled = writes_->settle(directory_); !settled) return std::unexpected(settled.error());
    const auto now = this->texts();
    std::vector<std::string> changed, removed;
    for (const auto& [path, text] : texts) {
        if (const auto there = now.find(path); there != now.end() && there->second == text) continue;
        const auto file = directory_ / mcpplibs::os::fs::from_utf8(path);
        if (writes_) writes_->write(file, text);  // in order with the edits before it
        else if (auto written = mcpplibs::os::fs::write_atomic(file, text); !written)
            return std::unexpected(std::format("{}: {}", path, written.error().message()));
        changed.push_back(path);
    }
    for (const auto& [path, text] : now) {
        if (texts.contains(path)) continue;
        const auto file = directory_ / mcpplibs::os::fs::from_utf8(path);
        if (writes_) writes_->write(file, std::nullopt);
        else {
            std::error_code error;
            std::filesystem::remove(file, error);
        }
        removed.push_back(path);
    }
    return std::format(R"({{"changed":{},"removed":{}}})", joined(changed), joined(removed));
}

namespace {

// A place in a document as the design service names it: the node a pointer is in and the rest of the pointer below it.
std::pair<std::string, std::string> place_of(std::string_view stem, const mlibs::json::Node& root, std::string_view pointer) {
    std::vector<std::string> words;
    if (!pointer.empty())
        for (const auto part : std::views::split(pointer.substr(1), '/')) words.emplace_back(part.begin(), part.end());
    const auto rest = [&](std::size_t from) {
        std::string out;
        for (std::size_t at = from; at < words.size(); ++at) out += std::format("{}{}", out.empty() ? "" : "/", words[at]);
        return out;
    };
    const auto index = [&](std::size_t at) -> std::optional<std::size_t> {
        std::size_t value = 0;
        const std::string& word = words[at];
        const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
        return error == std::errc{} && end == word.data() + word.size() && !word.empty() ? std::optional(value) : std::nullopt;
    };
    if (words.size() >= 2 && words[0] == "objects")
        if (const auto at = index(1); at && *at < root["objects"].size())
            return {std::format("{}/objects/{}", stem, root["objects"][*at]["id"].text().value_or(words[1])), rest(2)};
    if (words.size() >= 3 && words[0] == "world" && words[1] == "nodes")
        if (const auto at = index(2); at && *at < root["world"]["nodes"].size())
            return {std::format("{}/world/{}", stem, root["world"]["nodes"][*at]["id"].text().value_or(words[2])), rest(3)};
    if (!words.empty() && words[0] == "program") {
        std::string address = std::format("{}/program", stem);
        std::size_t at = 1;
        for (;;) {
            if (at + 1 < words.size() && words[at] == "items" && index(at + 1)) {
                address += "/" + words[at + 1];
                at += 2;
            } else if (at < words.size() && words[at] == "item") {
                address += "/0";
                ++at;
            } else {
                break;
            }
        }
        return {address, rest(at)};
    }
    return {std::string(stem), rest(0)};
}

}  // namespace

std::optional<std::expected<meng::agent::Merged, std::string>> DocumentSources::merge(const std::map<std::string, std::string>& base,
                                                                                   const std::map<std::string, std::string>& ours,
                                                                                   const std::map<std::string, std::string>& theirs) {
    meng::agent::Merged out;
    std::set<std::string> files;
    for (const auto& [path, text] : ours) files.insert(path);
    for (const auto& [path, text] : theirs) files.insert(path);
    for (const std::string& file : files) {
        const auto was = base.find(file), mine = ours.find(file), yours = theirs.find(file);
        const std::string stem = file.ends_with(suffix) ? file.substr(0, file.size() - suffix.size()) : file;
        // A document one side has alone: added there, or taken out on the other side as it was.
        if (mine == ours.end() || yours == theirs.end()) {
            const bool kept = mine != ours.end();
            const std::string& present = kept ? mine->second : yours->second;
            if (was == base.end()) {
                out.texts.emplace(file, present);
            } else if (was->second != present) {  // changed on one side, taken out on the other: ours kept
                out.conflicts.push_back({.address = stem, .property = {}, .base = "null", .ours = "null", .theirs = "null", .take_theirs = {}});
                if (kept) out.texts.emplace(file, present);
            }
            continue;
        }
        if (mine->second == yours->second || (was != base.end() && was->second == yours->second)) {
            out.texts.emplace(file, mine->second);
            continue;
        }
        if (was != base.end() && was->second == mine->second) {
            out.texts.emplace(file, yours->second);
            continue;
        }
        auto first = mlibs::json::Document::parse(was == base.end() ? std::string_view("{}") : std::string_view(was->second), file);
        auto second = mlibs::json::Document::parse(mine->second, file);
        auto third = mlibs::json::Document::parse(yours->second, file);
        if (!first || !second || !third) return std::unexpected(std::format("{} does not read in each state", file));
        const mlibs::json::ThreeWay merged = mlibs::json::merge(first->root(), second->root(), third->root());
        std::string text = mine->second;
        for (const mlibs::json::Edit& change : merged.edits) {
            const auto edited = change.kind == mlibs::json::Edit::Kind::set      ? meng::agent::documents::assign(text, change.pointer, change.value)
                                : change.kind == mlibs::json::Edit::Kind::insert ? mlibs::ts::source::insert(text, change.pointer, change.index, change.value)
                                                                                 : mlibs::ts::source::remove(text, change.pointer);
            if (!edited) return std::unexpected(std::format("{}: {} at {}", file, edited.error(), change.pointer));
            text = std::move(*edited);
        }
        for (const mlibs::json::Conflict& conflict : merged.conflicts) {
            const auto [address, property] = place_of(stem, conflict.in_theirs ? third->root() : second->root(), conflict.pointer);
            const std::string value = conflict.theirs.empty() ? std::string("null") : conflict.theirs;
            out.conflicts.push_back({.address = address,
                                     .property = property,
                                     .base = conflict.base.empty() ? std::string("null") : conflict.base,
                                     .ours = conflict.ours.empty() ? std::string("null") : conflict.ours,
                                     .theirs = value,
                                     .take_theirs = conflict.in_theirs || conflict.pointer.empty()
                                                        ? std::string()
                                                        : std::format(R"({{"op":"document.set","file":{},"pointer":{},"value":{}}})", mlibs::json::quote(file),
                                                                      mlibs::json::quote(conflict.pointer), value)});
        }
        // What is kept reads and opens, as an edit's does.
        if (auto opened = Studio::open(text, directory_); !opened) return std::unexpected(std::format("{} merged: {}", file, to_text(opened.error())));
        out.texts.emplace(file, std::move(text));
    }
    return out;
}

std::string DocumentSources::state() {
    mlibs::hash::Fnv1a hash;
    for (const auto& [path, text] : texts()) {
        hash.str(path);
        auto studio = Studio::open(text, directory_);
        if (!studio) {
            hash.str("does not read");
            continue;
        }
        double length = studio->duration().count();
        if (!std::isfinite(length)) length = 10;
        hash.f64(length);
        for (int moment = 0; moment < moments; ++moment) {
            const seconds at{length * moment / (moments - 1)};
            auto objects = studio->state(at);
            if (!objects) continue;
            for (const ObjectState& object : *objects) {
                hash.str(object.id).byte(object.drawn ? 1 : 0).f64(object.position.x).f64(object.position.y).f64(object.scale.x).f64(object.scale.y);
                hash.f64(object.rotation).f64(object.opacity);
                if (object.fill) hash.f32(object.fill->r).f32(object.fill->g).f32(object.fill->b).f32(object.fill->a);
            }
            // The world's: where each node is, and each joint of a character.
            const auto placed = [&](std::string_view name, const Placement& at) {
                hash.str(name).f32(at.translation.x).f32(at.translation.y).f32(at.translation.z);
                hash.f32(at.rotation.x).f32(at.rotation.y).f32(at.rotation.z).f32(at.rotation.w).f32(at.scale.x).f32(at.scale.y).f32(at.scale.z);
            };
            if (const auto nodes = studio->world_nodes(at))
                for (const Studio::NodePlace& node : *nodes) placed(node.node, node.world);
            if (const auto characters = studio->characters(at))
                for (const Studio::CharacterState& character : *characters)
                    for (const auto& joint : character.joints) placed(joint.name, joint.world);
        }
    }
    return std::format("{:016x}", hash.value());
}

std::expected<std::string, std::string> Studio::text_of(const std::filesystem::path& file) {
    if (file.filename().generic_u8string().ends_with(u8".xdef.ts")) {
        std::vector<mlibs::ts::DefinedKind> kinds;
        for (const auto kind : hanim::timeline::define_kinds) kinds.push_back({kind, 1});
        auto data = mlibs::ts::evaluate(file, {.modules = {{"hanim/define", mlibs::ts::define_module(kinds)}}});
        if (!data) return std::unexpected(data.error().text());
        if (data->kind != "animation") return std::unexpected(std::format("it defines a {}, not an animation (defineAnimation from \"hanim/define\")", data->kind));
        return data->snapshot();
    }
    auto text = mcpplibs::os::fs::read(file);
    if (!text) return std::unexpected(text.error().message());
    return std::move(*text);
}

}  // namespace hanim::studio
