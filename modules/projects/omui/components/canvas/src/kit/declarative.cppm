// omui.ui.canvas.kit:declarative — behaviours as data
// (view-data-files §5): a statechart in a *.behavior.xdef.ts, run by C++. The
// kit reads the JSON the module evaluates to (D-139; the build embeds it,
// xdef snapshot writes it out).
//
//     // group-drag.behavior.xdef.ts
//     export default defineBehavior({
//       "group-drag": {
//         on: "canvas",
//         initial: "idle",
//         states: {
//           idle: { on: { pointer_down: { when: "hit != null && hit.kind == 'group.label'", to: "dragging", do: ["capture()"] } } },
//           dragging: {
//             on: {
//               pointer_move: { do: ["move(hit.node, delta.world)"] },
//               pointer_up: { to: "idle", do: ["commit('group.moved', hit.node)"] },
//             },
//           },
//         },
//         actions: {   // what it adds to a node's actions
//           nudge: { when: "node.kind == 'group.label'", args: { dx: "f64", dy: "f64" }, do: ["move(node.key, {'x': args.dx, 'y': args.dy})"] },
//         },
//       },
//     });
//
// A state's `on` maps events — pointer_down, pointer_move, pointer_up,
// pointer_cancel, tap, key — to a transition or a list of them (the first
// whose `when` holds is taken); a transition may go `to` another state (none:
// internal, nothing exited or entered) and `do` operations; a state may have
// `entry` and `exit` operations, `states` with their `initial`, or be
// `parallel` (D-400). The file compiles to an mlibs.statechart chart and an
// action table and runs on the kernel's `Run` (CV1.4–CV1.5): an event writes
// its record, takes one step, and the operations run in the order of the
// run's effects (exits, the transitions', entries). `when` reads the record's
// fields (`hit`, `hit.kind`, `pointer.x`, `mods.alt`, `key`,
// `size(selection)` …) and the variables `vars` declares, as the chart's
// inputs (D-399); the operations' arguments are expressions
// (view-data-files §4) over what the event says (`pointer`, `press`, `delta`,
// `travel`, `hit`, `over`, `mods`, `key`) and the canvas (`selection`,
// `zoom`, `vars`, `state`). The operations are the canvas's
// (behavior_operations()); everything is checked when the file loads — a
// misspelt state, event, operation or name, or a condition the chart cannot
// read, is a problem with its place, not a surprise later. Nothing here runs
// a script: the per-frame path stays native.
export module omui.ui.canvas.kit:declarative;

import std;

export namespace omui::world {

struct BehaviorProblem {
    std::string file;
    int         line = 0;
    int         column = 0;
    std::string message;
    std::string hint;
    std::string pointer;  // the value it is about, in the JSON: /behavior/<name>/states/idle/on/tap/to

    // file:line:column: message (hint)
    [[nodiscard]] std::string text() const;
};

using BehaviorProblems = std::vector<BehaviorProblem>;

// Reads a behaviour file's JSON (`{"behavior": {<name>: …}}`) and registers
// what it declares by name. Again (the file changed), it replaces it: canvases
// made after use the new one, and those running it go on with it from their next
// event, in the states and with the variables it still has (CV1.9). A built-in's
// name keeps its native part (D-401): its operations, its fields and its drawing.
// Answers the names. A file: its `.behavior.xdef.json`.
[[nodiscard]] std::expected<std::vector<std::string>, BehaviorProblems> load_behaviors(std::string_view text, std::string_view file = "<behaviour>");
[[nodiscard]] std::expected<std::vector<std::string>, BehaviorProblems> load_behavior_file(const std::filesystem::path& file);
// The same reading, nothing registered: the names it declares, or every problem.
[[nodiscard]] std::expected<std::vector<std::string>, BehaviorProblems> check_behaviors(std::string_view text, std::string_view file = "<behaviour>");

// What a declarative behaviour can do and read: its operations with their
// signatures, and the names its expressions see.
struct BehaviorOperation {
    std::string_view name;
    std::string_view signature;  // "move(target, delta)"
    std::string_view doc;
};
[[nodiscard]] std::span<const BehaviorOperation> behavior_operations() noexcept;
// The events a state answers: pointer_down, pointer_move, pointer_up, pointer_cancel, tap, key.
[[nodiscard]] std::span<const std::string_view> behavior_events() noexcept;

}  // namespace omui::world
