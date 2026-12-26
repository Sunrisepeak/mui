// The sounds' operations (meng.audio.design): the subject `sound` of a project whose banks and music are made in code
// (`sounds({…})`, `music({…})` of "meng/audio") — its tree the data's own lists and objects, its scalars their
// properties, each written where code writes it and evaluated again; and heard: rendered to a WAV, or measured.
// ops-gen makes the table (src/design/catalog.cppm) and the listings. Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "sound",
  module: "meng.audio.design",
  namespace: "meng::audio::design::catalog",
  doc: "A project's banks and music as a design: each bank, sound and layer, and each part of a piece of music, a node; each value written where the code writes it; a sound or a piece rendered and measured, so that one who cannot listen can judge.",
  generated: "src/design",
  operations: [
    {
      name: "sound.set", effect: "reversible", summary: "Set a value of a bank or a piece where code writes it: a node's property, or the value at a pointer of an export", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address, `<export>/<sound>/layers/0`", optional: true },
        { name: "property", type: "string", doc: "its property", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer`", optional: true },
        { name: "pointer", type: "string", doc: "where in its value", optional: true },
        { name: "value", type: "json", doc: "the new value; null takes an optional member out" },
        { name: "written", type: "string", doc: "the source to write it as (an undo's)", optional: true },
      ],
      undo: "the answer's undo",
      keywords: ["gain", "pitch", "length", "tempo"],
      examples: [{ op: "sound.set", node: "src/sounds.ts#bank/rests", property: "gain", value: 0.8 }],
      next: [{ why: "hear it", request: { op: "sound.render", node: "src/sounds.ts#bank/rests" } }],
    },
    {
      name: "sound.insert", effect: "reversible", summary: "Put a new item into a list of a node (a layer into a sound)", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address", optional: true },
        { name: "list", type: "string", doc: "its list (`layers`)", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer` of the list", optional: true },
        { name: "pointer", type: "string", doc: "the list in its value", optional: true },
        { name: "index", type: "integer", doc: "before which item, 0 the first; none: at the end", optional: true },
        { name: "value", type: "json", doc: "the item" },
        { name: "written", type: "string", doc: "the source to write it as (an undo's)", optional: true },
      ],
      undo: "the answer's undo",
      examples: [{ op: "sound.insert", node: "src/sounds.ts#bank/rests", list: "layers", value: { wave: "sine", length: 0.4, pitch: 440 } }],
    },
    {
      name: "sound.remove", effect: "reversible", summary: "Take a node out of its list or its bank", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer`", optional: true },
        { name: "pointer", type: "string", doc: "where in its value", optional: true },
      ],
      undo: "the answer's undo",
      examples: [{ op: "sound.remove", node: "src/sounds.ts#bank/rests/layers/2" }],
    },
    {
      name: "sound.move", effect: "reversible", summary: "Move an item of a list before another of it", result: "json",
      params: [
        { name: "node", type: "string", doc: "the node's address", optional: true },
        { name: "file", type: "string", doc: "the export's address, with `pointer`", optional: true },
        { name: "pointer", type: "string", doc: "where in its value", optional: true },
        { name: "index", type: "integer", doc: "before which item of its list, as the list is before the move" },
      ],
      undo: "the answer's undo",
      examples: [{ op: "sound.move", node: "src/sounds.ts#bank/rests/layers/2", index: 0 }],
    },
    {
      name: "sound.edit", effect: "reversible", places: true, summary: "Several changes of the sounds as one, each on what the ones before it left", result: "json",
      params: [{ name: "edits", type: "json", doc: "[{\"op\":\"sound.set\", …}, …]" }],
      undo: "the answer's undo",
      examples: [{ op: "sound.edit", edits: [{ op: "sound.set", node: "src/sounds.ts#bank/rests", property: "gain", value: 0.5 }] }],
    },
    {
      name: "sound.render", effect: "reversible", summary: "Render a sound or a piece of music offline and measure it: seconds, loudness (LUFS), true peak (dBTP); with `out`, the WAV written", result: "json", cost: "bounded",
      params: [
        { name: "node", type: "string", doc: "a sound (`<bank>/<name>`) or a piece of music (its export)" },
        { name: "out", type: "string", doc: "a WAV to write, by its path from the project's root", optional: true },
        { name: "seconds", type: "number", doc: "a piece's length; none: its intro and one pass of its loop", optional: true },
      ],
      undo: "none needed without `out`; with it, delete the file",
      keywords: ["hear", "listen", "loudness", "wav"],
      examples: [{ op: "sound.render", node: "src/sounds.ts#bank/strikes" }, { op: "sound.render", node: "src/sounds.ts#bank/strikes", out: "out/strikes.wav" }],
    },
  ],
  tasks: [
    {
      name: "shape-a-sound",
      summary: "Find a sound in a bank, change a value of it, and hear it by its measures",
      doc: "tree the subject to find the sound; props gives each value and the request that writes it; sound.render measures it (loudness, true peak), or writes a WAV to listen to.",
      steps: [{ op: "sound.render", node: "src/sounds.ts#bank/rests" }],
    },
  ],
});
