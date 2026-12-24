// omui.ui.base:menu — a popup list of commands, and its items. The menu
// is an overlay below its parent (the button that opens it); `open` is
// bindable; Escape, a press outside, or choosing an item closes it, and
// focus goes back to where it came from. And the way to what a row that folds
// left out: a button there only while something is, with a menu of it.
export module omui.ui.base:menu;

import std;
import omui.core;
import omui.view;
import :parts;
import :menu_contract;
import :menu_item_contract;
import :more_contract;

export namespace omui {

class Menu : public MenuContract<Menu> {
public:
    static constexpr bool overlay = true;
    // Below the element before it (the button that opens it), else below its parent.
    [[nodiscard]] Placement placement() const { return {Placement::Side::below, Placement::Anchor::previous, 4, false, false, true, false}; }

    void mounted();
    void prop_changed(MenuProp p);
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;

    ActResult dismiss(ActContext& ctx);

    // Closes it, as Escape or a press outside does.
    void close();

private:
    void opened();
    [[nodiscard]] NodeId trigger() const;

    mutable double open_ = 0;
    bool                  was_open_ = false;
};

class MenuItem : public MenuItemContract<MenuItem> {
public:
    static constexpr bool draws_disabled = true;  // its own disabled state (the theme's muted colours)
    void mounted();
    void prop_changed(MenuItemProp p);
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw,
                 mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    void paint_over(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;

    ActResult activate(ActContext& ctx);

private:
    mutable parts::Label label_, shortcut_;
};

// What its row left out (Overflow::fold), found after each layout: those of it that a press does something at.
class More : public MoreContract<More> {
public:
    static constexpr bool focusable = true;

    void prop_changed(MoreProp p);
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint(PaintContext& ctx) const;
    void paint_over(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<Element> compose();
    void laid_out();

    ActResult activate(ActContext& ctx);

    struct Left {
        std::string path, name;
        bool        disabled = false;

        friend bool operator==(const Left&, const Left&) = default;
    };
    [[nodiscard]] std::span<const Left> left() const noexcept { return left_; }

private:
    [[nodiscard]] NodeId list() const;
    [[nodiscard]] bool listed() const;  // the list is open

    std::vector<Left> left_;
};

}  // namespace omui
