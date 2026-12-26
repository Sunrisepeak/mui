// The `omui` command line's operations (D-150, W15 step 2; RC3.9): the subject
// `omui` (omui.cli's Project) behind the tool kernel's entries — `omui build
// --release` is omui.build, and `omui mcp` serves them as omui_* tools in the
// project the server runs in. A command that writes something to keep — a project, a
// package — is irreversible: the person is asked first.
// `dev`, `run`, `connect` and `mcp` hold a window or the terminal: they are
// `terminal` — a person's command line runs them, an agent's entries do not
// list them. `agent` and `page` are the protocol's catalogs (omui.agent). ops-gen makes the table the
// command line serves them by (src/catalog/cli.cppm) and the listings
// (src/catalog/omui-cli.ops.json, .md).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "omui-cli",
  module: "omui.cli",
  namespace: "omui::cli::ops",
  doc: "The project's commands: create, build, test, check, describe, package; dependencies and tools. In MCP they are the `omui_*` tools of `omui mcp`, in a shell `omui <command>`: a record a line each, its data, an error with its ways out, and the result with the exit code (0 done, 1 failed, 2 arguments that make no request). A command that writes something to keep (`new`, `package`, `design sync`, `design film`) needs the person's answer: with MCP the client asks them, and without one the tool refuses until it is called again with `answer: \"yes\"`, which only the person's own word allows. Live Design's history (`.omui/design/`) is Meng Studio's to carry: `mstudio design sync` into git, `mstudio design film` as a film.",
  generated: "src/catalog",
  operations: [
    {
      name: "omui.doctor",
      effect: "read",
      summary: "Which tools are there and which are missing, and the project's health: the general rules, the workspace's and omui's profiles (an app, an extension), each finding with its fix",
      params: [{ name: "dir", type: "path", optional: true, doc: "the project (default: here)" }],
      result: "json",
      cost: "bounded",
      keywords: ["health", "rules", "profile", "conventions"],
    },
    { name: "omui.templates", effect: "read", summary: "The templates a project is made from, and what each makes", result: "json", cost: "instant" },
    {
      name: "omui.new",
      effect: "irreversible",
      summary: "A new project from a template (app-ts by default): a directory of files, written beside the one the server runs in",
      params: [
        { name: "name", type: "string", doc: "the project's name and directory" },
        { name: "template", type: "string", doc: "app-ts, app-cpp, app-terminal, component, native or theme; or <package>:<name>, a template another package carries (oweb:docs: a site of documents)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none: delete the directory it made",
    },
    { name: "omui.build", effect: "reversible", summary: "Builds the project (mcpp build): its outputs under target/, nothing else changed", params: [{ name: "release", type: "bool", doc: "the release profile (no designer linked)", optional: true }, { name: "web", type: "bool", doc: "the page on the Web instead (D-236): the program run natively writes its first screen as static HTML (target/web/<program>.static.html), then mcpp pack --target wasm32-emscripten --release --pkg-format dist-toy packs it with the page", optional: true }, { name: "lang", type: "string", doc: "with web: the language of the first screen and the page (en, zh-CN)", optional: true }, { name: "look", type: "bool", doc: "with web: the static HTML carries the look of the frame it was read from — each element its node's layout, faces and colours — so the page before the program is set as the program will draw it (UI5)", optional: true }, { name: "rest", type: "json", doc: "words passed on to mcpp build as they are (after --)", optional: true }], result: "json", cost: "heavy", undo: "none needed: target/ is the build's own" },
    { name: "omui.test", effect: "reversible", summary: "Runs the project's tests (mtest): which passed, which failed and where", params: [{ name: "rest", type: "json", doc: "words passed on to mcpp test as they are (after --: which cases)", optional: true }], result: "json", cost: "heavy", undo: "none needed: tests change nothing they keep" },
    {
      name: "omui.dev",
      effect: "reversible",
      terminal: true,
      summary: "Runs the application in development mode: hot reload and the agent endpoint, from which the work goes through the application's own tools (`ui_*`), not through files; with Meng Studio in the project, its development player — the application its own designer, a person and an agent design it live (D-149) — or, for an application in C++, its development host, rebuilt as its sources change (W16); without it, says how to add it",
      params: [
        { name: "headless", type: "bool", doc: "no window: an agent designs through the protocol (the same operations, the same pixels)", optional: true },
        { name: "rest", type: "json", doc: "words passed on to the application as they are (after --)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none needed: it ends when stopped",
    },
    {
      name: "omui.run",
      effect: "reversible",
      terminal: true,
      summary: "Runs the application as it ships (mcpp run); after --, its own switches: --headless, --png FILE, --serve …",
      params: [
        { name: "release", type: "bool", doc: "an optimised build", optional: true },
        { name: "rest", type: "json", doc: "words passed on to the application as they are (after --)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none needed: it ends when stopped",
    },
    {
      name: "omui.connect",
      effect: "reversible",
      terminal: true,
      summary: "Starts the bridge a page in your browser pairs with, so an agent operates it with `omui page …` (it runs until stopped)",
      params: [
        { name: "code", type: "string", doc: "the pairing code the page shows (in the prompt it gave you)" },
        { name: "port", type: "integer", doc: "the port on 127.0.0.1 (default: the first free of 47110–47113)", optional: true },
        { name: "name", type: "string", doc: "who you are, as the page shows it (Claude Code, Codex …)", optional: true },
        { name: "origin", type: "string", doc: "serve only a page of this origin (https://example.org)", optional: true },
        { name: "dir", type: "path", doc: "where the bridge says where it is (default: the per-user directory)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none needed: it ends when stopped",
    },
    {
      name: "omui.mcp",
      effect: "reversible",
      terminal: true,
      summary: "An MCP server on standard input and output: agents operate running applications with ui_* tools, and the project's commands",
      params: [
        { name: "app", type: "string", doc: "the application a call names none of (default: the one running)", optional: true },
        { name: "actor", type: "string", doc: "who acts (default: the client's name, agent:claude-code)", optional: true },
        { name: "way", type: "string", doc: "semantic (default); a11y-tree or screenshot: what a browser agent's accessibility tree or computer use offers, on the same application (D-142)", optional: true, values: ["semantic", "a11y-tree", "screenshot"] },
        { name: "tools", type: "string", doc: "lean (default): the few tools most tasks use, and find finding the rest by intent; all: every tool on every turn", optional: true },
        { name: "ops", type: "json", doc: "an application's verbs as tools, from its <product>.ops.json listing (ops-gen); given again for more", optional: true },
        { name: "dir", type: "path", doc: "where the running applications' endpoints are (default: the per-user directory)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "none needed: it ends when its input does",
    },
    { name: "omui.replay", effect: "reversible", summary: "Plays a recording (the protocol's `record`, development mode) in a fresh instance, headless, and checks it ends as it did: the semantic tree's hash and the pixels' (W12)", params: [{ name: "file", type: "path", doc: "the recording (JSON)" }], result: "json", cost: "heavy", undo: "none needed: a replay keeps nothing" },
    {
      name: "omui.check",
      effect: "read",
      summary: "Type-checks the project's TypeScript against the API it registers (tsc), or view documents: each problem at its line",
      params: [
        { name: "files", type: "json", doc: "*.view.xdef.json documents to check instead of the project", optional: true },
        { name: "portable", type: "bool", doc: "also what only this implementation offers (D-157)", optional: true },
      ],
      result: "json",
      cost: "heavy",
    },
    { name: "omui.api", effect: "read", summary: "What writing for the project takes: every builder, native module, theme token and verb, as JSON", params: [{ name: "llms", type: "path", doc: "also write it as llms.txt, for a model's context", optional: true }], result: "json", cost: "heavy" },
    {
      name: "omui.fmt",
      effect: "reversible",
      summary: "View documents written in the canonical format; with check, only which are not",
      params: [
        { name: "files", type: "json", doc: "the *.view.xdef.json files" },
        { name: "check", type: "bool", doc: "change nothing: each file not in the canonical format said, exit 1", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the files as they were (version control)",
    },
    { name: "omui.schema", effect: "reversible", summary: "The JSON Schema of view documents over the official components (written to out when given)", params: [{ name: "out", type: "path", doc: "write it to this file", optional: true }], result: "json", cost: "bounded", undo: "delete the file written" },
    { name: "omui.deps", effect: "read", summary: "The project's dependencies as its mcpp.toml declares them", result: "json", cost: "instant" },
    { name: "omui.tools", effect: "read", summary: "The tools the project names for xlings, and whether each is installed", result: "json", cost: "bounded" },
    { name: "omui.tools.install", effect: "irreversible", summary: "Installs the tools the project names (xlings install)", result: "json", cost: "heavy", undo: "none: xlings remove what it installed" },
    { name: "omui.config", effect: "read", summary: "The project's omui.config.ts over the defaults: how far agents may go, what the recorder keeps, whether the designer is linked", result: "json", cost: "bounded" },
    {
      name: "omui.add",
      effect: "reversible",
      summary: "Adds a dependency to mcpp.toml (mcpp add)",
      params: [{ name: "package", type: "string", doc: "a package of mcpp-index, as name or name@version" }],
      result: "json",
      cost: "bounded",
      undo: "omui.remove",
    },
    {
      name: "omui.remove",
      effect: "reversible",
      summary: "Removes a dependency from mcpp.toml (mcpp remove)",
      params: [{ name: "package", type: "string", doc: "a dependency the project has" }],
      result: "json",
      cost: "bounded",
      undo: "omui.add",
    },
    {
      name: "omui.package",
      effect: "irreversible",
      summary: "Packages the application for people to install (mcpp pack): an artifact written to keep and hand out",
      params: [{ name: "format", type: "string", doc: "a format mcpp pack makes (dist-toy: a Bilibili Toy page)", optional: true }],
      result: "json",
      cost: "heavy",
      undo: "none: delete the package it wrote",
    },
  ],
  tasks: [
    {
      name: "a-first-project",
      summary: "What is installed, a project from a template, then built",
      doc: "`omui.doctor` says what is installed: a required tool missing (`mcpp`, `xlings`) is the person's to install, so say which, and stop. `omui.new` makes a project from a template (`app-ts` unless asked); it writes a directory to keep, so the person is asked first, and their answer is never given for them. `omui.build` then builds it.",
      steps: [{ op: "omui.doctor" }, { op: "omui.new", name: "hello" }, { op: "omui.build" }],
    },
    {
      name: "check-and-test",
      summary: "Type-check the TypeScript against the API the application registers, then run the tests",
      doc: "`omui.check` type-checks the TypeScript against the API the application registers: every problem it lists is fixed before the tests run. `portable` also reports what ties the scripts to omui. `omui.test` runs the project's tests: a failure is a fact to read (its records), not to retry blindly.",
      steps: [
        { op: "omui.check" },
        { op: "omui.test" },
      ],
    },
    {
      name: "build-and-package",
      summary: "Build what people get, with no designer linked, and package it to hand out",
      doc: "`omui.build` with `release` builds what people get, with no designer linked. `omui.package` makes an artifact to hand out; it writes something to keep, so the person is asked first.",
      steps: [
        { op: "omui.build", release: true },
        { op: "omui.package" },
      ],
    },
  ],
});
