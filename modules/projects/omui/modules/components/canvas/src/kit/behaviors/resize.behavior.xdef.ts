// canvas-kit's resize (D-401): handles on the one chosen node, its corners
// and sides; ⇧ on a corner keeps its proportions; no side passes the one
// across (8 px on screen at least); Esc puts it back. The gesture is this
// file; the handles (where they are, drawn), the new rectangle (snapped) and
// the nodes' `resize` are the kit's native part.

import { defineBehavior } from "omui/define";

export default defineBehavior({
  resize: {
    on: "canvas",
    initial: "idle",
    priority: 60,
    doc: "Resizes the one chosen node by its handles; ⇧ keeps proportions; Esc puts it back.",

    states: {
      idle: {
        on: {
          pointer_down: { when: "pointer.button == 'left' && handle >= 0", to: "resizing", do: ["capture()", "hold_handle(handle, pointer.world.x, pointer.world.y)"] },
        },
      },
      resizing: {
        exit: ["let_go()"],
        on: {
          pointer_move: { do: ["resize_to(pointer.world.x, pointer.world.y, mods.shift)"] },
          pointer_up: { to: "idle", do: ["commit_resized()"] },
          pointer_cancel: { to: "idle", do: ["put_back()"] },
          key: { when: "key == 'Escape'", to: "cancelled", do: ["put_back()"] },
        },
      },
      cancelled: {
        on: {
          pointer_up: { to: "idle" },
          pointer_cancel: { to: "idle" },
        },
      },
    },
  },
});
