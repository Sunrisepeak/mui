// meng.video.tool — films without a GUI as an agent's subject, `video`: its catalog's operations
// (video.ops.xdef.ts) — render, still, check, probe, timing. The `video` command is this subject behind the tool
// kernel's entries (meng.agent:host): `video render src/film.ts --out film.webm`, `video mcp`.
//
// Frames come from the sync card or PNG files (meng.video's own), and from sources a composition registers by name
// (`Sources::kinds`): meng gives this subject omui's `view`, drawn on a headless host's clock, and hanim's
// `animation`; a program adds its own. A film that names a kind no source draws is refused at its place, with the way
// out.
export module meng.video.tool;

import std;
import mlibs.ts;
export import meng.agent;
export import meng.video;
export import :catalog;

export namespace meng::video::tool {

// A source's frames for a film, by the kind its description names: an animation document (hanim's), a view (omui's),
// what a program adds. What a `with` may say is the source's: it refuses what it does not read.
struct Source {
    struct Extent { int width = 0, height = 0; double seconds = 0; };  // 0: the source has none of its own
    // Why a film is not drawn: `with` the pointer under its `with` of what is refused ("/theme"; "" the whole of it);
    // none: the source itself.
    struct Refused {
        std::string                message;
        std::string                hint;
        std::optional<std::string> with;
    };
    // `shot`: a film of that one source (its `kind`, `source` and `with`), the files it names found from `base`. Asked
    // before anything is drawn (none: a shot says its `seconds`).
    std::function<std::expected<Extent, Refused>(const Description& shot, const std::filesystem::path& base)> extent;
    // Its frames at the description's size and rate, asked for in order from `first`.
    std::function<std::expected<std::unique_ptr<FrameSource>, Refused>(const Description& shot, const std::filesystem::path& base, std::int64_t first)> frames;
    bool ends = false;   // it has no frame past its own length: a shot that asks for more is refused where it says so
    bool ahead = false;  // a shot's frames may be opened on another thread while another source draws
    // What draws them — "auto", "gpu" or "cpu" —, chosen before the first is asked for, or why not (none: the CPU alone);
    // and what did, once they are drawn: the device's name or "cpu", and why no device where one was to be had.
    struct Drawn { std::string on = "cpu", no_device; };
    std::function<std::expected<void, std::string>(std::string_view device)> draw_on;
    std::function<Drawn()> drawn;
};

struct Sources {
    std::map<std::string, Source, std::less<>> kinds;  // by name: "view", "animation", a program's own
    // What a film's modules may import by name beside "meng/video" and "meng/audio", where no workspace offers it
    // (hanim's "hanim"): a composition's.
    std::vector<mlibs::ts::NamedModule> modules = {};
};

// For a source: the first member of `with` (a JSON object; empty: none) that is none of `read`, refused, with the
// nearest of those it reads; nothing when it reads them all.
[[nodiscard]] std::optional<Source::Refused> unread(std::string_view kind, std::string_view with, std::span<const std::string_view> read = {});

// One operation by its last name (render, still, check, probe, timing): records out (one JSON object a line), what
// a person reads to `err`; 0 done, 1 failed, 2 a request that is not one. omui's design film renders its frames
// through this.
int run(std::string_view operation, const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err,
        const Sources& sources = {});

// A film's description as it is drawn: `text` read (a problem at its place), its timeline's sound written out, each
// source asked its length, the frames counted; the files it names are found from `base`.
[[nodiscard]] std::expected<Description, std::string> film_description(std::string_view text, std::string_view name, const std::filesystem::path& base, const Sources& sources);
// Its sound as `render` takes it (what it names read by those sources): stereo, interleaved, at the film's rate; empty
// where it states none.
[[nodiscard]] std::expected<std::vector<float>, std::string> film_sound(const Description& film, const std::filesystem::path& base, const Sources& sources);
// Its frames by those sources, from `first`, in any order (the same frame again is the picture it gave; one that is not
// the next is drawn by the film opened anew at it), drawn on `device` ("auto", "gpu", "cpu"). `sources` outlive them.
[[nodiscard]] std::expected<std::unique_ptr<FrameSource>, std::string> film_frames(const Description& film, const std::filesystem::path& base, const Sources& sources, std::string_view device,
                                                                                 std::int64_t first = 0);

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
