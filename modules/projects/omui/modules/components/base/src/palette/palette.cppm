// omui.ui.palette — a palette of commands from any catalog, and keymap@1: the feature `palette` of omui.ui.base.
//
//     auto& set = omui::palette::command_set("workbench");
//     set.add_catalog("hanim", hanim_ops, [&](const palette::Call& call) { return session.run(call); });
//     omui::palette::keymap("workbench") = *omui::palette::Keymap::read(text, "workbench.keymap.xdef.json");
//     omui::catalog_palette({.id = "commands", .keymap = "workbench", .set = "workbench"});
//     omui::command_keys({.id = "keys", .keymap = "workbench", .set = "workbench"}, {…});   // its chords run them
//
// Every operation of a catalog is a command: found by its name, its summary or the words its catalog gives it,
// listed with the keys the keymap binds it to, run at once when it asks nothing and otherwise by asking the field for
// each argument in turn, then for a last Enter when it cannot be taken back or reaches outside. An agent runs the
// same commands by id with their arguments as data. The keymap is data — keymap@1, owned by this package (D-209) —
// and reports its conflicts, which it does not resolve. (`command_palette` in omui.ui.base is the simpler one: the
// application's verbs that take no arguments.)
export module omui.ui.palette;

export import :commands;
export import :keymap;
export import :catalog_palette_contract;
export import :command_keys_contract;
export import :keys;
export import :view;
