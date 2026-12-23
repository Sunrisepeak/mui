// Who else is at work here, seen (the site plan §9.5, C2; D-160, D-419): over the page and taking no pointer, each
// participant's marks where the kernel's book and claims say — its pointer (a figure at a point, corners round a whole
// thing), the ring where it types, frames round what it has selected or holds, its name by them — and what the journal
// and its notes add: the few steps before, and a card when its request waits for the person's answer, the person has
// taken over from it, or it says what it is about to do. Each its own colour, in the order they came. The model under it
// (agent_presence_states) is the one every skin draws. It only shows: it answers nothing for the person (S-10).
import { defineContract } from "openmui/define";

export default defineContract({
  agent_presence: {
    role: "status",
    spec: "0.1",
    doc: "Who else is at work here — where each points, types, has selected and holds, the steps before, what it waits for the person to answer: shown over the page, answering nothing.",
    props: {
      actors: { type: "string", default: "", doc: "Whom it shows: participants (never this window's own person) whose names begin with this; empty: all." },
      trail: { type: "i64", default: 3, doc: "The steps before the current one it shows (0: none)." },
      asking: {
        type: "string",
        default: "",
        doc: "What the agent asks the person, in the application's words; empty: the card says only that it asks.",
      },
      skin: { type: "enum", values: ["marks", "none"], default: "marks", doc: "none: nothing drawn (another skin draws the same model)." },
      phrases: {
        type: "any",
        doc: "Its words in another language: a map from asks, taken_over, intends and hands_back to text ({agent} and {text} filled in).",
      },
    },
    parts: { pointer: {}, focus: {}, selection: {}, claim: {}, label: {}, trail: {}, card: {} },
  },
});
