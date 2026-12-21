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
  doc: "Meng Studio's commands for Live Design: the design's history carried into git or made a film, the designer's verbs to a running application and over MCP, and the workbench's plugins made, checked and served (`mstudio plugin new|check|dev`). To design a running application, start it with Meng Studio in the project (`omui dev`), then drive the designer's verbs (`mstudio agent design.sources <app>`, `mstudio agent design.edit <app> app.ts \"<text>\"`) or connect an MCP client to `mstudio mcp` (the `design_*` tools beside omui's `ui_*`); the procedure is the designer's catalog, design.ops.xdef.ts. `mstudio describe` and `mstudio find WORDS` reach this catalog.",
  generated: "src/catalog",
  tasks: [
    {
      name: "keep-the-design",
      summary: "A design's history kept beside its code: carried into git, then made a film",
      doc: "Keep the design beside the code: `mstudio design sync` carries the history into git as `design/<branch>`, the work tree untouched. Show how it was made: `mstudio design film --out design.webm` makes the history a captioned film.",
      steps: [{ op: "mstudio.design.sync" }, { op: "mstudio.design.film" }],
    },
    {
      name: "make-a-plugin",
      summary: "A plugin of the workbench made, held to the suite, and served while it is written",
      doc: "`mstudio plugin new notes --role view` writes a script plugin that passes the suite as it is: its manifest, its catalog, its code, an editor's view (every node with an explicit id) and its cases. `mstudio plugin check notes` runs Meng Studio's suite (mstudio.plugin.cts) on it, a record a case. `mstudio plugin dev notes` serves it to agents while it is written: each change of its files reloads it, its state kept.",
      steps: [
        { op: "mstudio.plugin.new", name: "notes", role: "view" },
        { op: "mstudio.plugin.check", dir: "notes" },
      ],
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
        { name: "plugins", type: "path", doc: "a directory of script plugins (each a directory with its <name>.plugin.xdef.ts): found and enabled; an area of a type one contributes draws its view (the timeline designer: modules/plugins)", optional: true },
        { name: "replay", type: "path", doc: "a replay of the design (replay@1, as design.history.export writes it): the subject `replay` beside the documents, its steps edited in the window and filmed by the development player as the page plays it", optional: true },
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
      name: "mstudio.plugin.new",
      effect: "reversible",
      summary: "A new plugin of the workbench, as a template that passes the suite: its manifest (<name>.plugin.xdef.ts), its catalog (<name>.ops.xdef.ts), its code (main.ts: an operation that writes and says how it is taken back, one that reads, its state kept), an editor's view with explicit node ids (a view or a domain plugin), a domain's design, and its cases (<name>.cases.xdef.ts). It answers a record per file written, then where to go on",
      params: [
        { name: "name", type: "string", doc: "the plugin's name: words of lowercase letters and digits, a '.' between (notes, animation.keys)" },
        { name: "role", type: "string", doc: "what it is: a view (an editor of its own), a domain (a design the generic editors read) or a service (no face); view when absent", optional: true, values: ["view", "domain", "service"] },
        { name: "tier", type: "string", doc: "how it runs: script (the template's); builtin and service are said why not", optional: true, values: ["script", "builtin", "service"] },
        { name: "dir", type: "path", doc: "where it goes, a directory of its own (default: ./<name>)", optional: true },
        { name: "author", type: "string", doc: "who writes it, as openas writes an actor (agent:helper): its operations do no more than its author may", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "none as a request: delete the directory it wrote (it writes only files that were not there)",
      examples: [{ op: "mstudio.plugin.new", name: "notes", role: "view", dir: "plugins/notes" }],
    },
    {
      name: "mstudio.plugin.check",
      effect: "read",
      summary: "Meng Studio's plugin suite (mstudio.plugin.cts) on a plugin's directory, held headless beside a workbench: its manifest, its operations decided, its commands without a window, an undo that gives its state back byte for byte, its views' explicit ids, its budget, its state across a reload, nothing beyond its author's level, its own cases, and a domain's design. A record per case — passed, failed (where and why) or unsupported (what it lacks) — then the totals; it fails when a case failed",
      params: [{ name: "dir", type: "path", doc: "the plugin's directory (here when absent)", optional: true }],
      result: "json",
      cost: "bounded",
      examples: [{ op: "mstudio.plugin.check", dir: "plugins/notes" }],
    },
    {
      name: "mstudio.plugin.dev",
      effect: "reversible",
      terminal: true,
      summary: "A plugin served while it is written: held headless beside a workbench, its operations and the workbench's at an endpoint agents reach (`omui agent … mstudio.plugin.<name>`), each change of its files reloading it with its state kept; a record when it starts, one per reload",
      params: [
        { name: "dir", type: "path", doc: "the plugin's directory (here when absent)", optional: true },
        { name: "seconds", type: "number", doc: "end after this long (absent: when it is stopped)", optional: true },
        { name: "agent_name", type: "string", doc: "the endpoint's name (absent: mstudio.plugin.<name>)", optional: true },
        { name: "agent_dir", type: "path", doc: "the directory its endpoint is in; absent: this machine's default", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none: it serves; each change made through it answers its own `undo`",
      examples: [{ op: "mstudio.plugin.dev", dir: "plugins/notes", seconds: 60 }],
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
        { name: "replay", type: "path", doc: "a replay (replay@1, as design.history.export writes it and the subject `replay` edits it) filmed instead, as the page plays it; its frames go beside it (<name>.film)", optional: true },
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
