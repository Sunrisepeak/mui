// Rows of clips over time, as data: what a timeline of any domain shows — an animation's clips, a state machine's
// runs, a film's cut, a record of who did what. It draws them and takes them by hand (selected, moved, either end
// dragged or stretched, split, taken out, the playhead sought, the view zoomed and panned) and tells what was done;
// it knows no document and changes none: its owner makes the change and gives the spans as they then are.
import { defineContract } from "openmui/define";

export default defineContract({
  tracks: {
    role: "canvas",
    spec: "0.1",
    doc: "Rows of clips over time with markers, a playhead and where others are: each gesture, key and action told as one event, for the owner of the data to carry out.",
    props: {
      rows: {
        type: "any",
        default: [],
        doc: "[{ id, label?, kind?, muted?, icon? }]: what is drawn in one line across, in order, with nothing on it too; `icon`, by the style's name for it, at its head.",
      },
      spans: {
        type: "any",
        default: [],
        doc: "[{ id, row?, start, end, label?, kind?, moves?, begins?, ends?, stretches?, splits?, removes?, closes?, changes_row?, muted?, fade_in?, fade_out?, keys? }], seconds; the flags say what a hand may do to it (none: shown and selected). Without a row it keeps one of its own.",
      },
      markers: { type: "any", default: [], doc: "[{ at, name?, row? }]: moments; the whole's on the ruler, a row's on the row. Too near to tell apart, drawn as density." },
      others: {
        type: "any",
        default: [],
        doc: "[{ who, hue, span?, row?, from?, to?, holds? }]: where another participant is, on a span or a stretch of a row, in their ink; holds: claimed.",
      },
      selected: { type: "any", default: [], bindable: true, doc: "The chosen spans' ids." },
      time: { type: "f64", default: 0, bindable: true, doc: "The playhead, in seconds." },
      start: { type: "f64", default: 0, bindable: true, doc: "The time at the left edge of the rows, in seconds." },
      row_height: { type: "f64", default: 46, doc: "A row's height." },
      zoom: { type: "f64", default: 0, bindable: true, doc: "Pixels a second; 0: every span and marker in the width there is, until someone takes hold of the view." },
      rate: { type: "f64", default: 30, doc: "Frames a second: what is dragged goes to a frame, or to a nearby end, marker or the playhead; Ctrl (Cmd) held: free." },
      disabled: { type: "bool", default: false, doc: "Shown, not edited." },
      label: { type: "string", default: "Tracks", doc: "Its name." },
    },
    events: {
      changing: { args: { what: "string", item: "string" }, coalesce: "frame", doc: "While a gesture is under way: what it would make (`moved`, `begun`, `ended`, `stretched`) and the span held." },
      moved: { args: { items: "any" }, doc: "Spans moved whole: [{ id, start, row }] as they should now be." },
      begun: { args: { id: "string", time: "f64" }, doc: "A span's beginning dragged to a time, its end staying." },
      ended: { args: { id: "string", time: "f64" }, doc: "A span's end dragged to a time, its start staying." },
      stretched: { args: { id: "string", time: "f64" }, doc: "A span stretched to end at a time: all of what it holds, faster or slower." },
      split: { args: { items: "any", time: "f64" }, doc: "Spans cut in two at a time, by id." },
      removed: { args: { items: "any", close: "bool" }, doc: "Spans taken out, by id; close: what comes after on their rows moves back into the gap." },
      selected: { args: { items: "any" }, doc: "The chosen spans, by id." },
      sought: { args: { time: "f64" }, doc: "The playhead put at a time." },
      hovered: { args: { id: "string" }, doc: "The span under the pointer (\"\": none)." },
    },
    actions: {
      select: { effect: "reversible", args: { items: "any" }, doc: "Chooses spans by id (a list; empty: none)." },
      move_spans: { effect: "reversible", args: { by: "f64", row: "string" }, doc: "Moves the chosen spans by seconds (none before 0); `row`: one chosen span to that row (\"\": each stays on its own)." },
      nudge: { effect: "reversible", args: { frames: "i32" }, doc: "Moves the chosen spans by whole frames." },
      begin_span: { effect: "reversible", args: { id: "string", time: "f64" }, doc: "Drags a span's beginning to a time, its end staying." },
      end_span: { effect: "reversible", args: { id: "string", time: "f64" }, doc: "Drags a span's end to a time, its start staying." },
      stretch_span: { effect: "reversible", args: { id: "string", time: "f64" }, doc: "Stretches a span to end at a time." },
      split_spans: { effect: "reversible", args: { time: "f64" }, doc: "Cuts the chosen spans that cross a time there." },
      remove_spans: { effect: "reversible", args: { close: "bool" }, doc: "Takes the chosen spans out; close: the gap with them." },
      seek_to: { effect: "reversible", args: { time: "f64" }, doc: "Puts the playhead at a time." },
      scale_view: { effect: "reversible", args: { factor: "f64", about: "f64" }, doc: "Scales the view about a time (a factor above 1 zooms in)." },
      fit_view: { effect: "reversible", doc: "Shows every span and marker." },
    },
    parts: { ruler: {}, row: {}, span: {}, marker: {}, playhead: {} },
  },
});
