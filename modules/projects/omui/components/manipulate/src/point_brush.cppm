// omui.ui.manipulate:point_brush — the point brush's behaviour.
export module omui.ui.manipulate:point_brush;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :geometry;
import :brush;
import :point_brush_contract;

export namespace omui {

class PointBrush : public PointBrushContract<PointBrush> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(PointBrushProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;

    ActResult stroke(ActContext& ctx, const StrokeArgs& args);
    ActResult set_brush(ActContext& ctx, const SetBrushArgs& args);
    ActResult move_brush(ActContext& ctx, const MoveBrushArgs& args);
    ActResult dab(ActContext& ctx);

    [[nodiscard]] const std::vector<manipulate::ValuePoint>& points() const noexcept { return points_; }
    // The points as shown: with a stroke under way, the values it would leave.
    [[nodiscard]] double shown(std::size_t point) const noexcept;
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    [[nodiscard]] manipulate::Vec brush_at() const noexcept { return at_; }

    // How the points' units lie in the node: a node point is a unit point × scale + the offset.
    struct Mapping {
        double scale = 1, x = 0, y = 0;
    };
    [[nodiscard]] Mapping mapping() const noexcept;
    [[nodiscard]] Point drawn(manipulate::Vec at) const noexcept;
    [[nodiscard]] manipulate::Vec units_of(Point point) const noexcept;

private:
    struct Line {
        manipulate::Vec from, to;
        bool            strong = false;
    };
    void read();
    void changed();
    [[nodiscard]] manipulate::Brush brush() const noexcept;
    void finish(bool commit);

    std::vector<manipulate::ValuePoint> points_;
    std::vector<std::uint32_t>          triangles_;
    std::vector<Line>                   lines_;
    manipulate::Box                     all_;       // what everything takes
    std::string                         problem_;
    manipulate::Vec                     at_;        // where the brush is
    bool                                placed_ = false, over_ = false;
    std::vector<manipulate::Vec>        stroke_;    // under way: the places heard
    bool                                turned_ = false;  // under way: the other way than `erase`
    mutable Size                        drawn_{};
};

// The component by name (`point_brush`), for views written as files and applications built from them.
void register_point_brush();

}  // namespace omui
