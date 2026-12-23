// meng.agent.documents:files — see files.cppm.
module meng.agent.documents;

import std;
import mlibs.quote;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;

namespace meng::agent::documents {

namespace {

namespace os = mcpplibs::os;

// Whether a file is in the directory or below it, whatever way each was spelt.
bool below(const std::filesystem::path& file, const std::filesystem::path& directory) {
    const auto rest = file.lexically_normal().lexically_relative(directory_of(directory));
    return !rest.empty() && *rest.begin() != "..";
}
// Whether it is the directory's own.
bool own(const std::filesystem::path& file, const std::filesystem::path& directory) { return directory_of(file.parent_path()) == directory_of(directory); }

std::string list_of(const std::vector<std::string>& names) {
    std::string out = "[";
    for (const std::string& name : names) out += (out.size() > 1 ? "," : "") + mlibs::quote::json(name);
    return out + "]";
}

}  // namespace

std::uint64_t text_hash(std::string_view text) { return mlibs::hash::fnv1a(text); }

bool below(std::string_view path) {
    if (path.empty() || path.contains('\\') || path.contains(':')) return false;
    for (const auto part : std::views::split(path, '/'))
        if (const std::string_view word(part.begin(), part.end()); word.empty() || word == "." || word == "..") return false;
    return true;
}

bool Moves::moving(std::string_view of, double at, double now) {
    Last& last = last_[std::string(of)];
    if (last.at && *last.at != at) last.moved = now;
    last.at = at;
    return last.moved && now - *last.moved < 0.3;
}

std::filesystem::path directory_of(std::filesystem::path given) {
    std::filesystem::path out = given.lexically_normal();
    if (!out.has_filename() && out.has_relative_path()) out = out.parent_path();  // `proj/` is `proj`
    return out;
}

std::expected<std::string, std::string> read_through(const Writes* writes, const std::filesystem::path& file) {
    if (writes) {
        auto text = writes->read(file);
        if (!text) return std::unexpected(std::string("it is not there"));
        return std::move(*text);
    }
    auto text = os::fs::read(file);
    if (!text) return std::unexpected(text.error().message());
    return std::string(std::move(*text));
}

std::expected<void, std::string> write_through(Writes* writes, const std::filesystem::path& file, std::string_view text) {
    if (writes) writes->write(file, std::string(text));
    else if (auto written = os::fs::write_atomic(file, text); !written) return std::unexpected(written.error().message());
    return {};
}

// ── written behind ──

struct Writes::State {
    mutable std::mutex mutex;
    std::condition_variable_any wake;
    std::condition_variable done;
    std::map<std::filesystem::path, std::optional<std::string>> pending;  // the latest text a file is to have
    std::deque<std::filesystem::path> order;                                // the files, in the order written
    std::map<std::filesystem::path, std::string> failed;                    // a file whose last write failed: why
    std::size_t writing = 0;
};

Writes::Writes() : state_(std::make_shared<State>()) {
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
                if (auto written = os::fs::write_atomic(file, *text); !written) why = written.error().message();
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

Writes::~Writes() {
    flush();
    writer_.request_stop();
}

void Writes::write(const std::filesystem::path& given, std::optional<std::string> text) {
    const std::filesystem::path file = given.lexically_normal();
    {
        const std::scoped_lock lock(state_->mutex);
        state_->pending.insert_or_assign(file, std::move(text));
        state_->order.push_back(file);
    }
    state_->wake.notify_one();
}

std::optional<std::string> Writes::read(const std::filesystem::path& given) const {
    const std::filesystem::path file = given.lexically_normal();
    {
        const std::scoped_lock lock(state_->mutex);
        if (const auto found = state_->pending.find(file); found != state_->pending.end()) return found->second;
    }
    auto text = os::fs::read(file);
    return text ? std::optional<std::string>(std::move(*text)) : std::nullopt;
}

std::map<std::filesystem::path, std::optional<std::string>> Writes::pending(const std::filesystem::path& directory) const {
    std::map<std::filesystem::path, std::optional<std::string>> out;
    const std::scoped_lock lock(state_->mutex);
    for (const auto& [file, text] : state_->pending)
        if (below(file, directory)) out.emplace(file, text);
    return out;
}

Writes::Waiting Writes::waiting() const {
    const std::scoped_lock lock(state_->mutex);
    Waiting out{.files = state_->pending.size(), .why = {}};
    if (!state_->failed.empty()) out.why = std::format("{}: {}", os::fs::utf8(state_->failed.begin()->first.filename()), state_->failed.begin()->second);
    return out;
}

void Writes::flush() {
    std::unique_lock lock(state_->mutex);
    // Done when nothing is queued, nothing is being written, and what stays pending is only what could not be written.
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
}

std::expected<void, std::string> Writes::settle(const std::filesystem::path& directory) {
    std::unique_lock lock(state_->mutex);
    bool again = false;
    for (const auto& [file, why] : state_->failed)
        if (below(file, directory)) state_->order.push_back(file), again = true;
    if (!again) return {};
    state_->wake.notify_one();  // the writer, in order with whatever is queued before
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
    for (const auto& [file, why] : state_->failed)
        if (below(file, directory))
            return std::unexpected(std::format("{} is not on disk yet ({}): readers have its latest text; it is written again with the next edit",
                                               os::fs::utf8(file), why));
    return {};
}

// ── a folder ──

bool Folder::takes(std::string_view name) const { return below(name) && !name.contains('/') && holds(name); }

std::vector<std::string> Folder::names() const {
    std::set<std::string> out;
    if (fixed) {
        for (const auto& [name, text] : *fixed)
            if (holds(name)) out.insert(name);
    } else {
        const auto waiting = writes ? writes->pending(directory) : std::map<std::filesystem::path, std::optional<std::string>>{};
        std::error_code error;
        for (std::filesystem::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error))
            if (std::error_code other; entry->is_regular_file(other))
                if (std::string name = os::fs::utf8(entry->path().filename()); holds(name)) out.insert(std::move(name));
        for (const auto& [file, text] : waiting) {
            std::string name = os::fs::utf8(file.filename());
            if (!own(file, directory) || !holds(name)) continue;
            if (text) out.insert(std::move(name));
            else out.erase(name);
        }
    }
    return {out.begin(), out.end()};
}

std::map<std::string, std::string> Folder::texts() const {
    if (fixed) return *fixed;
    // What waits is taken before the disk is read: the writer takes a text off what waits only once it is on disk,
    // so a write landing during the read is either in this list or already read. Taken after, such a write is in
    // neither — the read had the text before it (or, on Windows while the file is replaced, none).
    auto waiting = writes ? writes->pending(directory) : std::map<std::filesystem::path, std::optional<std::string>>{};
    std::map<std::string, std::string> out;
    std::error_code error;
    for (std::filesystem::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error)) {
        const std::string name = os::fs::utf8(entry->path().filename());
        if (std::error_code other; !entry->is_regular_file(other) || !holds(name)) continue;
        if (auto text = os::fs::read(entry->path())) out.emplace(name, std::move(*text));
    }
    for (auto& [file, text] : waiting) {
        const std::string name = os::fs::utf8(file.filename());
        if (!own(file, directory) || !holds(name)) continue;
        if (text) out.insert_or_assign(name, std::move(*text));
        else out.erase(name);
    }
    return out;
}

std::optional<std::string> Folder::text(std::string_view name) const {
    if (!takes(name)) return std::nullopt;
    if (fixed) {
        const auto found = fixed->find(std::string(name));
        return found == fixed->end() ? std::nullopt : std::optional(found->second);
    }
    const auto file = directory / os::fs::from_utf8(name);
    if (writes) {
        auto waiting = writes->pending(directory);
        if (const auto found = waiting.find(file.lexically_normal()); found != waiting.end()) return std::move(found->second);
    }
    // The name as the directory has it, on every file system (one that ignores case too): its entries' names
    // compared, no file but this one read.
    std::error_code error;
    bool there = false;
    for (std::filesystem::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error))
        if (os::fs::utf8(entry->path().filename()) == name) {
            std::error_code other;
            there = entry->is_regular_file(other);
            break;
        }
    if (!there) return std::nullopt;
    auto text = os::fs::read(file);
    return text ? std::optional<std::string>(std::move(*text)) : std::nullopt;
}

std::expected<void, std::string> Folder::put(std::string_view name, std::string_view text) {
    if (!takes(name)) return std::unexpected(std::format("{} is not a file of this folder", name));
    if (fixed) {
        fixed->insert_or_assign(std::string(name), std::string(text));
        return {};
    }
    if (auto written = write_through(writes, directory / os::fs::from_utf8(name), text); !written)
        return std::unexpected(std::format("{}: {}", name, written.error()));
    return {};
}

std::expected<std::string, std::string> Folder::apply(const std::map<std::string, std::string>& given) {
    if (writes && !fixed)
        if (auto settled = writes->settle(directory); !settled) return std::unexpected(settled.error());
    const auto now = texts();
    std::vector<std::string> changed, removed;
    for (const auto& [name, text] : now) {
        if (given.contains(name)) continue;
        if (!fixed) {
            const auto file = directory / os::fs::from_utf8(name);
            if (writes) writes->write(file, std::nullopt);
            else {
                std::error_code error;
                std::filesystem::remove(file, error);
            }
        }
        removed.push_back(name);
    }
    for (const auto& [name, text] : given) {
        if (!takes(name)) continue;
        if (const auto there = now.find(name); there != now.end() && there->second == text) continue;
        if (!fixed)
            if (auto written = write_through(writes, directory / os::fs::from_utf8(name), text); !written)  // in order with the edits before it
                return std::unexpected(std::format("{}: {}", name, written.error()));
        changed.push_back(name);
    }
    if (fixed) fixed = given;
    return std::format(R"({{"changed":{},"removed":{}}})", list_of(changed), list_of(removed));
}

std::uint64_t Folder::hash() const {
    if (directory.empty() && !fixed) return 0;
    mlibs::hash::Fnv1a hash;
    for (const auto& [name, text] : texts()) hash.str(name).str(text);
    return hash.value();
}

// ── a file's hash ──

std::optional<std::string> FileHashes::of(const std::filesystem::path& file) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error) return std::nullopt;
    const auto when = std::filesystem::last_write_time(file, error);
    if (error) return std::nullopt;
    One& known = known_[file];
    if (known.hash.empty() || known.size != size || known.when != when) {
        const auto bytes = os::fs::read(file);
        if (!bytes) return std::nullopt;
        known = {.size = size, .when = when, .hash = "sha256:" + mlibs::hash::sha256_hex(*bytes)};
    }
    return known.hash;
}

}  // namespace meng::agent::documents
