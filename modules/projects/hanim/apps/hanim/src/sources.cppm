// hanim.studio:sources — animation documents as a design's sources (D-160's L0; hanim's design adapter, D-204): the
// `*.animation.xdef.json` of a directory, for Live Design's history and a workspace (meng.agent's Workspace) to
// hold beside other domains. An edit is checked whole before anything is written — every document must read and
// open — and what runs is what the documents do: each one sampled at sixteen moments across its length, every
// object's drawn state hashed. Its contract is meng.agent.sources@1 (meng.agent.cts).
export module hanim.studio:sources;

import std;
import meng.agent;

export namespace hanim::studio {

// A directory as one path names it whatever way it was given (`proj`, `proj/`, `proj/.`): what its files' parent is.
[[nodiscard]] std::filesystem::path directory_of(std::filesystem::path given);

// Documents' files written off the caller's thread, in order (a window's frame does not wait for its disk): each file's
// latest text is what a reader gets, on disk yet or not. Destroyed, it waits for every write.
class DocumentWrites {
public:
    DocumentWrites();
    ~DocumentWrites();
    DocumentWrites(const DocumentWrites&) = delete;
    DocumentWrites& operator=(const DocumentWrites&) = delete;
    // The text to keep (none: the file taken away).
    void write(const std::filesystem::path& file, std::optional<std::string> text);
    // The file's text as the latest write gives it, or as it is on disk.
    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& file) const;
    // What waits to be written below `directory`, by file (none: to be taken away).
    [[nodiscard]] std::map<std::filesystem::path, std::optional<std::string>> pending(const std::filesystem::path& directory) const;
    // How many files' latest texts are not on disk yet, and why the last write of one failed ("" none did).
    struct Waiting {
        std::size_t files = 0;
        std::string why;
    };
    [[nodiscard]] Waiting waiting() const;
    // Until every write so far is on disk.
    void flush();
    // The files below `directory` whose last write failed written again now, in order with the rest. Error: the first
    // that still fails and why (its text stays what readers get, and is tried again at the next settle or write).
    std::expected<void, std::string> settle(const std::filesystem::path& directory);

    struct State;

private:
    std::shared_ptr<State> state_;
    std::jthread writer_;
};

class DocumentSources final : public meng::agent::Sources {
public:
    // The documents of `directory` (each `<name>.animation.xdef.json`, the directory's own, not below it); `writes`
    // where they are written off the caller's thread (none: written at once).
    explicit DocumentSources(std::filesystem::path directory, DocumentWrites* writes = nullptr) : directory_(directory_of(std::move(directory))), writes_(writes) {}
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    // One document's text by its file name, as `texts()` has it, reading that file alone (none: not one of them).
    [[nodiscard]] std::optional<std::string> text(std::string_view name) const;
    // Every document read and opened first; a problem in one refuses the edit, its place said, nothing written. A file
    // an earlier write could not keep is written first: failing still, the edit is refused with why.
    // Then each that differs written, each no longer among them removed: {"changed":[…],"removed":[…]}.
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    // The glTF files the documents name, by the names they call them, and what a .gltf names beside it; each read and put
    // in the documents' directory (a name out of it, or hidden, refused).
    [[nodiscard]] std::map<std::string, std::string> files() override;
    // The same of these documents' texts (by any name): what a design beside these, made in code, names.
    [[nodiscard]] std::map<std::string, std::string> files_named(const std::map<std::string, std::string>& texts);
    [[nodiscard]] std::expected<std::string, std::string> file_bytes(std::string_view name) override;
    std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) override;
    // What the documents do: each sampled at sixteen moments (a loop without end: its first ten seconds), hashed.
    [[nodiscard]] std::string state() override;
    // Three states merged as documents are made (the plan 2026-12-21's MK2): each document's JSON by mlibs.json's
    // three-way merge (objects and world nodes by id, the program's steps by place), applied as edits to ours' text so
    // its form is kept; a document one side added or removed (the other leaving it as it was) taken. A place changed
    // apart is a conflict at its node's address (`<doc>/objects/<id>`, `<doc>/world/<id>`, `<doc>/program/<i>/…`), its
    // pointer below the node as the property, and `document.set` by file and pointer to take theirs. Error: a merged
    // document that does not read or open.
    [[nodiscard]] std::optional<std::expected<meng::agent::Merged, std::string>> merge(const std::map<std::string, std::string>& base,
                                                                                    const std::map<std::string, std::string>& ours,
                                                                                    const std::map<std::string, std::string>& theirs) override;

private:
    std::filesystem::path directory_;
    DocumentWrites* writes_ = nullptr;
    // A file's hash while it is as it was: its size and when it was last written.
    struct Hashed {
        std::uintmax_t size = 0;
        std::filesystem::file_time_type when{};
        std::string hash;
    };
    std::map<std::string, Hashed> hashed_;
};

}  // namespace hanim::studio
