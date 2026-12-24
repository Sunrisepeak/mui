// omui.ui.palette:view — the palette's behaviour.
export module omui.ui.palette:view;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :commands;
import :keymap;
import :catalog_palette_contract;

export namespace omui {

class CatalogPalette : public CatalogPaletteContract<CatalogPalette> {
public:
    static constexpr bool overlay = true;
    [[nodiscard]] Placement placement() const { return {Placement::Side::center, Placement::Anchor::parent, 0, true, true, true, false}; }

    void mounted();
    void prop_changed(CatalogPaletteProp p);
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    [[nodiscard]] std::vector<Element> compose();
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);

    ActResult show(ActContext& ctx);
    ActResult dismiss(ActContext& ctx);
    ActResult set_query(ActContext& ctx, const Value& query);
    ActResult back(ActContext& ctx);
    ActResult next(ActContext& ctx);
    ActResult previous(ActContext& ctx);
    ActResult accept(ActContext& ctx);
    ActResult reply(ActContext& ctx, const Value& text);
    ActResult run(ActContext& ctx, const RunArgs& args);
    ActResult run_confirmed(ActContext& ctx, const RunConfirmedArgs& args);

    // What the field is doing: choosing a command, asking for an argument of one, or waiting for the last Enter.
    enum class Step : std::uint8_t { choosing, asking, confirming };
    [[nodiscard]] Step step() const noexcept { return step_; }
    // The command ids listed now, best first (while asking: the words of a closed set).
    [[nodiscard]] std::vector<std::string> listed() const;
    // What the last command said (empty: nothing yet), and whether it ran.
    [[nodiscard]] const std::string& outcome() const noexcept { return outcome_; }
    // The keymap's conflicts, said in words (empty: none, or no keymap).
    [[nodiscard]] std::vector<std::string> conflicts() const;

private:
    [[nodiscard]] palette::CommandSet& commands() const;
    [[nodiscard]] const palette::Keymap* keymap() const;
    void refresh();
    void set_open(bool open);
    void begin(const palette::Command& command);
    void rewind();
    ActResult perform(const palette::Command& command, const Value& args, std::string_view answer, bool close, const Actor* by);
    ActResult submit(std::string_view text, const Actor* by);
    void say(std::string text, bool ok);
    void fresh();
    [[nodiscard]] std::string prompt() const;
    // The first row listed: the rows are a window of eight that follows the chosen one.
    [[nodiscard]] std::size_t first_row() const noexcept;

    struct Shown {
        std::string id, title, keys;
    };
    std::vector<Shown>                 shown_;
    mutable std::vector<parts::Label>  titles_, keys_;
    std::size_t                        chosen_ = 0;
    Step                               step_ = Step::choosing;
    std::string                        pending_;  // the command being asked about (its id)
    Value                              args_{Value::Map{}};
    std::size_t                        param_ = 0;
    std::string                        typed_;
    std::string                        outcome_;
    bool                               outcome_ok_ = true, was_open_ = false;
};

}  // namespace omui
