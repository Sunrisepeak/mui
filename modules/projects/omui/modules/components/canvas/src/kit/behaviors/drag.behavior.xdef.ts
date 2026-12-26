// canvas-kit's drag (D-401): dragging a node moves it and the rest of the
// selection with it; a kind with a title bar is dragged by the bar. A press
// chooses the node first (⇧ adds); one that does not travel 3 px is a click:
// it chooses that node alone, or with ⇧ takes it out. Esc puts everything
// back. The gesture is this file; what is held, snapping and placing, and the
// nodes' `move_to` are the kit's native part.

import { defineBehavior } from "omui/define";

const press = "hit != null && pointer.button == 'left' && pointer.clicks < 2 && !mods.alt && (!hit.bar || hit.title)";

export default defineBehavior({
  drag: {
    on: "canvas",
    initial: "idle",
    priority: 40,
    doc: "Drags nodes, the selection along; a click chooses; Esc puts them back.",
    vars: { cancelled: "boolean" },

    states: {
      idle: {
        entry: ["set('cancelled', false)"],
        on: {
          pointer_down: [
            { when: `${press} && hit.chosen && mods.shift`, to: "chosen_shift", do: ["capture()", "grab(selection, pointer.world.x, pointer.world.y)"] },
            { when: `${press} && hit.chosen`, to: "chosen", do: ["capture()", "grab(selection, pointer.world.x, pointer.world.y)"] },
            { when: `${press} && mods.shift`, to: "added_shift", do: ["capture()", "add_to_selection(hit.node)", "grab(selection, pointer.world.x, pointer.world.y)"] },
            { when: press, to: "added", do: ["capture()", "select(hit.node)", "grab(selection, pointer.world.x, pointer.world.y)"] },
          ],
        },
      },

      // What a press holds until it is let go: snapping's guides go when it leaves.
      held: {
        initial: "pressed",
        exit: ["let_go()"],
        states: {
          // Pressed, not yet travelled: what a release here is (a click) depends on what was chosen and ⇧ at the press.
          pressed: {
            initial: "added",
            on: {
              pointer_move: { when: "!vars.cancelled && travel.x * travel.x + travel.y * travel.y > 9", to: "dragging", do: ["raise_held(hit.node)", "drag_held(travel.world.x, travel.world.y)"] },
              pointer_cancel: { to: "idle", do: ["put_back()"] },
              key: { when: "key == 'Escape' && !vars.cancelled", do: ["put_back()", "set('cancelled', true)"] },
            },
            states: {
              chosen: { on: { pointer_up: { to: "idle", do: ["select(hit.node)"] } } },
              chosen_shift: { on: { pointer_up: { to: "idle", do: ["toggle_selection(hit.node)"] } } },
              added: { on: { pointer_up: { to: "idle", do: ["select(hit.node)"] } } },
              added_shift: { on: { pointer_up: { to: "idle" } } },
            },
          },
          dragging: {
            on: {
              pointer_move: { do: ["drag_held(travel.world.x, travel.world.y)"] },
              pointer_up: { to: "idle", do: ["commit_held('moved')"] },
              pointer_cancel: { to: "idle", do: ["put_back()"] },
              key: { when: "key == 'Escape'", to: "cancelled", do: ["put_back()"] },
            },
          },
          // Put back: what is left of the gesture changes nothing.
          cancelled: {
            on: {
              pointer_up: { to: "idle" },
              pointer_cancel: { to: "idle" },
            },
          },
        },
      },
    },
  },
});
