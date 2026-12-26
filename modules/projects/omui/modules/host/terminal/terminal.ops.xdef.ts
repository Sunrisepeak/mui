// A terminal's picture as a subject of the agent kernel (D-173; terminal design §4): what an Agent reads of an
// application shown in a terminal's character cells — the frame as text, each cell's colours and style, and from
// a cell back to the node that drew it. The interface itself (`ui.*`) is served beside it as a window's is.
// ops-gen makes the table (src/catalog.cppm) and the listings (src/terminal.ops.json, terminal.ops.md).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "terminal",
  module: "omui.host.terminal",
  namespace: "omui::terminal",
  generated: "src",
  doc: "Read an application's picture in a terminal: its cells as text, their colours and style, and what drew one. Beside the interface (`ui`) the subject `terminal` is the picture in cells: it observes and traces and changes nothing, as control is the interface's. Pixels and vectors are not here: `ui.capture` is refused in a terminal, so the text is read; images and effects are not drawn in cells.",
  operations: [
    {
      name: "terminal.frame",
      effect: "read",
      summary: "The frame as the terminal shows it: its size in cells, the grid in the interface's pixels, its text a row a line; with `cells`, each cell's grapheme, colours (#rrggbb), style and the node that drew it",
      params: [{ name: "cells", type: "bool", doc: "each cell too, row by row (the text alone when not given)", optional: true }],
      result: "json",
    },
    {
      name: "terminal.at",
      effect: "read",
      summary: "What drew a cell: its grapheme, colours and style, and the node that drew it last — its id and path in the interface — with the point in the interface's pixels a pointer there would hit",
      params: [{ name: "at", type: "json", doc: "[column, row], from 0 at the top left" }],
      result: "json",
    },
  ],
  tasks: [
    {
      name: "read-the-screen",
      summary: "Read what the terminal shows, a row a line",
      doc: "`terminal.frame` gives the size in cells, the grid (a cell in the interface's pixels) and the text a row a line: read it as a person reads the screen. Colours and style are in the frame with `cells`: ask only when they are in question, as it costs about 60 bytes a cell. After a change, read `terminal.frame` again: the text is what a person now sees, and the subject's state hash changes only if a cell did.",
      steps: [
        { op: "terminal.frame" },
      ],
    },
    {
      name: "ask-what-drew-a-cell",
      summary: "Go from a cell back to the node that drew it",
      doc: "To act where something is shown, take the cell to its node: `terminal.at` with `[column, row]` gives the node's path and the point a pointer there would hit. The interface is operated as in a window, `ui.*` by id (actions, focus, values), or by input as a person's devices give it where the application allows agent input; nothing about the interface is terminal-specific. Its facts (`ui.timeline`, `ui.explain`) say why it shows what it does; the picture only shows it.",
      steps: [
        { op: "terminal.at", at: [2, 1] },
      ],
    },
  ],
});
