// omui.ui.viewport — a 3D scene seen from an orbiting camera, as a component.
//
//     viewport({.id = "scene", .scene = Value(...), .tool = "rotate", .yaw = 30})
//
// Objects with a place, a turn and a size, drawn by mrender's mesh pass (the CPU reference), a grid of the ground
// under them, the chosen object outlined, and handles on it that move, turn or scale it (mrender.overlay). A click on
// a pixel chooses the object that drew it; a press on a handle and a drag is ONE action of the person's — one entry
// of the window's history, undone exactly — and `edited` hands out the scene as it now is. The camera orbits (a drag
// on the background), pans (right or middle button, or Shift) and dollies (the wheel). An agent does all of it through
// the actions, on the node or on any object and handle as an item of its own.
export module omui.ui.viewport;

export import :scene_viewport_contract;
export import :model;
export import :view;
