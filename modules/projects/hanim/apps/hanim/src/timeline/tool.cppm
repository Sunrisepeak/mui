// hanim.timeline.tool — the timeline every editor shares (hanim.timeline) as an agent's subject, `timeline`: its
// catalog's operations (timeline.ops.xdef.ts) over a *.timeline.xdef.json — checked, read at a time, edited, an
// edit taken back. The `hanim` command serves this subject behind the tool kernel's entries
// (meng.agent:host): `hanim timeline.edit --file F --edit split --track 0 --clip 0 --at 15f`,
// `hanim mcp`. Times are the file's: 90f, 1.5s, 250ms, 123fl. An edit's history is a sidecar beside the
// file (.<file>.history.xdef.jsonl, the last 64).
//
// Over a directory it is also a designed subject (meng.agent.design@1): its timelines, their tracks and clips as
// nodes (`<timeline>/<track>/<clip>`, by index), a clip's start and length as properties in seconds written by
// `timeline.edit`, each timeline's clips as the spans of its time, its files as its sources. Every edit says what it
// changed and how it is taken back for whoever made it: `timeline.restore` of the text before, refused once the file
// moved on — an editor's drag is one edit, and its undo gives the file its bytes back.
export module hanim.timeline.tool;

import std;
export import meng.agent;
import meng.agent.documents;
export import :catalog;

export namespace hanim::timeline::tool {

class Timelines final : public meng::agent::DesignSubject, public meng::agent::Sources {
public:
    // Each request names its file (the `hanim` command): no design.
    Timelines() = default;
    // The timelines of `directory` (its own *.timeline.xdef.json), designed; a request's relative file is its.
    explicit Timelines(std::filesystem::path directory);
    // Its files written off the caller's thread (a window's: an edit's frame does not wait for the disk), each read as
    // its latest edit left it; off: written at once (the command line, tests). Kept until it goes, then every write
    // waited for. A directory's alone.
    void write_behind(bool on);
    // How many edited files are not on disk yet, and why a write failed.
    [[nodiscard]] meng::agent::documents::Writes::Waiting waiting() const;
    // Until every edit is on disk.
    void flush();

    [[nodiscard]] std::string_view name() const noexcept override { return "timeline"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "hanim.timeline@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true, .history = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override { return tool::listing; }
    // Its directory's texts hashed (none: its state is the files it is given).
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The design (over a directory).
    [[nodiscard]] meng::agent::Design* design() noexcept override { return folder_.directory.empty() ? nullptr : this; }
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = false, .time = true, .reach = true};
    }
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return this; }
    // A `timeline.edit`'s place: the clip (`<stem>/<track>/<clip>`), the property it writes, and its reach — the clip's
    // stretch of time before and after the edit.
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;

    // Its sources: the timelines' texts, by their file names.
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    [[nodiscard]] std::filesystem::path file_of(std::string_view given) const;
    meng::agent::documents::Folder folder_;  // the directory's timelines
    std::unique_ptr<meng::agent::documents::Writes> writes_;
};

}  // namespace hanim::timeline::tool
