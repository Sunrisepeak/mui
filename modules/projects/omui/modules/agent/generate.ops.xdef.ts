// Runtime generation's operations (D-144, convergence plan W5): what an Agent
// — the application's own or the user's — does to put generated interface into
// a running application as it ships. A draft goes through the stages one by
// one (draft → validated → prepared → previewed → committed), each one asked
// for and each one's state readable; a commit is a version of its surface that
// undo takes back. How open it is (off, data, limited, all) is the developer's
// in omui.config.ts, narrowed by the user's settings and the session (openas).
// omui.agent:generation implements them; ops-gen makes the table
// (src/catalog/generate.cppm) and the listings MCP serves.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "generate",
  module: "omui.agent",
  partition: "generate",
  namespace: "omui::agent::generate",
  doc: "Put generated interface into a running application: drafts checked against what it registers and how open it is, prepared, previewed as real pixels, committed as versions of a surface that undo takes back.",
  generated: "src/catalog",
  operations: [
    {
      name: "generate.surfaces",
      effect: "read",
      summary: "Where generated interface may go and how far: each surface the application declares (its name, what it is for, its version now), how open generation is (off, data, limited, all), the limits a draft is held to, and in limited the components and verbs it may use",
      result: "json",
      cost: "instant",
    },
    {
      name: "generate.draft",
      effect: "reversible",
      summary: "A draft for a surface, taken through the stages it can reach at once: validated (a view document checked against the registered components, the limits and how open generation is — every problem at its JSON pointer) and prepared (built, nothing shown). Code (limited, all) is first evaluated, sandboxed, into its document",
      params: [
        { name: "surface", type: "string", doc: "a surface generate.surfaces names" },
        { name: "document", type: "json", doc: "a view document ({\"omui\": \"0.1\", \"view\": {…}})", optional: true },
        { name: "code", type: "string", doc: "code that makes the document (limited, all), with language", optional: true },
        { name: "language", type: "string", doc: "the code's language: ts", optional: true },
        { name: "piece", type: "string", doc: "a piece kept for reuse (generate.pieces), drafted again for this surface", optional: true },
        { name: "background", type: "bool", doc: "run it as a job: answered at once with its handle (job.status, job.cancel); the interface runs on meanwhile", optional: true },
        { name: "commit", type: "bool", doc: "with background: commit the draft as soon as it is prepared (decided as generate.commit is, then)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "generate.discard",
    },
    {
      name: "generate.preview",
      effect: "read",
      summary: "A prepared draft shown without being kept: mounted at its surface unseen, the window's picture before and after (PNG; SVG where the host keeps no pixels to read, a page) and the semantic changes it would bring, then the surface as it was",
      params: [{ name: "draft", type: "string", doc: "a draft generate.draft answered" }],
      result: "json",
      cost: "bounded",
    },
    {
      name: "generate.commit",
      effect: "reversible",
      summary: "A prepared draft made the surface's next version: mounted, its version kept with who made it, and in the history so undo takes it back to the version before. A draft made on a version the surface has moved on from is refused (its read set: what it was made over) unless `over` says to replace what is there",
      params: [
        { name: "draft", type: "string", doc: "a draft generate.draft answered" },
        { name: "over", type: "bool", doc: "commit though the surface has moved on since the draft was made", optional: true },
      ],
      result: "json",
      cost: "frame",
      undo: "ui.undo (the version before), or generate.restore",
      undoable: true,
    },
    {
      name: "generate.restore",
      effect: "reversible",
      summary: "A surface back to a version it had (0: empty), as a new step undo takes back",
      params: [
        { name: "surface", type: "string", doc: "a surface generate.surfaces names" },
        { name: "version", type: "integer", doc: "a version generate.versions lists; 0 for none" },
      ],
      result: "json",
      cost: "frame",
      undo: "ui.undo",
      undoable: true,
    },
    {
      name: "generate.versions",
      effect: "read",
      summary: "A surface's versions: each one's number, who made it, when, its draft and its document; and the one shown",
      params: [{ name: "surface", type: "string", doc: "a surface generate.surfaces names" }],
      result: "json",
      cost: "instant",
    },
    {
      name: "generate.drafts",
      effect: "read",
      summary: "The drafts not yet committed or discarded: each one's surface, the stage it reached and its problems",
      result: "json",
      cost: "instant",
    },
    {
      name: "generate.a2ui",
      effect: "reversible",
      summary: "A2UI messages (v0.8's surfaceUpdate, dataModelUpdate, beginRendering, deleteSurface; one, a list, or JSON lines of a stream): the components kept between calls, each surface that renders drafted as a view document — committed too when asked, so a stream shows as it comes; what is not read yet is named, not guessed",
      params: [
        { name: "messages", type: "json", doc: "A2UI messages: one, a list, or a string of JSON lines" },
        { name: "surface", type: "string", doc: "the surface every A2UI surface goes into (default: the one named as its surfaceId)", optional: true },
        { name: "commit", type: "bool", doc: "commit each draft at once (a stream shown as it comes)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "ui.undo for what it committed; generate.discard for its drafts",
      undoable: true,
    },
    {
      name: "generate.actions",
      effect: "read",
      summary: "What the person did in generated interface, in order: each event a generated view emitted (an A2UI button's action: its name, surfaceId, sourceComponentId and context) with its number, the surface and the time — after `since`",
      params: [{ name: "since", type: "integer", doc: "the last number already read (0: from the first kept)", optional: true }],
      result: "json",
      cost: "instant",
    },
    {
      name: "generate.keep",
      effect: "reversible",
      summary: "A version kept as a piece to reuse: by name, its document (checked again whenever it is drafted), what it is for, who kept it",
      params: [
        { name: "surface", type: "string", doc: "a surface generate.surfaces names" },
        { name: "name", type: "string", doc: "the piece's name: lower-case words joined by _" },
        { name: "version", type: "integer", doc: "which version (default: the one shown)", optional: true },
        { name: "doc", type: "string", doc: "what it is for", optional: true },
      ],
      result: "json",
      cost: "instant",
      undo: "generate.forget",
    },
    {
      name: "generate.pieces",
      effect: "read",
      summary: "The pieces kept for reuse: each one's name, what it is for, who kept it and from where",
      result: "json",
      cost: "instant",
    },
    {
      name: "generate.forget",
      effect: "reversible",
      summary: "A piece no longer kept: what is shown does not change",
      params: [{ name: "name", type: "string", doc: "a piece generate.pieces lists" }],
      result: "json",
      cost: "instant",
      undo: "generate.keep from the version it came from",
    },
    {
      name: "generate.export",
      effect: "read",
      summary: "The customization as one layer of data (customization@1): each surface's version shown — a theme's overlay, a slot's view document — to keep, to share, or to put over the application again (generate.import)",
      result: "json",
      cost: "instant",
    },
    {
      name: "generate.import",
      effect: "reversible",
      summary: "A customization layer (what generate.export answered) put over the application: every surface it names drafted as a draft is, and — all of them valid — each committed over what is there; nothing changes when one does not pass (each problem at its surface and JSON pointer)",
      params: [{ name: "document", type: "json", doc: "a customization@1 document: {\"$format\": \"customization@1\", \"customization\": {\"surfaces\": {…}}}" }],
      result: "json",
      cost: "bounded",
      undo: "ui.undo, a surface at a time (the version each showed before)",
    },
    {
      name: "generate.replay",
      effect: "reversible",
      summary: "The design shown in place (D-253): how the application was designed, as the replay it ships (replay@1, from the design's history), played in it — each step the scripts as they were then, run as an edit runs, under the step's caption and who made it; at the end the application as it ships again. Without arguments: the steps and where it is (`at` 0: as it ships)",
      params: [
        { name: "play", type: "bool", doc: "play on from the step shown (the first when none)", optional: true },
        { name: "from", type: "integer", doc: "play from this step (1 …)", optional: true },
        { name: "speed", type: "number", doc: "each step's time divided by this, ¼ to 4 (default 1)", optional: true },
        { name: "pause", type: "bool", doc: "stay at the step shown", optional: true },
        { name: "at", type: "integer", doc: "show this step (1 …) and stay there", optional: true },
        { name: "stop", type: "bool", doc: "the application as it ships again", optional: true },
        { name: "sound", type: "bool", doc: "its show's sound on or off (off until turned on; where the application names one and its host plays it)", optional: true },
      ],
      result: "json",
      cost: "instant",
      undo: "generate.replay {stop: true}",
    },
    {
      name: "generate.discard",
      effect: "reversible",
      summary: "A draft let go: nothing shown changes",
      params: [{ name: "draft", type: "string", doc: "a draft generate.draft answered" }],
      result: "json",
      cost: "instant",
      undo: "generate.draft with the same document",
    },
  ],
  tasks: [
    {
      name: "see-where-generation-may-go",
      summary: "Read the places generated interface may go, how open generation is here and the limits",
      doc: "Where an application lets generated interface in (D-144), `generate.surfaces` comes first: the places it may go, how open generation is (off, data, limited, all) and the limits. Off is an answer. Data means a view document and no verbs. Limited lists the components and verbs that may be used. These are the application's to decide: do not try to get around them.",
      steps: [
        { op: "generate.surfaces" },
      ],
    },
    {
      name: "draft-preview-and-commit",
      summary: "Draft a view document for a surface, show the person what it would make, and commit it as the surface's next version",
      doc: "`generate.draft` takes a view document for a surface (or code, where the openness allows it). A refusal names every problem at its place: fix them all and draft again. When the person is to decide, `generate.preview` the draft and show them the pictures and the changes; nothing of it stays. `generate.commit` makes the draft the surface's next version, and `generate.versions` says who made each version. Undo takes a commit back to the version before.",
      steps: [
        { op: "generate.draft", surface: "extras", document: { omui: "0.1", view: { root: { type: "box" } } } },
        { op: "generate.preview", draft: "d1" },
        { op: "generate.commit", draft: "d1" },
        { op: "generate.versions", surface: "extras" },
      ],
    },
    {
      name: "go-back-to-a-version",
      summary: "Put a surface back to a version it had",
      doc: "`generate.restore` goes to any version `generate.versions` lists (0 for none), as a new step that undo takes back.",
      steps: [
        { op: "generate.versions", surface: "extras" },
        { op: "generate.restore", surface: "extras", version: 1 },
      ],
    },
  ],
  // What a draft must hold (D-322, D-325): `generate.draft` refuses a document that breaks one, naming it; the same
  // checks are view documents' own (omui.viewdoc), which `omui check` and the designer report.
  rules: [
    {
      name: "explicit-ids",
      summary: "Every node a person or an agent operates has an explicit id.",
      why: "A node's id is how an agent, a test and the next edit name it (spec S-8); one taken from its text or place names another node, or none, once they change.",
      applies: ["generate.draft", "generate.commit"],
      check: "generate.draft",
      bad: { op: "generate.draft", surface: "extras", document: { omui: "0.1", view: { root: { type: "button", props: { text: "Go" } } } } },
      good: { op: "generate.draft", surface: "extras", document: { omui: "0.1", view: { root: { type: "button", id: "go", props: { text: "Go" } } } } },
    },
    {
      name: "closed-set-words",
      summary: "A runtime property with a closed set takes its words only (spec V-5).",
      why: "A word outside the set is the default at run time: `justify: \"space-between\"` (CSS's spelling) lays a column out at its start.",
      applies: ["generate.draft", "generate.commit"],
      check: "generate.draft",
      bad: { op: "generate.draft", surface: "extras", document: { omui: "0.1", view: { root: { type: "column", props: { justify: "space-between" } } } } },
      good: { op: "generate.draft", surface: "extras", document: { omui: "0.1", view: { root: { type: "column", props: { justify: "space_between" } } } } },
    },
  ],
});
