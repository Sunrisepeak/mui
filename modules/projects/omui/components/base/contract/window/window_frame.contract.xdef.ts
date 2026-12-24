// A window's own frame (D-75): drawn by the interface when the window is
// framework-drawn — a shadow around it, its rounded edge, a title bar with
// the title and the buttons — and nothing but its content in a native
// window, whose system draws the frame. Its title bar moves the window and
// its edges (the shadow's reach) resize it, through the system, so snapping
// and fullscreen still work (window_area_at). It follows the window: no
// shadow or corners when maximized, tiled or fullscreen or when the window
// shows nothing behind it, a muted title bar when another window is active. Its actions are the window.* verbs, so a
// button, a shortcut and an agent close it the same way. An application may
// give it its own bar (`bar`): its first child, laid out as the title bar from
// edge to edge, the buttons over the room it keeps clear (window().bar_room);
// its empty parts move the window, what can be operated in it is operated. In
// a native window it is the first row of the content.
import { defineContract } from "openmui/define";

export default defineContract({
  window_frame: {
    role: "window",
    spec: "0.1",
    children: "any",
    doc: "A window's own frame: shadow, edge, title bar and buttons, drawn by the interface.",
    props: {
      title: { type: "string", default: "", bindable: true, doc: "The title, shown in the title bar unless it has a bar; also the window's accessible name." },
      bar: {
        type: "bool",
        default: false,
        doc: "Its first child is the application's bar: laid out in the title bar's place, instead of the title. The window's own buttons take the colours of the theme scope `bar`, where the application has one.",
      },
      controls: {
        type: "enum",
        values: ["system", "end", "start", "none"],
        default: "system",
        doc: "Where the buttons are: where the system puts them (the start on macOS, else the end), the title bar's end or start, or nowhere.",
      },
      look: {
        type: "enum",
        values: ["system", "standard", "traffic"],
        default: "system",
        doc: "The buttons' look: the system's (circles on macOS), square glyph buttons, or three coloured circles.",
      },
      title_bar: { type: "f64", default: 36, doc: "The title bar's height, logical pixels." },
      radius: { type: "f64", default: 10, doc: "The frame's corner radius, logical pixels (none when maximized)." },
      corners: { type: "enum", values: ["all", "top"], default: "all", doc: "Which corners the radius rounds: all four, or the title bar's two, the content's square." },
      shadow: {
        type: "f64",
        default: 16,
        doc: "How far the shadow reaches around the frame, logical pixels; it is also where the frame resizes (none when maximized).",
      },
      resize: { type: "f64", default: 6, doc: "How far in from the frame's edge resizing reaches, logical pixels." },
      minimizable: { type: "bool", default: true, doc: "Whether it has a minimize button." },
      maximizable: { type: "bool", default: true, doc: "Whether it has a maximize button, and a double click on the title bar maximizes." },
    },
    actions: {
      minimize: { effect: "reversible", doc: "Minimizes the window (window.minimize)." },
      toggle_maximize: { effect: "reversible", doc: "Maximizes the window, or restores it (window.toggle_maximize)." },
      close: { effect: "reversible", doc: "Closes the window; the application may keep it open to save first (window.close)." },
    },
    parts: { shadow: {}, edge: {}, title_bar: {}, title: {} },
    motion: { active: "motion.fast" },
  },
});
