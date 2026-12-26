// omui.ui.curve:view — the curve editor's behaviour.
export module omui.ui.curve:view;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import hanim.core;
import :curve_editor_contract;
import :model;

export namespace omui {

class CurveEditor : public CurveEditorContract<CurveEditor> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(CurveEditorProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);
    // The items a drag holds (S-14): an agent's change to another is not the person's hand's concern.
    [[nodiscard]] std::vector<std::string> held_items() const;

    ActResult select(ActContext& ctx, const Value& item);
    ActResult move_key(ActContext& ctx, const MoveKeyArgs& args);
    ActResult set_handle(ActContext& ctx, const SetHandleArgs& args);
    ActResult set_ease(ActContext& ctx, const SetEaseArgs& args);
    ActResult to_bezier(ActContext& ctx, const ToBezierArgs& args);
    ActResult add_key(ActContext& ctx, const AddKeyArgs& args);
    ActResult insert_key(ActContext& ctx);
    ActResult remove_key(ActContext& ctx, const RemoveKeyArgs& args);
    ActResult delete_key(ActContext& ctx);
    ActResult deselect(ActContext& ctx);
    ActResult set_keys(ActContext& ctx, const SetKeysArgs& args);
    ActResult next_item(ActContext& ctx);
    ActResult previous_item(ActContext& ctx);
    ActResult next_curve(ActContext& ctx);
    ActResult previous_curve(ActContext& ctx);
    ActResult nudge(ActContext& ctx, const NudgeArgs& args);
    ActResult zoom(ActContext& ctx, const ZoomArgs& args);
    ActResult pan(ActContext& ctx, const PanArgs& args);
    ActResult fit(ActContext& ctx);

    // The curves as they are now, and what their value said was wrong (empty: nothing).
    [[nodiscard]] const std::vector<curve::Curve>& model() const noexcept { return curves_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }

    // Where a key or a handle (its address, `id.k1`, `id.h0.2`) is, in the node's coordinates as it was last laid out;
    // none for an address that is not there.
    [[nodiscard]] std::optional<Point> position_of(std::string_view address) const;
    // The plot's rectangle in the node's coordinates, for a node of this size; and the curves' units at a point of it.
    [[nodiscard]] Rect plot(Size size) const noexcept;
    [[nodiscard]] curve::Vec units_at(Point point, Size size) const noexcept;
    [[nodiscard]] Point point_of(curve::Vec units, Size size) const noexcept;

    // The room round the plot, for the axes' numbers.
    static constexpr float margin_left = 46, margin_right = 12, margin_top = 12, margin_bottom = 24;

private:
    void read();
    void changed();
    // What is drawn while a gesture is under way: the curves with the dragged item at its preview.
    [[nodiscard]] const std::vector<curve::Curve>& shown() const noexcept { return drag_.active ? preview_ : curves_; }
    [[nodiscard]] const curve::Curve* curve_named(const std::vector<curve::Curve>& in, std::string_view id) const noexcept;
    // Applies one edit to the curves, gives them out (the property, `edited`) and answers how it is taken back.
    ActResult edited(std::string what, std::string curve, std::string item, std::vector<curve::Curve> after, std::string undo_action, Value undo_args);
    // The edits every route (an action on the node, on an item, a key, a drag) makes, by address.
    ActResult put_key(std::string_view curve, std::size_t key, std::optional<double> at, std::optional<double> value, bool snapped);
    ActResult put_handle(std::string_view curve, std::size_t key, int handle, std::optional<double> x, std::optional<double> y);
    ActResult put_new_key(std::string_view curve, double time);
    ActResult take_key(std::string_view curve, std::size_t key);
    ActResult nudge_item(const curve::Address& address, double dx, double dy);
    // Why a curve takes no edit now (empty: it does).
    [[nodiscard]] std::string why_not(const curve::Curve& curve) const;
    [[nodiscard]] std::vector<std::string> items_of(const curve::Curve& curve) const;
    [[nodiscard]] spec::SemanticNode item_node(std::string_view path, const curve::Curve& curve, const curve::Address& address) const;
    void choose(std::string item);
    ActResult step(int direction);
    ActResult step_curve(int direction);
    void write_view(double x_min, double x_max, double y_min, double y_max);
    void zoom_about(double factor_x, double factor_y, curve::Vec about);
    struct View {
        double x_min, x_max, y_min, y_max;
    };
    [[nodiscard]] View view() const noexcept;
    [[nodiscard]] double step_x() const noexcept;
    [[nodiscard]] double step_y() const noexcept;
    [[nodiscard]] std::string hit(Point at, Size size, bool& on_line) const;
    // Where a gesture's pointer puts the dragged item, snapped unless asked not to.
    [[nodiscard]] std::optional<std::pair<curve::Vec, curve::Vec>> aim(Point pointer, Size size, bool snapped) const;

    // A gesture: what it moves (an address), where the pointer pressed and how far off the item's middle.
    struct Drag {
        bool         active = false;   // an item is dragged (its preview is drawn)
        bool         panning = false;  // the background is
        std::string  address;
        Point        from{}, grab{};
        bool         moved = false;
        View         at_press{};
    };

    std::vector<curve::Curve> curves_, preview_;
    std::string               problem_;
    Drag                      drag_;
    std::string               hovered_;  // what is under the pointer (a key's, a handle's or a curve's address)
    mutable Size              drawn_{};
    mutable std::vector<parts::Label> labels_;
};

// Registers the curve editor with the runtime's registry, so view documents find it by its contract name, `curve_editor`.
void register_curve_editor();

}  // namespace omui
