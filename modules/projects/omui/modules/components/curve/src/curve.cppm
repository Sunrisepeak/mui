// omui.ui.curve — curves edited by hand, as a component.
//
//     curve_editor({.id = "ease", .curves = Value(...), .snap_x = 0.05, .snap_y = 0.05})
//
// Curves of keys, each with the easing to the next key (hanim's `Ease`): the lines drawn over a grid, a handle
// on each key and on the two Bézier controls of each cubic easing, several curves at once, the view zoomed and
// panned, a time or a value that snaps to a grid, the keys that move between the handles and nudge them. One easing
// picker is one curve of two keys over the unit square. A gesture is one action of the person's — one entry of the
// window's history, undone exactly — and `edited` hands out the curves as they now are; an agent does the same
// through the actions, on the node or on any key or handle as an item of its own.
export module omui.ui.curve;

export import :curve_editor_contract;
export import :model;
export import :view;
