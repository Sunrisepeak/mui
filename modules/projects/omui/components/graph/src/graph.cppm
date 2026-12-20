// omui.ui.graph — a graph edited by hand, as a component.
//
//     graph_editor({.id = "states", .graph = Value(...), .flow = "right"})
//
// Nodes with ports and edges between them, laid out by layers along a flow, seen through omui.ui.canvas's camera
// (pan, zoom about the pointer, fit). A node is dragged to move it; an edge is drawn by dragging from an output to a
// node or one of its inputs; the keyboard goes from node to node in reading order, nudges the chosen one, deletes it.
// A gesture is one action of the person's — one entry of the window's history, undone exactly — and `edited` hands
// out the graph as it now is; an agent does the same through the actions, on the node or on any node or edge as an
// item of its own.
export module omui.ui.graph;

export import :graph_editor_contract;
export import :model;
export import :view;
