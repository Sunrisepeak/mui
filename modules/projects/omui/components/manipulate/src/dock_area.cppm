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
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint_over(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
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
    };
    void aim(Point window);
    void show(NodeId area, const std::string& side);
    void let_go();

    std::optional<Carried> carried_;
};

}  // namespace omui
