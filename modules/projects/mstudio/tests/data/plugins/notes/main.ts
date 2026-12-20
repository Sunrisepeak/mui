import { operation, request } from "mstudio/plugin";
import { shout } from "./words.ts";

const notes: Array<{ at: string; text: string }> = [];

operation("notes.add", (asked: { at: string; text: string }) => {
  notes.push({ at: asked.at, text: shout(asked.text) });
  return { notes: notes.length, last: notes[notes.length - 1] };
});

operation("notes.count", () => {
  const answered = request({ op: "tree", subject: "poster" });
  return { nodes: answered.data ? answered.data.nodes.length : -1, error: answered.error ? answered.error.code : null };
});
