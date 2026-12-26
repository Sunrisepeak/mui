// A graph to look at and edit by hand: nodes with ports, edges between them, a layered layout, seen through a camera
// that pans and zooms (omui.ui.canvas's). A node is moved by dragging it, an edge drawn by dragging from an output to a
// node; every gesture is performed as the person's one action, so it is one entry of the window's history, and
// `edited` hands out what it made. It holds no document and no history of its own: a state machine's designer, a node
// network's editor map their documents to `graph` and an edit back.
import { defineContract } from "openmui/define";

export default defineContract({
  graph_editor: {
    role: "canvas",
    spec: "0.1",
    doc: "A graph edited by hand: nodes with ports, edges between them, a layered layout, selection, pan and zoom; every gesture one action.",
    props: {
      graph: {
        type: "any",
        default: null,
        bindable: true,
        doc: "{ nodes: [{ id, label?, kind?, at?: [x, y], size?: [w, h], inputs?: [port], outputs?: [port], locked? }], edges: [{ id?, from: \"a\" | \"a.out\", to: \"b\" | \"b.in\", label? }] }: nodes without `at` are laid out.",
      },
      selected: {
        type: "string",
        default: "",
        bindable: true,
        doc: "What is chosen: a node (`node.<id>`) or an edge (`edge.<id>`); empty: nothing.",
      },
      x: { type: "f64", default: 0, bindable: true, doc: "The graph point at the centre of the view, x." },
      y: { type: "f64", default: 0, bindable: true, doc: "The graph point at the centre of the view, y." },
      zoom: { type: "f64", default: 1, bindable: true, doc: "Screen pixels per graph unit." },
      flow: { type: "string", default: "down", doc: "The way a layout runs and ports face: `down` (inputs on top, outputs below) or `right` (inputs on the left)." },
      snap: { type: "f64", default: 8, doc: "A moved node's place goes to multiples of this; 0: free. Ctrl (Cmd on Apple platforms) held while dragging: free." },
      grid: { type: "bool", default: true, doc: "Dots under the graph at the snap's spacing." },
      disabled: { type: "bool", default: false, doc: "Shown, not edited." },
      label: { type: "string", default: "Graph", doc: "Its name." },
    },
    events: {
      changing: { args: { what: "string", item: "string" }, coalesce: "frame", doc: "While a gesture is under way: what it would make (`move_node`, `connect`) and the item." },
      edited: { args: { what: "string", item: "string", graph: "any" }, doc: "An edit was made (a gesture's end, a key, an agent): what, where, and the graph as it now is." },
      chosen: { args: { item: "string" }, doc: "Another is chosen than before (its address; empty: nothing), by hand, by a key or by an agent." },
      opened: { args: { item: "string" }, doc: "A node was opened: a double click, or Enter on the chosen one (a designer goes into it)." },
    },
    actions: {
      select: { effect: "reversible", args: { item: "string" }, doc: "Chooses a node or an edge by its address (empty: nothing)." },
      deselect: { effect: "reversible", doc: "Chooses nothing." },
      move_node: { effect: "reversible", args: { node: "string", x: "f64", y: "f64" }, doc: "Puts a node's top-left at x, y." },
      add_node: {
        effect: "reversible",
        args: { node: "any" },
        doc: "Adds a node ({ id, label?, kind?, at?, size?, inputs?, outputs? }); an id already used gets a number, one without `at` goes below the others.",
      },
      remove_node: { effect: "reversible", args: { node: "string" }, doc: "Takes a node out, and its edges with it." },
      connect: {
        effect: "reversible",
        args: { from: "string", to: "string", label: "string" },
        doc: "Draws an edge from an output (`a` or `a.out`) to an input (`b` or `b.in`), labelled (empty: none); its id is in the answer.",
      },
      disconnect: { effect: "reversible", args: { edge: "string" }, doc: "Takes an edge out." },
      relabel: { effect: "reversible", args: { item: "string", label: "string" }, doc: "Names a node or an edge (its address)." },
      set_graph: { effect: "reversible", args: { graph: "any" }, doc: "Replaces the whole graph: what takes back adding, removing and laying out exactly." },
      layout: { effect: "reversible", doc: "Places every node by layers along `flow` (the fewest crossings it finds), then shows them all." },
      delete_selected: { effect: "reversible", doc: "Takes out the chosen node or edge." },
      next_item: { effect: "reversible", doc: "Chooses the next node in reading order (the first when none is chosen)." },
      previous_item: { effect: "reversible", doc: "Chooses the node before." },
      nudge: { effect: "reversible", args: { dx: "f64", dy: "f64" }, doc: "Moves the chosen node by dx, dy (graph units)." },
      zoom_by: { effect: "reversible", args: { factor: "f64", x: "f64", y: "f64" }, doc: "Scales the view about a graph point (a factor above 1 zooms in)." },
      pan: { effect: "reversible", args: { dx: "f64", dy: "f64" }, doc: "Moves the view by dx, dy (graph units)." },
      fit: { effect: "reversible", doc: "Shows every node, with room round them." },
    },
    keys: { Delete: "delete_selected", Backspace: "delete_selected", "0": "fit", Escape: "deselect" },
    parts: { grid: {}, node: {}, port: {}, edge: {}, label: {} },
  },
});
