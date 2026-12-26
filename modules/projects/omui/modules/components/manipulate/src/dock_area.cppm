// omui.ui.manipulate:dock_area — an area of a window carried by its head onto another (contract/dock_area.contract.xdef.ts).
export module omui.ui.manipulate:dock_area;

import std;
import omui.core;
import omui.view;
import :dock_area_contract;

export namespace omui {

// The dock area as a type a view document may name.
void register_dock_area();

class DockArea : public DockAreaContract<DockArea> {
public:
    static constexpr bool focusable = true;  // by its head, where the keyboard carries it
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint_over(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    ActResult dock(ActContext& ctx, const DockArgs& args);

private:
    // A press on the head, carried once the pointer travels: what was pressed, and where it would go.
    struct Carried {
        std::string from;
        Point       at;  // where it pressed, in the window
        NodeId      over;
        std::string side;  // empty: nowhere
        bool        going = false;
        bool        left = false;  // given up (Escape): the release is nothing
        bool        keys = false;  // carried by the keyboard: no pointer is held
    };
    // The keyboard's carry (WAI-ARIA's way of moving by the arrows, on a chord the head's text does not use).
    bool carry_key(const KeyEvent& key);
    void step(Key way);  // the next place that way: a side of this area or the next, among its tabs, its far side
    [[nodiscard]] std::string in_head() const;  // the path of what is focused in the head (empty: the focus is not there)
    void aim(Point window);
    void show(NodeId area, const std::string& side);
    void let_go();

    std::optional<Carried> carried_;
};

}  // namespace omui
