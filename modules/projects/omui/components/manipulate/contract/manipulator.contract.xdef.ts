// Direct manipulation of boxes over a picture: the handles round what is chosen, the snapping to the edges and
// centres of the boxes about it (a frame, guides, a grid) with the guides it shows, a marquee that chooses by
// dragging, align and distribute. It holds no document and no history: a drag is performed as the person's one
// action (`transform`), so it is one entry of the window's history, and `edited` hands out the boxes as they now
// are. It draws over what it manipulates (a preview, a canvas of shapes) and draws nothing of the things themselves.
import { defineContract } from "openmui/define";

export default defineContract({
  manipulator: {
    role: "canvas",
    spec: "0.1",
    doc: "Boxes moved, resized, aligned and chosen by hand: handles, snapping with guides, a marquee; every gesture one action.",
    props: {
      items: {
        type: "any",
        default: [],
        bindable: true,
        doc: "[{ id, name?, x, y, width, height, locked? }]: the boxes, in the node's own coordinates (the order is the stacking: the last is on top); an id is letters, digits, `_`, `-` and `.`, at most 48.",
      },
      selected: { type: "list<string>", default: [], bindable: true, doc: "The ids of the boxes that are chosen." },
      frame: { type: "any", default: null, doc: "{ x, y, width, height }: a box the others snap to and `align` can align to (a page, an artboard); null: none." },
      guides: { type: "any", default: [], doc: "[{ axis: \"x\" | \"y\", at }]: lines the boxes snap to, drawn across the whole node." },
      fit: {
        type: "any",
        default: null,
        doc: "{ width, height, margin?, scale?, x?, y? }: the boxes' own space, a picture of this size in the node as a preview shows it — whole, fitted and centred `margin` inside its edges, or with `scale` of the node's units a unit, the picture's point `x`, `y` at the node's middle; the boxes, the frame, the guides, the grid and the arrows' steps in its units, the snapping distance still in the node's; null: the node's own units.",
      },
      grid_x: { type: "f64", default: 0, doc: "A box's left meets multiples of this; 0: none." },
      grid_y: { type: "f64", default: 0, doc: "A box's top meets multiples of this; 0: none." },
      snap: { type: "bool", default: true, doc: "Boxes meet each other's edges and centres, the frame, the guides and the grid. Ctrl (Cmd on Apple platforms) held while dragging: free." },
      snap_distance: { type: "f64", default: 6, doc: "How near, in the node's units, a box comes to a line before it meets it." },
      marquee: { type: "enum", values: ["touch", "contain", "none"], default: "touch", doc: "A marquee chooses the boxes it touches, or only those it encloses. `none`: a drag that moves no box is left to what the manipulator lies on (a canvas pans), and a press where no box is, told as `choose`, chooses nothing." },
      outlines: { type: "bool", default: true, doc: "Every box has a faint outline (the chosen ones a strong one)." },
      handles: { type: "bool", default: true, doc: "The one chosen box has eight handles to resize it." },
      min_size: { type: "f64", default: 4, doc: "A box is not resized below this width or height." },
      disabled: { type: "bool", default: false, doc: "Shown, not edited." },
      label: { type: "string", default: "Selection", doc: "Its name." },
    },
    events: {
      grab: { args: { what: "string", ids: "list<string>" }, doc: "A gesture began (`move`, `resize`, `marquee`) on these boxes: an editor claims them for the person here. `choose`: a press chose these and moves none (they are locked, or one was taken out); no `released` follows." },
      changing: { args: { what: "string", items: "any" }, coalesce: "frame", doc: "While it is under way: the boxes it would make, [{ id, x, y, width, height }]." },
      edited: { args: { what: "string", items: "any", changes: "any" }, doc: "An edit was made (a gesture's end, a key, an agent): what, every box as it now is, and those that changed." },
      opened: { args: { id: "string" }, doc: "Pressed twice: the box there (empty: no box)." },
      released: { args: { what: "string", cancelled: "bool" }, doc: "The gesture ended (made its edit, or was cancelled: Escape, a refused edit)." },
    },
    actions: {
      select: { effect: "reversible", args: { ids: "list<string>", add: "bool" }, doc: "Chooses the boxes with these ids (added to the chosen ones with `add`, else instead of them)." },
      select_all: { effect: "reversible", doc: "Chooses every box that is not locked." },
      select_in: {
        effect: "reversible",
        args: { x: "f64", y: "f64", width: "f64", height: "f64", add: "bool" },
        doc: "Chooses by a marquee over this box, as `marquee` says (touching or enclosing); with `add`, added to the chosen ones.",
      },
      next_item: { effect: "reversible", doc: "Chooses the next box alone (the first when none is chosen)." },
      previous_item: { effect: "reversible", doc: "Chooses the box before it alone." },
      deselect: { effect: "reversible", doc: "Chooses nothing." },
      transform: {
        effect: "reversible",
        args: { items: "any", what: "string" },
        doc: "Gives boxes their new places: [{ id, x, y, width, height }], any of the four numbers left out keeping the box's own. Every edit is made of this, and its inverse is this.",
      },
      move_by: { effect: "reversible", args: { dx: "f64", dy: "f64", ids: "list<string>" }, doc: "Moves the boxes named in `ids` (the chosen ones when it is empty) by dx, dy; locked ones stay." },
      set_bounds: { effect: "reversible", args: { id: "string", x: "f64", y: "f64", width: "f64", height: "f64" }, doc: "Gives one box its place and size." },
      resize: {
        effect: "reversible",
        args: { handle: "string", dx: "f64", dy: "f64", keep_ratio: "bool", from_centre: "bool" },
        doc: "Drags a handle (top_left, top, top_right, right, bottom_right, bottom, bottom_left, left) of the one chosen box by dx, dy as a hand would, minus the snapping; `keep_ratio` holds its proportions, `from_centre` mirrors the opposite edges.",
      },
      align: {
        effect: "reversible",
        args: { edge: "string", to: "string" },
        doc: "Aligns the chosen boxes' left, centre_x, right, top, centre_y or bottom edge to the same of `to`: the \"selection\" (their union), the \"frame\", or \"auto\": the selection for two or more, the frame for one.",
      },
      distribute: {
        effect: "reversible",
        args: { axis: "string", spread: "string" },
        doc: "Spaces three or more chosen boxes evenly along x or y: equal gaps between them (`gaps`) or equal distances between their centres (`centres`); the outer two stay.",
      },
    },
    keys: { "Mod+A": "select_all", Escape: "deselect" },
    parts: { outline: {}, selection: {}, handle: {}, guide: {}, marquee: {}, frame: {} },
  },
});
