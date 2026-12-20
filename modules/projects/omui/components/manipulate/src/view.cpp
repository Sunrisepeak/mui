module omui.ui.manipulate;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui {

void Manipulator::mounted() { read(); }

void Manipulator::prop_changed(ManipulatorProp p) {
    if (p == ManipulatorProp::items) read();
    changed();
}

void Manipulator::read() { problem_.clear(), items_.clear(); }

void Manipulator::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size Manipulator::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    drawn_ = {width.value_or(480), height.value_or(320)};
    return drawn_;
}

void Manipulator::paint(PaintContext&) const {}
bool Manipulator::on_event(EventContext&, const InputEvent&) { return false; }
void Manipulator::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
}
std::vector<spec::SemanticNode> Manipulator::virtual_items(std::string_view) const { return {}; }
std::optional<spec::SemanticNode> Manipulator::virtual_item(std::string_view, std::string_view) const { return std::nullopt; }
ActResult Manipulator::act_item(ActContext& ctx, std::string_view, std::string_view action) { return act(ctx, action); }

namespace {
ActResult later(std::string_view action) { return ActResult::fail(std::format("`{}` is not made yet", action)); }
}  // namespace

ActResult Manipulator::select(ActContext&, const SelectArgs&) { return later("select"); }
ActResult Manipulator::select_all(ActContext&) { return later("select_all"); }
ActResult Manipulator::select_in(ActContext&, const SelectInArgs&) { return later("select_in"); }
ActResult Manipulator::next_item(ActContext&) { return later("next_item"); }
ActResult Manipulator::previous_item(ActContext&) { return later("previous_item"); }
ActResult Manipulator::deselect(ActContext&) { return later("deselect"); }
ActResult Manipulator::transform(ActContext&, const TransformArgs&) { return later("transform"); }
ActResult Manipulator::move_by(ActContext&, const MoveByArgs&) { return later("move_by"); }
ActResult Manipulator::set_bounds(ActContext&, const SetBoundsArgs&) { return later("set_bounds"); }
ActResult Manipulator::resize(ActContext&, const ResizeArgs&) { return later("resize"); }
ActResult Manipulator::align(ActContext&, const AlignArgs&) { return later("align"); }
ActResult Manipulator::distribute(ActContext&, const DistributeArgs&) { return later("distribute"); }

}  // namespace omui
