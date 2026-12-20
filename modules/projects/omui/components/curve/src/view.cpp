module omui.ui.curve;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import hanim.core;

namespace omui {

void CurveEditor::mounted() { read(); }

void CurveEditor::prop_changed(CurveEditorProp p) {
    if (p == CurveEditorProp::curves) read();
    changed();
}

void CurveEditor::read() {
    problem_.clear();
    if (auto curves = curve::read(props.curves)) curves_ = std::move(*curves);
    else curves_.clear(), problem_ = std::move(curves.error());
}

void CurveEditor::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size CurveEditor::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    size_ = {width.value_or(480), height.value_or(320)};
    return size_;
}

void CurveEditor::paint(PaintContext& ctx) const {
    ctx.list.fill_rect({0, 0, ctx.size.width, ctx.size.height}, ctx.theme.color("surface"));
}

bool CurveEditor::on_event(EventContext&, const InputEvent&) { return false; }

void CurveEditor::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    if (!problem_.empty()) node.description = problem_;
    node.value = curve::write(curves_);
}

std::vector<spec::SemanticNode> CurveEditor::virtual_items(std::string_view) const { return {}; }
std::optional<spec::SemanticNode> CurveEditor::virtual_item(std::string_view, std::string_view) const { return std::nullopt; }
ActResult CurveEditor::act_item(ActContext& ctx, std::string_view, std::string_view action) { return act(ctx, action); }

}  // namespace omui
