// omui.ui.palette:keys — a box whose unclaimed chords run commands (command_keys).
export module omui.ui.palette:keys;

import std;
import omui.core;
import omui.view;
import :commands;
import :keymap;
import :command_keys_contract;

export namespace omui {

class CommandKeys : public CommandKeysContract<CommandKeys> {
public:
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
};

}  // namespace omui
