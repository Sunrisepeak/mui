// The films' operations (meng.video.tool.design): the subject `film` of a project whose films are made in code
// (`film({…})` of "meng/video") — each film's shots, music, pieces, cues and effects its nodes, each value written where
// the code writes it and evaluated again; its time the timeline's, its picture at a moment the film's own. ops-gen makes
// the table (src/design/catalog.cppm) and the listings. Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "film",
  module: "meng.video.tool.design",
  namespace: "meng::video::tool::design::catalog",
  doc: "A project's films as a design: shots, music, laid pieces, cues and effects as nodes, each value written where the code writes it; the timeline's requests move and time them; a moment is seen as the film draws it.",
  generated: "src/design",
  operations: [
    {
      name: "film.set", effect: "reversible", summary: "Set a value of a film where code writes it: a node's property, or the value at a pointer of the export", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address, `src/film.ts/cues/0`", optional: true },
        { name: "property", type: "string", doc: "its property", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer`", optional: true },
        { name: "pointer", type: "string", doc: "where in its value", optional: true },
        { name: "value", type: "json", doc: "the new value; null takes an optional member out" },
        { name: "written", type: "string", doc: "the source to write it as (an undo's)", optional: true },
      ],
      undo: "the answer's undo",
      keywords: ["cue", "shot", "length", "gain", "dissolve", "fade"],
      examples: [{ op: "film.set", node: "src/film.ts/cues/0", property: "at", value: 1.25 }],
    },
    {
      name: "film.insert", effect: "reversible", summary: "Put a new item into a list of a film (a cue, a laid piece)", result: "json",
      params: [
        { name: "node", type: "string", doc: "the list's node (`src/film.ts/cues`), or the film with `list`", optional: true },
        { name: "list", type: "string", doc: "a list of the node (`audio/cues`)", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer` of the list", optional: true },
        { name: "pointer", type: "string", doc: "the list in its value", optional: true },
        { name: "index", type: "integer", doc: "before which item, 0 the first; none: at the end", optional: true },
        { name: "value", type: "json", doc: "the item" },
        { name: "written", type: "string", doc: "the source to write it as (an undo's)", optional: true },
      ],
      undo: "the answer's undo",
      examples: [{ op: "film.insert", node: "src/film.ts/cues", value: { sound: "click", at: 2 } }],
    },
    {
      name: "film.remove", effect: "reversible", summary: "Take a shot, a cue or a piece out of its list", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer`", optional: true },
        { name: "pointer", type: "string", doc: "where in its value", optional: true },
      ],
      undo: "the answer's undo",
      examples: [{ op: "film.remove", node: "src/film.ts/cues/1" }],
    },
    {
      name: "film.move", effect: "reversible", summary: "Move a shot, a cue or a piece before another of its list", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer`", optional: true },
        { name: "pointer", type: "string", doc: "where in its value", optional: true },
        { name: "index", type: "integer", doc: "before which item of its list, as the list is before the move" },
      ],
      undo: "the answer's undo",
      examples: [{ op: "film.move", node: "src/film.ts/cut/2", index: 0 }],
    },
    {
      name: "film.edit", effect: "reversible", places: true, summary: "Several changes of a film as one, each on what the ones before it left", result: "json",
      params: [{ name: "edits", type: "json", doc: "[{\"op\":\"film.set\", …}, …]" }],
      undo: "the answer's undo",
      examples: [{ op: "film.edit", edits: [{ op: "film.set", node: "src/film.ts/cues/0", property: "at", value: 1 }] }],
    },
    {
      name: "film.listen", effect: "reversible", summary: "The film's sound measured, whole or a stretch: seconds, loudness (LUFS), true peak (dBTP), a level a second; with `out`, the WAV written. The whole film is mixed for a stretch too, so it takes as long", result: "json", cost: "bounded",
      params: [
        { name: "node", type: "string", doc: "a film's node; none: the first", optional: true },
        { name: "at", type: "number", doc: "where the stretch begins, seconds; none: the film's start", optional: true },
        { name: "seconds", type: "number", doc: "how long it is; none: to the film's end", optional: true },
        { name: "out", type: "string", doc: "a WAV of it to write, by its path from the project's root", optional: true },
      ],
      undo: "none needed without `out`; with it, delete the file",
      keywords: ["hear", "listen", "loudness", "silence", "mix", "wav"],
      examples: [{ op: "film.listen" }, { op: "film.listen", at: 30, seconds: 5, out: "out/moment.wav" }],
    },
  ],
  tasks: [
    {
      name: "cut-a-film",
      summary: "Read a film's shots and cues, move a cue, shorten a shot, and see the moment",
      doc: "tree the subject (the film, its shots, music, pieces, cues, effects); time gives its rows; film.set writes a value where the code writes it (a cue's `at`, a shot's `seconds`); preview draws the film at a moment; film.listen says how loud each second sounds.",
      steps: [{ op: "film.set", node: "src/film.ts/cues/0", property: "at", value: 1.5 }],
    },
  ],
});
