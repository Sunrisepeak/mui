// A canvas's behaviour the designer's cases draw and edit: a card is held by a press, carried by the pointer and let go.
import { defineBehavior } from "omui/define";

export default defineBehavior({
  note: {
    on: "canvas",
    initial: "idle",
    priority: 45,
    vars: { locked: "boolean" },
    states: {
      idle: {
        at: [40, 40],
        on: { pointer_down: { when: "hit != null && !vars.locked", to: "carrying", do: ["capture()"] } },
      },
      carrying: {
        at: [260, 40],
        on: {
          pointer_move: { do: ["move(hit.node, delta.world)"] }, // as far as the pointer went
          pointer_up: { to: "idle", do: ["commit('note.moved', hit.node)"] },
          pointer_cancel: { to: "idle" },
        },
      },
    },
  },
});
