// meng.video.tool.design — a project's films as a design, the subject `film` (D-425): each film a project exports, its
// shots in order, its music, its laid pieces, cues and effects, each value written where the code writes it and
// evaluated again; `time` the timeline's rows, with the requests a hand on it sends; `preview` the film's picture at a
// moment — its shots that are the project's own drawn by who holds them (`borrows`), the rest by its sources;
// `film.listen` its sound measured, for one who cannot listen. The project's content, its changes and what takes them
// back are the code owner's (meng.agent.documents.code).
export module meng.video.tool.design;

export import :catalog;

import std;
export import meng.agent;
export import meng.agent.documents.code;
export import meng.video.tool;

export namespace meng::video::tool::design {

// The domain's reader of a project's films: what code changes in them is told as their nodes under `film`, and one
// that would not read is refused. Once per project (the subject's constructor does it).
void reads(meng::agent::documents::code::Project& project);

// A shot of a film that is one of the project's own, as who holds it draws it: at its own time, `width` × `height`,
// covering it, what is over left off both sides; `moving` as `PreviewAsk` has it. None: it holds no animation of that
// address and shape.
using Borrowed = std::function<std::optional<std::expected<meng::agent::Picture, std::string>>(std::string_view shot, double time, std::uint32_t width, std::uint32_t height, const meng::agent::PreviewAsk& asked)>;

// What is seen of a film at a moment: its shots, in order, each the address of the project's animation it plays (empty:
// not one of the project's own, or it says a `with`), at its own time, laid over those before it by `share`; and the
// film's size.
struct Moment {
    struct Shot {
        std::string address;
        double time = 0;
        float share = 1;
    };
    std::vector<Shot> shots;
    std::uint32_t width = 0, height = 0;
};

class Films final : public meng::agent::Carded<meng::agent::DesignSubject>, public meng::agent::Sources {
public:
    // `sources`: what draws its shots, by name. `keeps`: its project's modules are its sources, for a history over
    // them; not where another subject of the same history lists them already.
    Films(std::shared_ptr<meng::agent::documents::code::Project> project, meng::video::tool::Sources sources, bool keeps = true);
    ~Films() override;
    // What draws the shots that are the project's own (none: the film's sources draw them all).
    void borrows(Borrowed shots);
    // What is seen at a moment of a film (`of`: its node, or one inside it; empty: the first there is).
    [[nodiscard]] std::expected<Moment, std::string> seen(std::string_view of, double time);
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    [[nodiscard]] Design* design() noexcept override { return this; }
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = keeps_, .operations = true, .structure = true, .properties = true, .preview = true, .time = true};
    }
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return keeps_ ? this : nullptr; }
    [[nodiscard]] std::optional<Design::Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::optional<std::vector<Reached>> places_of(const meng::agent::Request& request) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    [[nodiscard]] std::optional<Extent> extent(std::string_view of) override;
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    struct Held;

    void listen(const meng::agent::Request& request, meng::agent::Answer& answer);

    std::shared_ptr<meng::agent::documents::code::Project> project_;
    bool keeps_;
    std::unique_ptr<Held> held_;
};

}  // namespace meng::video::tool::design
