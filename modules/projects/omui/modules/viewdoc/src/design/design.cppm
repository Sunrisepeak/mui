// omui.viewdoc.design — a directory's view documents (`<name>.view.xdef.ts` and `.json`, the kind view@1) as an agent's
// subject, `view` (VD1): its catalog's operations (view.ops.xdef.ts), and a designed subject (meng.agent.design@1) a
// generic editor shows and edits.
//
// The documents are the directory's own, its `data/`'s, those of its `ui/` and of its plugins' (`plugins/<name>/ui/`);
// of two of one name the first counts. Its nodes: `<document>`, then elements by their ids as the document nests them —
// one without an id by its place among what is beside it —, with `then` and `else` under an `if`, the body under a
// `for`, and `<document>/signals/<name>`, `/models/<name>` and, of a component, `/props/<name>`.
//
// A change is spliced into the author's own text (meng.agent.documents), comments and all, and the document read
// (omui::viewdoc::read) before anything is written. A value the module computes is not guessed at: its property says
// where it is computed and takes no write.
//
// A picture (VD2) is the document mounted in a headless runtime of its own, in a state: its fixture
// (`fixtures/<document>.<state>.fixture.xdef.{ts,json}` beside it: theme, language, width, height, scale, the provided
// signals' values and the models' rows), or the blank one. A picture's node is `<document>[/…][@<state>,…]`, `@*` every
// fixture: several states stand side by side, each named. A document that stops reading keeps its last picture, with
// why. A state's language is spoken where it is drawn alone: the window beside it speaks its person's.
export module omui.viewdoc.design;

import std;
export import meng.agent;
import meng.agent.documents;
export import :catalog;
export import :outline;
export import :stage;

export namespace omui::viewdoc::design {

class Views final : public meng::agent::documents::Designed {
public:
    // The view documents of `directory`, drawn in `theme`'s layers where a state says none (the program's theme
    // library, omui::theme::library).
    explicit Views(std::filesystem::path directory, std::vector<std::string> theme = {"light"});
    ~Views() override;

    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The directory's state: every document of every place.
    [[nodiscard]] std::uint64_t state_hash() const override;
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

    // The design.
    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] std::expected<meng::agent::SourcePlace, std::string> source_of(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    [[nodiscard]] std::optional<meng::agent::Design::Extent> extent(std::string_view of) override;
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignBox>, std::string> boxes(std::string_view of, double time) override;
    // The picture of `of` as a list, for a host that draws it at its own zoom (none: it shows a picture of its own).
    [[nodiscard]] std::expected<Shown, std::string> drawing(std::string_view of, double time);

private:
    struct State;
    Views(std::filesystem::path directory, std::shared_ptr<State> state);
    std::shared_ptr<State> state_;
};

}  // namespace omui::viewdoc::design
