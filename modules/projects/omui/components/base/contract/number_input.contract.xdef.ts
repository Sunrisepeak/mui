// A number one types or steps: the digits typed (Enter or leaving keeps them,
// within min and max, on the step), the buttons and the arrow keys step it.
import { defineContract } from "openmui/define";

export default defineContract({
  number_input: {
    role: "spin_button",
    spec: "0.1",
    doc: "A number one types or steps, kept within min and max on its step.",
    props: {
      value: { type: "f64", default: 0, bindable: true },
      min: { type: "f64", default: -1e+300 },
      max: { type: "f64", default: 1e+300 },
      step: { type: "f64", default: 1 },
      digits: { type: "i64", default: 0, doc: "Digits after the point shown." },
      zeros: { type: "bool", default: true, doc: "Zeros at the end of those digits are shown (320.500); without, 320.5 and 320." },
      label: { type: "string", default: "", doc: "The accessible name." },
      prefix: { type: "string", default: "", doc: "What the number is, shown before it (x, W)." },
      suffix: { type: "string", default: "", doc: "A unit shown after the number (px, %, kg), left out where there is no room for it." },
      buttons: { type: "bool", default: true, doc: "The − and + at its ends; without them it is typed, dragged or stepped by the keys, and may be narrow." },
      unset: { type: "bool", default: false, doc: "The number is what applies while none is set: shown quietly." },
      disabled: { type: "bool", default: false },
    },
    events: { changed: { args: { value: "f64" }, coalesce: "frame" }, committed: { args: { value: "f64" } } },
    actions: {
      increment: { effect: "reversible" },
      decrement: { effect: "reversible" },
      set_value: { effect: "reversible", args: { value: "f64 | min | max" } },
    },
    keys: { Up: "increment", Down: "decrement", PageUp: "increment", PageDown: "decrement", Home: "set_value(min)", End: "set_value(max)" },
    parts: { field: {}, digits: {}, decrement: {}, increment: {} },
  },
});
