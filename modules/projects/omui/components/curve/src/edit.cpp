module omui.ui.curve;

import std;
import omui.core;
import omui.view;
import omui.ui.base;
import hanim.core;

namespace omui {

namespace {
ActResult later(std::string_view action) { return ActResult::fail(std::format("`{}` is not made yet", action)); }
}  // namespace

ActResult CurveEditor::select(ActContext&, const Value&) { return later("select"); }
ActResult CurveEditor::move_key(ActContext&, const MoveKeyArgs&) { return later("move_key"); }
ActResult CurveEditor::set_handle(ActContext&, const SetHandleArgs&) { return later("set_handle"); }
ActResult CurveEditor::set_ease(ActContext&, const SetEaseArgs&) { return later("set_ease"); }
ActResult CurveEditor::to_bezier(ActContext&, const ToBezierArgs&) { return later("to_bezier"); }
ActResult CurveEditor::add_key(ActContext&, const AddKeyArgs&) { return later("add_key"); }
ActResult CurveEditor::remove_key(ActContext&, const RemoveKeyArgs&) { return later("remove_key"); }
ActResult CurveEditor::next_item(ActContext&) { return later("next_item"); }
ActResult CurveEditor::previous_item(ActContext&) { return later("previous_item"); }
ActResult CurveEditor::next_curve(ActContext&) { return later("next_curve"); }
ActResult CurveEditor::previous_curve(ActContext&) { return later("previous_curve"); }
ActResult CurveEditor::nudge(ActContext&, const NudgeArgs&) { return later("nudge"); }
ActResult CurveEditor::zoom(ActContext&, const ZoomArgs&) { return later("zoom"); }
ActResult CurveEditor::pan(ActContext&, const PanArgs&) { return later("pan"); }
ActResult CurveEditor::fit(ActContext&) { return later("fit"); }

}  // namespace omui
