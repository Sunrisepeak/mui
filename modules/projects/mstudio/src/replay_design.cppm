// mstudio:replay_design — a replay as a designed subject (the plan 2026-12-21's ED5): the subject `replay` over a
// replay@1 file (meng.agent's kind: a design's history as the steps a release plays in place). Its steps are its
// structure's nodes ("1", "2", … in playing order), a step's caption and time on screen its properties, the steps one
// after another its time; its catalog (replay.ops.xdef.ts) cuts, puts back, reorders, captions and paces them, each
// answer with the request that takes it back. The file's text is its one source, so the kernel's history and undo
// hold it to the byte. What a step shows is the owner's — the application's designer draws a moment and films the
// replay as the page plays it (ReplayOwner); without one it has no preview and does not film.
export module mstudio:replay_design;

import std;
import meng.agent;
import meng.agent.control;

export namespace mstudio {

// What the owner of what a replay replays does with it. Either may be empty: the facet `preview` is then absent, and
// `replay.film` says who films it.
struct ReplayOwner {
    // The moment `time` (seconds from its start, each step its time on screen) as the page shows it, at `scale`.
    std::function<std::expected<meng::agent::Picture, std::string>(const meng::agent::Replay& replay, double time, double scale)> picture;
    // The replay played as the page plays it, frame by frame at `fps`, the frames (PNG) and a video@1 description
    // written into `out`: what it wrote, as a JSON object.
    std::function<std::expected<std::string, std::string>(const meng::agent::Replay& replay, const std::filesystem::path& out, int fps)> film;
};

class ReplayDesign final : public meng::agent::DesignSubject, public meng::agent::Sources {
public:
    // The replay in `file` (replay@1). Error: the file does not read, or is no replay, with where.
    [[nodiscard]] static std::expected<std::unique_ptr<ReplayDesign>, std::string> open(std::filesystem::path file, ReplayOwner owner = {});
    ~ReplayDesign() override;
    ReplayDesign(const ReplayDesign&) = delete;
    ReplayDesign& operator=(const ReplayDesign&) = delete;

    [[nodiscard]] const meng::agent::Replay& replay() const noexcept;
    [[nodiscard]] const std::filesystem::path& file() const noexcept;
    // When each step starts, in seconds, and the replay's length (the last entry).
    [[nodiscard]] std::vector<double> starts() const;

    [[nodiscard]] std::string_view name() const noexcept override { return "replay"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.replay@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override;
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return this; }
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;

    // Its one source: the file's text, by the file's name.
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    struct Impl;
    explicit ReplayDesign(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace mstudio
