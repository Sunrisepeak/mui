module omui.ui.palette;

import std;
import omui.core;
import omui.view;

namespace omui {

void CommandKeys::style(const Theme&, mlibs::layout::Style& s) const {
    s.direction = mlibs::layout::Direction::column;
    s.align_items = mlibs::layout::Align::stretch;
}

bool CommandKeys::on_event(EventContext& ctx, const InputEvent& e) {
    const auto* key = std::get_if<KeyEvent>(&e);
    if (!key || key->kind != KeyKind::down || props.keymap.empty()) return false;
    const palette::Binding* bound = palette::keymap(props.keymap).find(key->key, key->mods, props.scopes);
    if (!bound) return false;
    const palette::CommandSet& set = palette::command_set(props.set.empty() ? "default" : props.set);
    const palette::Command* command = set.find(bound->command);
    if (!command) return false;
    if (command->asks() || !std::ranges::all_of(command->params, &palette::Param::optional)) {
        emit_asked(command->id);
        return true;
    }
    const std::string id = command->id;  // what runs may make the set anew
    // As who pressed it: what is the person's is refused to anyone else.
    const palette::Outcome outcome = set.run(*command, {}, {}, ctx.actor ? *ctx.actor : Actor{"program", "unknown", {}});
    emit_ran(id, outcome.ok, outcome.text);
    return true;
}

void CommandKeys::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
}

}  // namespace omui
