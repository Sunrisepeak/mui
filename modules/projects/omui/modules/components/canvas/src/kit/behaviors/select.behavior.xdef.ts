// canvas-kit's select (D-401): a click chooses a node (⇧ adds or takes it
// out), a click on the background clears; a drag on the background with ⇧
// (or always, with `select:marquee`) draws a marquee that chooses what it
// touches; Esc clears, ⌘/Ctrl-A chooses what is in view. The gesture is
// this file; the marquee's geometry, the selection's outlines and the nodes'
// `select` and `deselect` are the kit's native part.

import { defineBehavior } from "omui/define";

export default defineBehavior({
  select: {
    on: "canvas",
    initial: "choosing",
    priority: 30,
    doc: "Chooses nodes: a click, ⇧ to add or take out, a marquee, Esc, ⌘/Ctrl-A.",

    states: {
      choosing: {
        initial: "idle",
        on: {
          tap: [
            { when: "(pointer.button == 'left' || pointer.button == 'none') && hit == null && !mods.shift", do: ["clear_selection()"] },
            { when: "(pointer.button == 'left' || pointer.button == 'none') && hit == null" },
            { when: "(pointer.button == 'left' || pointer.button == 'none') && mods.shift", do: ["toggle_selection(hit.node)"] },
            { when: "pointer.button == 'left' || pointer.button == 'none'", do: ["select(hit.node)"] },
          ],
          key: [
            { when: "key == 'Escape' && size(selection) > 0", do: ["clear_selection()"] },
            { when: "key == 'A' && (mods.ctrl || mods.meta)", do: ["select_in_view()"] },
          ],
        },
        states: {
          idle: {
            on: {
              pointer_down: { when: "hit == null && pointer.button == 'left' && pointer.clicks < 2 && (vars.args == 'marquee' || mods.shift)", to: "marquee", do: ["capture()", "marquee_from(pointer.world.x, pointer.world.y, mods.shift)"] },
            },
          },
          // Drawn by the native part while it is here.
          marquee: {
            on: {
              pointer_move: { do: ["marquee_to(pointer.world.x, pointer.world.y)"] },
              pointer_up: { to: "idle" },
              pointer_cancel: { to: "idle" },
            },
          },
        },
      },
    },
  },
});
