// A 3D viewport to look through and edit by hand: an mrender scene (objects with a place, a turn and a size) seen from
// an orbiting camera, a grid under it, the chosen object outlined, and handles on it that move, turn or scale it. A
// click on a pixel chooses the object that drew it; a drag on a handle is ONE action of the person's — one entry of
// the window's history, undone exactly — and `edited` hands out the scene as it now is. It holds no document and no
// history of its own: an editor maps its document to `scene` and an edit back.
import { defineContract } from "openmui/define";

export default defineContract({
  scene_viewport: {
    role: "canvas",
    spec: "0.1",
    doc: "A 3D scene seen from an orbiting camera, with a grid, outlines and handles that move, turn or scale the chosen object; every gesture one action.",
    props: {
      scene: {
        type: "any",
        default: null,
        bindable: true,
        doc: "{ objects: [{ id, name?, mesh: \"box\" | \"sphere\" | \"cylinder\" | \"plane\" | { path, parts?, thickness? } | { path, parts?, turned: true } | { named } | n, colour?: [r, g, b], material?: n, position?: [x, y, z], rotation?: [x, y, z, w], scale?: [x, y, z], locked?, hidden? }], lights?: [{ kind: \"sun\" | \"point\", toward?, at?, colour?, intensity?, range? }] }: `path` is a region of the x–y plane (SVG path data, its arcs circles), `parts` a name for each of its edges, `thickness` along +z (0: flat); `named` a shape the window's host gives by that name; an object's `colour` is as a display shows it (red, green, blue in 0…1); a number for `mesh` or `material` is the owner's own (Viewport::use).",
      },
      selected: {
        type: "string",
        default: "",
        bindable: true,
        doc: "What is chosen: an object (`object.<id>`) or a part of one (`object.<id>/<part>`: a box's `top`, a plate's `hole-1`); empty: nothing.",
      },
      picks: { type: "enum", values: ["objects", "parts"], default: "objects", doc: "What a press chooses: the object under it, or the part of its shape there." },
      tool: { type: "string", default: "translate", bindable: true, doc: "What the handles do: `translate`, `rotate` or `scale`." },
      space: { type: "string", default: "world", doc: "The handles' axes: `world`, or `local` (the chosen object's own; a scale is always along them)." },
      yaw: { type: "f64", default: 35, bindable: true, doc: "The camera's turn about the target, degrees (0: looking along −z from +z)." },
      pitch: { type: "f64", default: 25, bindable: true, doc: "The camera's height above the target's level, degrees (−89 … 89)." },
      distance: { type: "f64", default: 9, bindable: true, doc: "The camera's distance from the target." },
      x: { type: "f64", default: 0, bindable: true, doc: "The target, x." },
      y: { type: "f64", default: 0, bindable: true, doc: "The target, y." },
      z: { type: "f64", default: 0, bindable: true, doc: "The target, z." },
      fov: { type: "f64", default: 50, doc: "The camera's angle of view, top to bottom, degrees." },
      snap: { type: "f64", default: 0.25, doc: "A moved object's place goes to multiples of this; 0: free. Ctrl (Cmd on Apple platforms) held while dragging: free." },
      snap_angle: { type: "f64", default: 15, doc: "A turn goes to multiples of this many degrees; 0: free." },
      snap_scale: { type: "f64", default: 0.1, doc: "A scale goes to multiples of this; 0: free." },
      grid: { type: "bool", default: true, doc: "The ground's grid, under the objects." },
      handles: { type: "bool", default: true, doc: "The chosen object's handles." },
      disabled: { type: "bool", default: false, doc: "Shown, not edited." },
      label: { type: "string", default: "3D viewport", doc: "Its name." },
    },
    events: {
      changing: { args: { what: "string", item: "string" }, coalesce: "frame", doc: "While a gesture is under way: what it would make (`move_object`, `rotate_object`, `scale_object`) and the object." },
      edited: { args: { what: "string", item: "string", scene: "any" }, doc: "An edit was made (a gesture's end, a key, an agent): what, where, and the scene as it now is." },
      picked: { args: { item: "string" }, doc: "A click on a pixel chose the object that drew it, or the part of it there (`picks`; empty: the background)." },
      hovered: { args: { item: "string" }, doc: "What is under the pointer changed: as `picked` would choose it there (empty: nothing, the background or a handle)." },
    },
    actions: {
      select: { effect: "reversible", args: { item: "string" }, doc: "Chooses an object, or a part of one, by its address (empty: nothing)." },
      deselect: { effect: "reversible", doc: "Chooses nothing." },
      set_transform: {
        effect: "reversible",
        args: { object: "string", position: "any", rotation: "any", scale: "any" },
        doc: "Puts an object's place [x, y, z], turn [x, y, z, w] and size [x, y, z] (null leaves that one as it is); what a drag of a handle makes, as one action.",
      },
      move_object: { effect: "reversible", args: { object: "string", x: "any", y: "any", z: "any" }, doc: "Puts an object at x, y, z (a number each; null leaves that one where it is)." },
      rotate_object: { effect: "reversible", args: { object: "string", axis: "string", degrees: "f64" }, doc: "Turns an object about the world's `x`, `y` or `z` by degrees, from the turn it has." },
      scale_object: { effect: "reversible", args: { object: "string", x: "any", y: "any", z: "any" }, doc: "Puts an object's size at x, y, z (a number each; null leaves that one as it is)." },
      add_object: { effect: "reversible", args: { object: "any" }, doc: "Adds an object ({ id, mesh, … }); an id already used gets a number." },
      remove_object: { effect: "reversible", args: { object: "string" }, doc: "Takes an object out." },
      drag_handle: {
        effect: "reversible",
        args: { handle: "string", by: "f64", then: "f64" },
        doc: "The chosen object's handle `x`, `y`, `z` (an arrow, a ring or a cube) taken by `by` — a distance, degrees or a factor; the plane handles `xy`, `yz`, `zx` take `by` along the first and `then` along the second: the edit the pointer's drag makes, in one action.",
      },
      set_scene: { effect: "reversible", args: { scene: "any" }, doc: "Replaces the whole scene: what takes back adding and removing exactly." },
      next_item: { effect: "reversible", doc: "Chooses the next object in the scene's order (the first when none is chosen)." },
      previous_item: { effect: "reversible", doc: "Chooses the object before." },
      nudge: { effect: "reversible", args: { dx: "f64", dy: "f64", dz: "f64" }, doc: "Moves the chosen object by dx, dy, dz." },
      set_camera: {
        effect: "reversible",
        args: { yaw: "any", pitch: "any", distance: "any", x: "any", y: "any", z: "any" },
        doc: "Puts the camera: the turn and height (degrees), the distance and the target (a number each; null leaves that one as it is); what takes back every other camera action exactly.",
      },
      orbit: { effect: "reversible", args: { yaw: "f64", pitch: "f64" }, doc: "Turns the camera about the target by yaw and pitch degrees." },
      zoom_by: { effect: "reversible", args: { factor: "f64" }, doc: "Moves the camera toward the target (a factor above 1 comes closer)." },
      pan: { effect: "reversible", args: { dx: "f64", dy: "f64" }, doc: "Moves the target along the camera's right and up by dx, dy (world units)." },
      frame_selected: { effect: "reversible", doc: "Puts the target on the chosen object (the scene's middle when none is chosen) and the camera at a distance that shows it." },
    },
    keys: { Escape: "deselect", F: "frame_selected" },
    parts: { grid: {}, outline: {}, handle: {} },
  },
});
