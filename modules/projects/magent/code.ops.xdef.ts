// The code's operations (meng.agent.documents.code, D-425, D-449): the subject `code` of a project made in code — its
// modules and their exports as its tree, a module's text read, a passage of one replaced by another, several as one.
// Each change is evaluated before anything is written, and taken back to the byte. ops-gen makes the table
// (src/code/catalog.cppm) and the listings. Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "code",
  module: "meng.agent.documents.code",
  namespace: "meng::agent::documents::code::catalog",
  doc: "A project's code as a design: its modules, and what each exports. A change replaces a passage that stands in a module exactly once, is evaluated with the whole project before anything is written, and says which exports' data changed; the other subjects show their nodes as changed by who wrote it.",
  generated: "src/code",
  operations: [
    {
      name: "code.read", effect: "read", summary: "A module's text, or some lines of it", result: "json",
      params: [
        { name: "file", type: "string", doc: "its path from the project's root: `src/film.ts`" },
        { name: "from", type: "integer", doc: "the first line, from 1", optional: true },
        { name: "lines", type: "integer", doc: "how many lines", optional: true },
      ],
      keywords: ["source", "module", "typescript"],
      examples: [{ op: "code.read", file: "src/film.ts" }, { op: "code.read", file: "src/film.ts", from: 10, lines: 30 }],
    },
    {
      name: "code.write", effect: "reversible", places: true, summary: "Replace a passage of a module: `was` stands in it exactly once, `now` takes its place; `was` left out, `now` is the whole module; `was` empty makes a new file, a file left empty is taken away. The project is evaluated with it first",
      params: [
        { name: "file", type: "string", doc: "the module's path from the project's root" },
        { name: "was", type: "string", doc: "the passage as it stands, byte for byte; empty: a new file; left out: the whole module", optional: true },
        { name: "now", type: "string", doc: "what stands there instead" },
      ],
      result: "json",
      undo: "the answer's code.write, which takes the lines it changed back; refused where they changed since",
      keywords: ["edit", "program", "add", "change"],
      examples: [{ op: "code.write", file: "src/film.ts", was: "seconds: 4,", now: "seconds: 5," }],
      next: [{ why: "the module as it is now", request: { op: "code.read", file: { $last: "/written/0" } } }],
    },
    {
      name: "code.edit", effect: "reversible", places: true, summary: "Several passages as one change, each as code.write's, each on the text the ones before it left",
      params: [{ name: "edits", type: "json", doc: "[{\"file\", \"was\", \"now\"}, …], each as code.write's" }],
      result: "json",
      undo: "the answer's code.edit, its passages back in turn",
      examples: [{ op: "code.edit", edits: [{ file: "src/film.ts", was: "a", now: "b" }, { file: "src/sounds.ts", was: "c", now: "d" }] }],
    },
  ],
  tasks: [
    {
      name: "change-the-code",
      summary: "Read a module, replace a passage of it, and see what of the project changed",
      doc: "code.read the module; give code.write a passage that stands once (with enough around it) and what stands there instead. The answer lists each export whose data changed and the places in it; its undo takes the change back.",
      steps: [{ op: "code.read", file: "src/film.ts" }, { op: "code.write", file: "src/film.ts", was: "seconds: 4,", now: "seconds: 5," }],
    },
  ],
});
