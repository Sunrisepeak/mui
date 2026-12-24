// The bar over the window of Meng Studio: its title bar and its state in one (the window's design, §8). What stands in it
// is put in by code, a slot each; where it stands, how much room it has and what leaves first where there is not room for
// all is said here, and is designed while the window is open.
//
// A row that folds (`overflow: "fold"`) shows what has room for it, whole: the lowest `priority` leaves first, 0 never.
// The words of an item have a priority of their own, 1 to 4, so words leave before icons. `more` lists what left.
import { defineView } from "openmui/define";

// What code puts at `slot`, and when it leaves.
const place = (slot: string, priority = 0) => ({
  type: "row",
  id: `workbench.bar.${slot}`,
  props: { align: "center", shrink: 0, overflow: "fold", priority },
  children: [{ slot }],
});
// One side: half of what the middle leaves, so the middle stands still whoever comes and goes.
const side = { height: "100%", grow: 1, basis: 0, min_width: 0, align: "center", gap: 2, overflow: "fold" };
const room = (at: "start" | "end", beside: number) => ({ type: "box", props: { width: { expr: `room.${at} + ${beside}` }, shrink: 0 } });

export default defineView({
  omui: "0.1",
  view: {
    name: "The bar of the window",
    signals: { room: { type: "map", provided: true } },
    root: {
      type: "row",
      id: "workbench.bar",
      props: { height: 40, shrink: 0, align: "center", background: "surface_variant", window_area: "drag" },
      children: [
        // What this is.
        {
          type: "row",
          id: "workbench.bar.start",
          props: side,
          children: [
            room("start", 8),
            place("studio", 20),
            // Its name grows shorter where there is no room; it never leaves.
            { type: "row", id: "workbench.bar.project", props: { align: "center", shrink: 1, min_width: 48 }, children: [{ slot: "project" }] },
            place("undo", 6),
            place("redo", 5),
            { type: "more", id: "workbench.bar.start.more", props: { label: { tr: "studio.window.more" } } },
          ],
        },
        // What goes on, and the way to everything.
        { type: "row", id: "workbench.bar.now", props: { width: "28%", min_width: 160, max_width: 420, shrink: 0 }, children: [{ slot: "now" }] },
        // Who is here and what they may; then what is in use and how it runs.
        {
          type: "row",
          id: "workbench.bar.end",
          props: { ...side, justify: "end" },
          children: [
            place("people"),
            place("waiting"),
            place("level", 21),
            place("review", 20),
            place("stop"),
            { type: "box", props: { width: 1, height: 16, shrink: 0, background: "border_strong" } },
            place("items"),
            { type: "more", id: "workbench.bar.end.more", props: { label: { tr: "studio.window.more" } } },
            room("end", 6),
          ],
        },
      ],
    },
  },
});
