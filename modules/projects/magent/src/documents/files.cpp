// meng.agent.documents:files — see files.cppm.
module meng.agent.documents;

import std;
import mlibs.quote;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.log;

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

namespace {

// A file's size and time (none: it is not there), and whether a text read now is it for sure as long as both stay.
struct Stamp {
    std::uintmax_t size = 0;
    std::filesystem::file_time_type when;
    bool sure = false;
};
std::optional<Stamp> stamp_of(const std::filesystem::path& file) {
    std::error_code error;
    Stamp out;
    out.size = std::filesystem::file_size(os::fs::extended(file), error);
    if (error) return std::nullopt;
    out.when = std::filesystem::last_write_time(os::fs::extended(file), error);
    if (error) return std::nullopt;
    out.sure = std::filesystem::file_time_type::clock::now() - out.when > std::chrono::seconds(2);
    return out;
}

}  // namespace

namespace {
thread_local std::uint64_t look_here = 0;
std::atomic<std::uint64_t> looks{0};
}  // namespace

Look::Look(std::uint64_t resumed) noexcept : before_(look_here) {
    if (look_here == 0) look_here = resumed != 0 && looks.load() == resumed ? resumed : ++looks;  // (one within another is the outer one)
}
Look::~Look() {
    if (before_ == 0) look_here = 0;
}
std::uint64_t Look::here() noexcept { return look_here; }
void Look::again() noexcept {
    const std::uint64_t next = ++looks;
    if (look_here != 0) look_here = next;
}

std::shared_ptr<const DiskText> DiskTexts::text(const std::filesystem::path& file) {
    const std::uint64_t look = Look::here();
    if (look != 0) {
        const std::scoped_lock lock(mutex_);
        if (const auto found = known_.find(file); found != known_.end() && found->second.look == look) return found->second.text;
    }
    // The stamp before the text: a write between the two leaves another stamp for the next look.
    const auto stamp = stamp_of(file);
    const std::scoped_lock lock(mutex_);
    ++asked_;
    const auto found = known_.find(file);
    if (found != known_.end()) {
        if (stamp && found->second.size == stamp->size && found->second.when == stamp->when) {
            found->second.look = look;
            return found->second.text;
        }
        held_ -= found->second.text->text.size();
        known_.erase(found);
    }
    if (!stamp) return nullptr;
    auto read = os::fs::read(file);
    ++reads_;
    if (!read) return nullptr;
    const std::uint64_t hash = text_hash(*read);
    const auto text = std::make_shared<const DiskText>(DiskText{.text = std::string(std::move(*read)), .hash = hash});
    const bool stands = stamp->sure && text->text.size() == stamp->size;  // else it is this look's alone
    if ((stands || look != 0) && text->text.size() <= most_ / 4) {
        if (held_ + text->text.size() > most_) known_.clear(), held_ = 0;
        held_ += text->text.size();
        known_.emplace(file, One{.size = stamp->size, .when = stands ? stamp->when : std::filesystem::file_time_type::min(), .text = text, .look = look});
    }
    return text;
}
void DiskTexts::written(const std::filesystem::path& file) {
    const std::scoped_lock lock(mutex_);
    if (const auto found = known_.find(file); found != known_.end()) found->second.look = 0;
}
std::uint64_t DiskTexts::asked() const {
    const std::scoped_lock lock(mutex_);
    return asked_;
}
std::uint64_t DiskTexts::reads() const {
    const std::scoped_lock lock(mutex_);
    return reads_;
}
DiskTexts& disk_texts() {
    static DiskTexts texts;
    return texts;
}

std::expected<std::string, std::string> read_through(const Writes* writes, const std::filesystem::path& file) {
    if (writes) {
        auto text = writes->read(file);
        if (!text) return std::unexpected(std::string("it is not there"));
        return std::move(*text);
    }
    if (const auto text = disk_texts().text(file)) return text->text;
    const auto read = os::fs::read(file);  // why it does not read
    return read ? std::expected<std::string, std::string>(std::string(*read)) : std::unexpected(read.error().message());
}

std::optional<std::uint64_t> hash_through(const Writes* writes, const std::filesystem::path& file) {
    if (writes) return writes->hash(file);
    const auto text = disk_texts().text(file);
    return text ? std::optional(text->hash) : std::nullopt;
}

std::expected<void, std::string> write_through(Writes* writes, const std::filesystem::path& file, std::string_view text) {
    if (std::error_code error; file.has_parent_path()) std::filesystem::create_directories(os::fs::extended(file.parent_path()), error);  // (the write says what is wrong with it)
    if (writes) writes->write(file, std::string(text));
    else if (auto written = os::fs::write_atomic(file, text); !written) return std::unexpected(written.error().message());
    disk_texts().written(file);
    Look::again();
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

    void next(std::unique_lock<std::mutex>& lock);
    // What waits is written: by the thread of its own, told here; in a page, which has none, at once.
    void go_on(std::unique_lock<std::mutex>& lock) {
        if constexpr (os::is_emscripten)
            while (!order.empty()) next(lock);
        else wake.notify_one();
    }
};

// The first file that waits, written; the lock is let go meanwhile.
void Writes::State::next(std::unique_lock<std::mutex>& lock) {
    const std::filesystem::path file = std::move(order.front());
    order.pop_front();
    const auto found = pending.find(file);
    if (found == pending.end()) {  // written already, by an earlier turn
        done.notify_all();
        return;
    }
    const std::optional<std::string> text = found->second;
    ++writing;
    lock.unlock();
    std::string why;
    if (text) {
        if (auto written = os::fs::write_atomic(file, *text); !written) why = written.error().message();
    } else {
        std::error_code error;
        std::filesystem::remove(os::fs::extended(file), error);
        if (error) why = error.message();
    }
    const bool kept = why.empty();
    disk_texts().written(file);  // before its readers are sent to the disk
    lock.lock();
    --writing;
    if (kept) failed.erase(file);
    else failed.insert_or_assign(file, std::move(why));
    // Taken off unless a newer text came meanwhile (its turn is queued); one not written stays for its readers.
    if (const auto now = pending.find(file); kept && now != pending.end() && now->second == text) pending.erase(now);
    done.notify_all();
}

Writes::Writes() : state_(std::make_shared<State>()) {
    if constexpr (os::is_emscripten) return;
    writer_ = std::jthread([state = state_](std::stop_token stop) {
        std::unique_lock lock(state->mutex);
        while (true) {
            state->wake.wait(lock, stop, [&] { return !state->order.empty(); });
            if (state->order.empty()) return;  // stopped, nothing left
            state->next(lock);
        }
    });
}

Writes::~Writes() {
    flush();
    {
        const std::scoped_lock lock(state_->mutex);
        for (const auto& [file, why] : state_->failed) mlibs::log::warn("{} is not on disk, and its latest text goes with this program: {}", os::fs::utf8(file), why);
    }
    writer_.request_stop();
}

void Writes::write(const std::filesystem::path& given, std::optional<std::string> text) {
    const std::filesystem::path file = given.lexically_normal();
    {
        std::unique_lock lock(state_->mutex);
        state_->pending.insert_or_assign(file, std::move(text));
        state_->order.push_back(file);
        state_->go_on(lock);
    }
    Look::again();
}

std::optional<std::string> Writes::read(const std::filesystem::path& given) const {
    const std::filesystem::path file = given.lexically_normal();
    {
        const std::scoped_lock lock(state_->mutex);
        if (const auto found = state_->pending.find(file); found != state_->pending.end()) return found->second;
    }
    const auto text = disk_texts().text(file);
    return text ? std::optional<std::string>(text->text) : std::nullopt;
}

std::optional<std::uint64_t> Writes::hash(const std::filesystem::path& file) const {
    {
        const std::scoped_lock lock(state_->mutex);
        if (const auto found = state_->pending.find(file); found != state_->pending.end()) return found->second ? std::optional(text_hash(*found->second)) : std::nullopt;
    }
    const auto text = disk_texts().text(file);
    return text ? std::optional(text->hash) : std::nullopt;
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
    // What failed before is tried once more, in order with whatever is queued.
    for (const auto& [file, why] : state_->failed) state_->order.push_back(file);
    if (!state_->failed.empty()) state_->go_on(lock);
    // Done when nothing is queued, nothing is being written, and what stays pending is only what could not be written.
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
}

std::expected<void, std::string> Writes::settle(const std::filesystem::path& directory) {
    std::unique_lock lock(state_->mutex);
    bool again = false;
    for (const auto& [file, why] : state_->failed)
        if (below(file, directory)) state_->order.push_back(file), again = true;
    if (!again) return {};
    state_->go_on(lock);  // the writer, in order with whatever is queued before
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
    for (const auto& [file, why] : state_->failed)
        if (below(file, directory))
            return std::unexpected(std::format("{} is not on disk yet ({}): readers have its latest text; it is written again with the next edit",
                                               os::fs::utf8(file), why));
    return {};
}

// ── a folder ──

namespace {

// Whether a directory is a project: what it declares is in its `data/` too (D-422).
bool project(const std::filesystem::path& directory) {
    std::error_code error;
    return std::filesystem::is_regular_file(os::fs::extended(directory / "mcpp.toml"), error);
}
// Where a folder's files are, the first of a name being it.
std::vector<std::filesystem::path> places(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> out{directory};
    if (project(directory)) out.push_back(directory / "data");
    return out;
}

// Every file of a kind there, once a name: `take` gets its name and where it is; those waiting to be written with their
// text (none: to be taken away, which no `take` hears of).
void each_file(const Folder& folder, const auto& take) {
    // What waits is taken before the disk is read: the writer takes a text off what waits only once it is on disk, so a
    // write landing during the read is either in this list or already read. Taken after, such a write is in neither — the
    // read had the text before it (or, on Windows while the file is replaced, none).
    auto waiting = folder.writes ? folder.writes->pending(folder.directory) : std::map<std::filesystem::path, std::optional<std::string>>{};
    std::set<std::string> seen;
    for (const std::filesystem::path& place : places(folder.directory)) {
        std::map<std::string, std::optional<std::string>*> unwritten;
        for (auto& [file, text] : waiting)
            if (std::string name = os::fs::utf8(file.filename()); own(file, place) && folder.holds(name)) unwritten.emplace(std::move(name), &text);
        std::error_code error;
        for (std::filesystem::directory_iterator entry(os::fs::extended(place), error), end; !error && entry != end; entry.increment(error)) {
            std::string name = os::fs::utf8(entry->path().filename());
            if (std::error_code other; !entry->is_regular_file(other) || !folder.holds(name) || unwritten.contains(name)) continue;
            if (seen.insert(name).second) take(name, place / entry->path().filename(), nullptr);
        }
        for (const auto& [name, text] : unwritten)
            if (*text && seen.insert(name).second) take(name, place / os::fs::from_utf8(name), text);
    }
}

// Where each of a folder's files is, by its name as the directories have it, on every file system (one that ignores case
// too).
std::map<std::string, std::filesystem::path, std::less<>> found_in(const Folder& folder) {
    std::map<std::string, std::filesystem::path, std::less<>> out;
    each_file(folder, [&](const std::string& name, const std::filesystem::path& file, std::optional<std::string>*) { out.emplace(name, file); });
    return out;
}
// Where a new one goes.
std::filesystem::path home_of(const std::filesystem::path& directory) { return project(directory) ? directory / "data" : directory; }

}  // namespace

bool Folder::takes(std::string_view name) const { return below(name) && !name.contains('/') && holds(name); }

std::filesystem::path Folder::file(std::string_view name) const {
    const auto there = found_in(*this);
    const auto found = there.find(name);
    return found != there.end() ? found->second : home_of(directory) / os::fs::from_utf8(name);
}

std::vector<std::string> Folder::names() const {
    std::set<std::string> out;
    if (fixed) {
        for (const auto& [name, text] : *fixed)
            if (holds(name)) out.insert(name);
    } else {
        each_file(*this, [&](std::string name, const std::filesystem::path&, std::optional<std::string>*) { out.insert(std::move(name)); });
    }
    return {out.begin(), out.end()};
}

std::map<std::string, std::string> Folder::texts() const {
    if (fixed) return *fixed;
    std::map<std::string, std::string> out;
    each_file(*this, [&](std::string name, const std::filesystem::path& file, std::optional<std::string>* waiting) {
        if (waiting) out.emplace(std::move(name), std::move(**waiting));
        else if (const auto text = disk_texts().text(file)) out.emplace(std::move(name), text->text);
    });
    return out;
}

std::optional<std::string> Folder::text(std::string_view name) const {
    if (!takes(name)) return std::nullopt;
    if (fixed) {
        const auto found = fixed->find(std::string(name));
        return found == fixed->end() ? std::nullopt : std::optional(found->second);
    }
    std::optional<std::string> out;
    each_file(*this, [&](const std::string& each, const std::filesystem::path& file, std::optional<std::string>* waiting) {
        if (each != name) return;
        if (waiting) out = std::move(**waiting);
        else if (const auto text = disk_texts().text(file)) out = text->text;
    });
    return out;
}

std::expected<void, std::string> Folder::put(std::string_view name, std::string_view text) {
    if (!takes(name)) return std::unexpected(std::format("{} is not a file of this folder", name));
    if (fixed) {
        fixed->insert_or_assign(std::string(name), std::string(text));
        return {};
    }
    if (auto written = write_through(writes, file(name), text); !written) return std::unexpected(std::format("{}: {}", name, written.error()));
    return {};
}

std::expected<std::string, std::string> Folder::apply(const std::map<std::string, std::string>& given) {
    if (writes && !fixed)
        if (auto settled = writes->settle(directory); !settled) return std::unexpected(settled.error());
    const auto now = texts();
    const auto there = fixed ? std::map<std::string, std::filesystem::path, std::less<>>{} : found_in(*this);
    const std::filesystem::path home = fixed ? directory : home_of(directory);
    std::vector<std::string> changed, removed;
    for (const auto& [name, text] : now) {
        if (given.contains(name)) continue;
        if (!fixed) {
            if (writes) writes->write(there.at(name), std::nullopt);
            else {
                std::error_code error;
                std::filesystem::remove(os::fs::extended(there.at(name)), error);
                disk_texts().written(there.at(name)), Look::again();
            }
        }
        removed.push_back(name);
    }
    for (const auto& [name, text] : given) {
        if (!takes(name)) continue;
        if (const auto before = now.find(name); before != now.end() && before->second == text) continue;
        if (!fixed) {
            const auto found = there.find(name);
            if (auto written = write_through(writes, found != there.end() ? found->second : home / os::fs::from_utf8(name), text); !written)  // in order with the edits before it
                return std::unexpected(std::format("{}: {}", name, written.error()));
        }
        changed.push_back(name);
    }
    if (fixed) fixed = given;
    return std::format(R"({{"changed":{},"removed":{}}})", list_of(changed), list_of(removed));
}

std::uint64_t Folder::hash() const {
    if (directory.empty() && !fixed) return 0;
    std::map<std::string, std::uint64_t> hashes;  // in the names' order, whatever the directories'
    if (fixed)
        for (const auto& [name, text] : *fixed) hashes.emplace(name, text_hash(text));
    else
        each_file(*this, [&](std::string name, const std::filesystem::path& file, std::optional<std::string>* waiting) {
            if (waiting) hashes.emplace(std::move(name), text_hash(**waiting));
            else if (const auto text = disk_texts().text(file)) hashes.emplace(std::move(name), text->hash);
        });
    mlibs::hash::Fnv1a hash;
    for (const auto& [name, of] : hashes) hash.str(name).u64(of);
    return hash.value();
}

// ── a file's hash ──

std::optional<std::string> FileHashes::of(const std::filesystem::path& file) {
    const auto stamp = stamp_of(file);
    if (!stamp) return std::nullopt;
    One& known = known_[file];
    if (!known.sure || known.size != stamp->size || known.when != stamp->when) {
        const auto bytes = os::fs::read(file);
        if (!bytes) return std::nullopt;
        known = {.size = stamp->size, .when = stamp->when, .hash = "sha256:" + mlibs::hash::sha256_hex(*bytes), .sure = stamp->sure};
    }
    return known.hash;
}

}  // namespace meng::agent::documents
