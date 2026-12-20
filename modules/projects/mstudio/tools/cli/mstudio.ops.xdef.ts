// The `mstudio` command line's operations (D-294; Live Design's commands, formerly `omui design`): the subject
// `mstudio` (mstudio.cli's Studio) behind the tool kernel's entries — `mstudio design sync` is mstudio.design.sync.
// A command that writes something to keep — git references, a film — is irreversible: the person is asked first.
// `mcp` holds the terminal: it is `terminal` — a person's command line runs it. `mstudio agent` is omui's agent
// command with the designer's catalog (design.ops.xdef.ts). ops-gen makes the table the command line serves them by
// (src/catalog/catalog.cppm) and the listings (src/catalog/mstudio.ops.json, .md).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "mstudio",
  module: "mstudio.cli",
  namespace: "mstudio::cli::ops",
  doc: "Meng Studio's commands for Live Design: the design's history carried into git or made a film, and the designer's verbs to a running application and over MCP. To design a running application, start it with Meng Studio in the project (`omui dev`), then drive the designer's verbs (`mstudio agent design.sources <app>`, `mstudio agent design.edit <app> app.ts \"<text>\"`) or connect an MCP client to `mstudio mcp` (the `design_*` tools beside omui's `ui_*`); the procedure is the designer's catalog, design.ops.xdef.ts. `mstudio describe` and `mstudio find WORDS` reach this catalog.",
  generated: "src/catalog",
  tasks: [
    {
      name: "keep-the-design",
      summary: "A design's history kept beside its code: carried into git, then made a film",
      doc: "Keep the design beside the code: `mstudio design sync` carries the history into git as `design/<branch>`, the work tree untouched. Show how it was made: `mstudio design film --out design.webm` makes the history a captioned film.",
      steps: [{ op: "mstudio.design.sync" }, { op: "mstudio.design.film" }],
    },
  ],
  operations: [
    {
      name: "mstudio.open",
      effect: "reversible",
      terminal: true,
      summary: "Meng Studio's workbench on a project: a window of editors over its designed domains — hanim's documents (*.animation.xdef.json): the outline beside the preview; its assets (images, fonts) in the asset browser —, each gesture a request on the person's record; the workbench and the domains served to agents beside the interface, what an agent changes shown as it happens",
      params: [
        { name: "dir", type: "path", doc: "the project's directory (here when absent): its documents, and its layout `studio.workbench.xdef.json` when it has one", optional: true },
        { name: "document", type: "string", doc: "the document the preview opens when the project has no layout (default: the first)", optional: true },
        { name: "png", type: "path", doc: "draw the window once, headless, into this PNG and end", optional: true },
        { name: "gpu", type: "bool", doc: "draw on the GPU (true) or the CPU (false); absent: the program's choice", optional: true },
        { name: "position", type: "string", doc: "where the window opens, X,Y in the screen's coordinates (a second screen's origin to open there)", optional: true },
        { name: "agent_name", type: "string", doc: "the name agents reach the window by (`omui agent … NAME`); absent: the application's id", optional: true },
        { name: "agent_dir", type: "path", doc: "the directory its endpoint is in; absent: this machine's default", optional: true },
        { name: "frames", type: "integer", doc: "end after this many frames (a measured run)", optional: true },
        { name: "profile", type: "path", doc: "write the run's frame profile here when it ends", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none: it opens a window; each change made in it answers its own `undo`",
      examples: [{ op: "mstudio.open", dir: "examples/animations" }],
    },
    {
      name: "mstudio.design.sync",
      effect: "irreversible",
      summary: "Carries Live Design's history into git: each design commit a commit on design/<branch>, tags as design/<tag> (the work tree untouched); it asks the person first, as it writes references to keep. It answers a record per branch ({branch, design, git, ref}), and `git log design/<branch>` shows the design commits by their actors",
      params: [{ name: "dir", type: "path", doc: "the application's directory (here when absent)", optional: true }],
      result: "json",
      cost: "bounded",
      undo: "none: delete the design/* references",
    },
    {
      name: "mstudio.design.film",
      effect: "irreversible",
      summary: "The design's history as a film (WebM): each step as it was presented, captioned — the frames made by the development player, encoded by the engine's video toolkit (`meng video render`; without meng the frames stay where they were made, and it says the command). It answers a record per step it ran ({step, command, exit}): `frames`, then `film`",
      params: [
        { name: "out", type: "path", doc: "the film (design.webm)", optional: true },
        { name: "branch", type: "string", doc: "whose commits", optional: true },
        { name: "fps", type: "integer", doc: "frames a second (30)", optional: true },
        { name: "seconds", type: "number", doc: "each step's time on screen (1.5)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none: delete the film",
    },
    {
      name: "mstudio.mcp",
      effect: "reversible",
      terminal: true,
      summary: "An MCP server on standard input and output: omui's (the ui_* tools, the project's commands) with Live Design's verbs as design_* tools",
      params: [
        { name: "app", type: "string", doc: "the application a call names none of (default: the one running)", optional: true },
        { name: "actor", type: "string", doc: "who acts (default: the client's name, agent:claude-code)", optional: true },
        { name: "way", type: "string", doc: "semantic (default); a11y-tree or screenshot (D-142)", optional: true, values: ["semantic", "a11y-tree", "screenshot"] },
        { name: "tools", type: "string", doc: "lean (default): the few tools most tasks use, and find finding the rest by intent; all: every tool on every turn", optional: true },
        { name: "ops", type: "json", doc: "an application's verbs as tools, from its <product>.ops.json listing (ops-gen); given again for more", optional: true },
        { name: "dir", type: "path", doc: "where the running applications' endpoints are (default: the per-user directory)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none needed: it ends when its input does",
    },
  ],
});
