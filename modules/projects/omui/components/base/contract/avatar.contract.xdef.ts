// Who: a person's or a thing's picture, else their initials on a colour that
// is theirs (the same name, the same colour, everywhere), and a status dot.
import { defineContract } from "openmui/define";

export default defineContract({
  avatar: {
    role: "image",
    spec: "0.1",
    doc: "Who: a picture, else initials on a colour of the name's own; an optional status dot.",
    props: {
      name: { type: "string", default: "", bindable: true, doc: "Whose: the initials and the colour come from it; the accessible name." },
      participant: { type: "i64", default: -1, doc: "Of a participant at work here, the number they came in: the colour their marks are drawn in (none: the name's)." },
      image: { type: "string", default: "", doc: "A picture by the runtime's image name (Runtime::images); none: the initials." },
      size: { type: "f64", default: 32, doc: "Its diameter, logical pixels." },
      shape: { type: "enum", values: ["circle", "square"], default: "circle" },
      status: { type: "enum", values: ["none", "online", "away", "busy", "offline"], default: "none" },
    },
    parts: { disc: {}, initials: {}, picture: {}, status: {} },
  },
});
