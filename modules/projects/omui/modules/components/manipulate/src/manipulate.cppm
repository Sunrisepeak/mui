// omui.ui.manipulate — direct manipulation of boxes, as a component and as arithmetic.
//
//     manipulator({.id = "stage", .items = boxes, .frame = page, .grid_x = 8, .grid_y = 8})
//
// Over a picture (a preview, a canvas of shapes) the chosen boxes get eight handles; a drag moves them or resizes
// the one, meeting the edges and centres of the boxes about it, a frame's, guides and a grid, with the guides it
// meets drawn; a drag on the background is a marquee; align and distribute space what is chosen. A gesture is one
// action of the person's (`transform`: one entry of the window's history, undone to the very numbers) and `edited`
// hands out the boxes as they now are; an agent does the same through the actions, and through every box as an
// item of its own. `manipulate::` is the arithmetic alone — handles, snapping, aligning, distributing, the marquee —
// for whoever draws boxes some other way.
//
//     point_brush({.id = "weights", .points = points, .radius = 12}).on("painted", …)
//
// Points with a value each (a bone's weights on a mesh, a mask) are painted by a round brush: a stroke is handed
// out whole, the values it would leave shown while it is drawn.
//
//     dock_area({.dock_id = "preview", .handle = 28}, {head, view})
//
// An area of a window carried by its head onto another's side or among its tabs; what arranges the areas hears where.
export module omui.ui.manipulate;

export import :geometry;
export import :items;
export import :brush;
export import :manipulator_contract;
export import :point_brush_contract;
export import :dock_area_contract;
export import :dock_area;
export import :view;
export import :point_brush;
