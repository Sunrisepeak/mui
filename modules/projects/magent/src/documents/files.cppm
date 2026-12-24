// meng.agent.documents:files — what every design whose documents are files does with them (closing design §19, R8):
// the files of one kind in a directory listed, read, written and hashed; a version's texts in their place; files
// written off the caller's thread; what was made of a text kept while the text is the same; a file's hash kept while
// the file is.
export module meng.agent.documents:files;

import std;

export namespace meng::agent::documents {

// A directory as one path names it whatever way it was given (`proj`, `proj/`, `proj/.`): what its files' parent is.
[[nodiscard]] std::filesystem::path directory_of(std::filesystem::path given);

// Whether a path given in a request names something inside the directory it is taken from: relative, its parts neither
// empty, `.` nor `..`, and no `\` or `:` — a drive or a stream on Windows, refused on every system, so that a case on
// any holds it.
[[nodiscard]] bool below(std::string_view path);

// Whether the moment something is shown at is on its way: asked for at another one a moment ago (the first it is asked
// for is not a move). `now`: the seconds of the clock it is shown on.
class Moves {
public:
    [[nodiscard]] bool moving(std::string_view of, double at, double now);
    void clear() { last_.clear(); }

private:
    struct Last {
        std::optional<double> at, moved;
    };
    std::map<std::string, Last, std::less<>> last_;
};

// Files written off the caller's thread, in order (a window's frame does not wait for its disk): each file's latest text
// is what a reader gets, on disk yet or not. Destroyed, it flushes. A page has no thread: none is made
// there.
class Writes {
public:
    Writes();
    ~Writes();
    Writes(const Writes&) = delete;
    Writes& operator=(const Writes&) = delete;
    // The text to keep (none: the file taken away).
    void write(const std::filesystem::path& file, std::optional<std::string> text);
    // The file's text as the latest write gives it, or as it is on disk.
    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& file) const;
    [[nodiscard]] std::optional<std::uint64_t> hash(const std::filesystem::path& file) const;  // of that text
    // What waits to be written in `directory` or below it, by file (none: to be taken away).
    [[nodiscard]] std::map<std::filesystem::path, std::optional<std::string>> pending(const std::filesystem::path& directory) const;
    // How many files' latest texts are not on disk yet, and why the last write of one failed ("" none did).
    struct Waiting {
        std::size_t files = 0;
        std::string why;
    };
    [[nodiscard]] Waiting waiting() const;
    // Until every write so far is on disk, those that failed before tried once more: what still is not is `waiting`'s
    // (and, at the end, the log's).
    void flush();
    // The files in `directory` or below it whose last write failed written again now, in order with the rest. Error: the first that
    // still fails and why (its text stays what readers get, and is tried again at the next settle or write).
    std::expected<void, std::string> settle(const std::filesystem::path& directory);

    struct State;

private:
    std::shared_ptr<State> state_;
    std::jthread writer_;
};

// One look at the files: while it lives, on its thread, a file is asked of the disk once, and what a project is made of is
// compared with it once, however many questions follow. A window has one for each frame it makes, where a hundred pictures
// ask the same of the same files; a request has none, and sees what was written a moment before. What this program itself
// writes meanwhile is seen at once.
class Look {
public:
    // `resumed`: a look before, gone on with where nothing was written since (a window told of every change of its files
    // looks at none until it is told); else a new one.
    explicit Look(std::uint64_t resumed = 0) noexcept;
    ~Look();
    Look(const Look&) = delete;
    Look& operator=(const Look&) = delete;
    // The thread's look now (0: none), another after each write.
    [[nodiscard]] static std::uint64_t here() noexcept;
    static void again() noexcept;  // (a write says so)

private:
    std::uint64_t before_;
};

// A text file as it is on disk, with its hash (`text_hash`).
struct DiskText {
    std::string text;
    std::uint64_t hash = 0;
};
// What was read of files, kept while they stay as they were: a window looks at its project's files several times a second,
// and each look reads what has changed alone. A file is read again when its size or its time is another; and always while
// it was last read within two seconds of being written, when another write could leave both as they are (what the clocks
// of file systems tell apart). At most `most` bytes of texts are kept.
class DiskTexts {
public:
    explicit DiskTexts(std::size_t most = 64 * 1024 * 1024) : most_(most) {}
    // None: the file is not there, or does not read.
    [[nodiscard]] std::shared_ptr<const DiskText> text(const std::filesystem::path& file);
    // Written by this program just now: asked of the disk again, whatever look is on.
    void written(const std::filesystem::path& file);
    // How many times a file was read, and how many the disk was asked whether it changed.
    [[nodiscard]] std::uint64_t reads() const;
    [[nodiscard]] std::uint64_t asked() const;

private:
    struct One {
        std::uintmax_t size = 0;
        std::filesystem::file_time_type when;
        std::shared_ptr<const DiskText> text;
        std::uint64_t look = 0;  // the last that found it as it was
    };
    mutable std::mutex mutex_;
    std::map<std::filesystem::path, One> known_;
    std::size_t most_, held_ = 0;
    std::uint64_t reads_ = 0, asked_ = 0;
};
// The program's: what `Folder`, `Writes` and `read_through` read through.
[[nodiscard]] DiskTexts& disk_texts();

// A file's text as the latest write gives it where writes wait (none given: as it is on disk). Error: why not.
[[nodiscard]] std::expected<std::string, std::string> read_through(const Writes* writes, const std::filesystem::path& file);
// The hash of that text (`text_hash`), without a copy of it. None: it does not read.
[[nodiscard]] std::optional<std::uint64_t> hash_through(const Writes* writes, const std::filesystem::path& file);
// The text in the file: written behind where writes are given (a failure is theirs to say: `waiting`), else at once;
// either way whole, a new file beside it renamed over it, its directory made where there is none.
std::expected<void, std::string> write_through(Writes* writes, const std::filesystem::path& file, std::string_view text);

// The files of one kind in a directory, by their file names: its own, and a project's in its `data/` (D-422, D-453; of two
// of one name, the directory's own). None below those. Every write is whole (a new file beside it
// renamed over it). `apply` takes a whole state of the folder: a file of the kind that is not in it is removed; nothing
// else removes one.
struct Folder {
    std::filesystem::path directory;
    std::function<bool(std::string_view name)> holds;  // whether a file of this name is of the kind
    Writes* writes = nullptr;                          // none: written at once
    // Another state of the files (a design's `version`): read and written in place of the directory's.
    std::optional<std::map<std::string, std::string>> fixed = {};

    // Whether a name is one of the folder's: of the kind, the directory's own (no path in it).
    [[nodiscard]] bool takes(std::string_view name) const;
    // Where the file of a name is; one that is not there yet goes to a project's `data/` (a directory with a manifest),
    // else to the directory.
    [[nodiscard]] std::filesystem::path file(std::string_view name) const;
    // Every file's name, in order.
    [[nodiscard]] std::vector<std::string> names() const;
    // Every file's text; what is written and not on disk yet is what a file is.
    [[nodiscard]] std::map<std::string, std::string> texts() const;
    // One file's text as `texts()` has it, reading that file alone (none: not one of them).
    [[nodiscard]] std::optional<std::string> text(std::string_view name) const;
    // One file written (by a name the folder takes).
    std::expected<void, std::string> put(std::string_view name, std::string_view text);
    // These in place of the folder's: each that differs written, each no longer among them removed (a name not of the
    // kind is left alone: what may be written is the caller's to check first). A file an earlier write could not keep is
    // written first; failing still, nothing is. Answers {"changed":[…],"removed":[…]}.
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts);
    // Every name and text hashed (no directory and no version: 0).
    [[nodiscard]] std::uint64_t hash() const;
};

// A text's hash: what tells a kept value from one of another text.
[[nodiscard]] std::uint64_t text_hash(std::string_view text);

// What was made of a file's text, kept by the file's name while its text is the same.
template <class T>
class Kept {
public:
    // What is kept for `name`, made of this very text (none: nothing, or of another text).
    [[nodiscard]] T* find(std::string_view name, std::string_view text) { return of(name, text_hash(text)); }
    // The same, by the text's hash.
    [[nodiscard]] T* of(std::string_view name, std::uint64_t text) {
        const auto found = kept_.find(name);
        return found != kept_.end() && found->second.text == text ? &found->second.value : nullptr;
    }
    // Something is kept for `name`, of whatever text.
    [[nodiscard]] bool has(std::string_view name) const { return kept_.contains(name); }
    T& keep(std::string_view name, std::string_view text, T value) {
        return kept_.insert_or_assign(std::string(name), One{text_hash(text), std::move(value)}).first->second.value;
    }
    void drop(std::string_view name) {
        if (const auto found = kept_.find(name); found != kept_.end()) kept_.erase(found);
    }
    // Everything kept, for `with` to change in place.
    void each(const std::function<void(T&)>& with) {
        for (auto& [name, one] : kept_) with(one.value);
    }

private:
    struct One {
        std::uint64_t text;
        T value;
    };
    std::map<std::string, One, std::less<>> kept_;
};
// "sha256:…" of files, each read again as `DiskTexts` reads one again; their bytes are not kept.
class FileHashes {
public:
    // None: the file is not there, or does not read.
    [[nodiscard]] std::optional<std::string> of(const std::filesystem::path& file);

private:
    struct One {
        std::uintmax_t size = 0;
        std::filesystem::file_time_type when;
        std::string hash;
        bool sure = false;  // read long enough after it was written
    };
    std::map<std::filesystem::path, One> known_;
};

}  // namespace meng::agent::documents
