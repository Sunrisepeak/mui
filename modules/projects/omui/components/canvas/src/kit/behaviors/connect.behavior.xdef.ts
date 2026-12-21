// canvas-kit's connect (D-401): ⌥-dragging from a node to another connects
// them; Esc drops it. The gesture is this file; the preview (drawn while it
// connects), the edge and the nodes' `connect` and `disconnect` are the
// kit's native part.

import { defineBehavior } from "omui/define";

export default defineBehavior({
  connect: {
    on: "canvas",
    initial: "idle",
    priority: 50,
    doc: "⌥-drag from a node to another connects them; Esc drops it.",

    states: {
      idle: {
        on: {
          pointer_down: { when: "hit != null && pointer.button == 'left' && mods.alt", to: "connecting", do: ["capture()", "connect_from(hit.node, pointer.x, pointer.y)"] },
        },
      },
      connecting: {
        on: {
          pointer_move: { do: ["connect_over(over, pointer.x, pointer.y)"] },
          pointer_up: { to: "idle", do: ["connect_made()"] },
          pointer_cancel: { to: "idle", do: ["connect_drop()"] },
          key: { when: "key == 'Escape'", to: "idle", do: ["connect_drop()"] },
        },
      },
    },
  },
});
