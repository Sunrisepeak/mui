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
  doc: "Meng Studio's commands for Live Design: the design's history carried into git or made a film, and the designer's verbs to a running application and over MCP.",
  generated: "src/catalog",
  tasks: [
    {
      name: "keep-the-design",
      summary: "A design's history kept beside its code: carried into git, then made a film",
      steps: [{ op: "mstudio.design.sync" }, { op: "mstudio.design.film" }],
    },
  ],
  operations: [
    {
      name: "mstudio.design.sync",
      effect: "irreversible",
      summary: "Carries Live Design's history into git: each design commit a commit on design/<branch>, tags as design/<tag> (the work tree untouched)",
      params: [{ name: "dir", type: "path", doc: "the application's directory (here when absent)", optional: true }],
      result: "json",
      cost: "bounded",
      undo: "none: delete the design/* references",
    },
    {
      name: "mstudio.design.film",
      effect: "irreversible",
      summary: "The design's history as a film (WebM): each step as it was presented, captioned — the frames made by the development player, encoded by the engine's video toolkit",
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
        { name: "way", type: "string", doc: "semantic (default); a11y-tree or screenshot (D-142)", optional: true },
        { name: "tools", type: "string", doc: "lean (default): the few tools most tasks use, and ui_more finding the rest by intent; all: every tool on every turn", optional: true },
        { name: "ops", type: "json", doc: "an application's verbs as tools, from its <product>.ops.json listing (ops-gen); given again for more", optional: true },
        { name: "dir", type: "path", doc: "where the running applications' endpoints are (default: the per-user directory)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none needed: it ends when its input does",
    },
  ],
});
