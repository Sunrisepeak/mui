// meng.video.tool — films without a GUI as an agent's subject, `video`: its catalog's operations
// (video.ops.xdef.ts) — render, still, check, probe, timing. The `video` command is this subject behind the tool
// kernel's entries (meng.agent:host): `video render src/film.ts --out film.webm`, `video mcp`.
//
// Frames come from the sync card or PNG files (meng.video's own sources). A description whose frames are a
// view's (`frames: { view: … }`, or a view document given directly) needs a view source, which a composition adds
// (L4): meng gives this subject omui's, which draws the view on a headless host's clock. Without one, such a file
// is refused with the way out.
export module meng.video.tool;

import std;
import mlibs.ts;
export import meng.agent;
export import meng.video;
export import :catalog;

export namespace meng::video::tool {

// A view's frames for a description, the file read from the description's directory: the view loaded and ready to
// be asked frame by frame in order, or why not.
using ViewSource = std::function<std::expected<std::unique_ptr<FrameSource>, std::string>(const Description& description,
                                                                                       const std::filesystem::path& file)>;

// An animation document's frames (hanim's): how large and how long it is, and the frames for a description, asked for
// in order from any one.
struct AnimationSource {
    struct Extent { int width = 0, height = 0; double seconds = 0; };
    // `source`: a document's file, relative to `base`, or the document itself (`is_content`), the files it names found there.
    std::function<std::expected<Extent, std::string>(std::string_view source, const std::filesystem::path& base)> extent;
    // The frames of `description.source`.
    std::function<std::expected<std::unique_ptr<FrameSource>, std::string>(const Description& description, const std::filesystem::path& base)> frames;
    // What draws them — "auto", "gpu" or "cpu" —, chosen before the first is asked for, or why not (none: the CPU alone);
    // and what did, once they are drawn: the device's name or "cpu", and why no device where one was to be had.
    struct Drawn { std::string on = "cpu", no_device; };
    std::function<std::expected<void, std::string>(std::string_view device)> draw_on;
    std::function<Drawn()> drawn;
};

struct Sources {
    ViewSource view;  // none: a view's frames are refused
    AnimationSource animation = {};  // none: an animation's are
    // What a film's modules may import by name beside "meng/video" and "meng/audio", where no workspace offers it
    // (hanim's "hanim"): a composition's.
    std::vector<mlibs::ts::NamedModule> modules = {};
};

// One operation by its last name (render, still, check, probe, timing): records out (one JSON object a line), what
// a person reads to `err`; 0 done, 1 failed, 2 a request that is not one. omui's design film renders its frames
// through this.
int run(std::string_view operation, const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err,
        const Sources& sources = {});

class Video final : public meng::agent::Subject {
public:
    explicit Video(Sources sources = {}) : sources_(std::move(sources)) {}
    [[nodiscard]] std::string_view name() const noexcept override { return "video"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.video.tool@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override { return tool::listing; }
    [[nodiscard]] std::uint64_t state_hash() const override { return 0; }  // it keeps nothing between requests
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

private:
    Sources sources_;
};

}  // namespace meng::video::tool
