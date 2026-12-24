// canvas-kit's minimap (D-401): the whole scene in a corner, the view
// outlined; a press or a drag in it moves the view there, the map holding
// still meanwhile. The gesture is this file; the panel (where it is, drawn,
// the scene's image) and where a point of it is in the world are the kit's
// native part.

import { defineBehavior } from "omui/define";

export default defineBehavior({
  minimap: {
    on: "canvas",
    initial: "idle",
    priority: 100,
    doc: "The scene in a corner; a press or a drag in it moves the view there.",

    states: {
      idle: {
        on: {
          pointer_down: { when: "pointer.button == 'left' && panel", to: "held", do: ["capture()", "hold_map()", "view_at(pointer.x, pointer.y)"] },
        },
      },
      // The map holds still while it is dragged in.
      held: {
        on: {
          pointer_move: { do: ["view_at(pointer.x, pointer.y)"] },
          pointer_up: { to: "idle" },
          pointer_cancel: { to: "idle" },
        },
      },
    },
  },
});
