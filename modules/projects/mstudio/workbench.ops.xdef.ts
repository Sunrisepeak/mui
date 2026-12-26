// The workbench's operations (the design 2026-12-20 §11.2, the plan's S4): Meng Studio's own catalog, the subject
// `workbench` — the layout, areas and the canvas's cards, what each participant selects and looks at, the plugins,
// the settings. A person's gesture in the workbench and an agent's request are the same operations, decided and
// recorded alike; every change answers with the request that takes it back (`undo`). ops-gen makes the table
// (src/catalog/catalog.cppm) and the listings (workbench.ops.json, workbench.ops.md). Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "workbench",
  module: "mstudio",
  namespace: "mstudio::catalog",
  doc: "Meng Studio's workbench: its layout (windows of areas, each an editor of a type, and the canvas with its cards), each participant's view, the plugins and the settings. Every editor is a plugin; every change of the workbench is one of these operations, made by a person's gesture or an agent's request alike, and answers with `undo`: the request that takes it back.",
  generated: "src/catalog",
  operations: [
    { name: "workbench.layout.get", effect: "read", summary: "The layout as it is: windows of splits, tab groups and areas (each an editor of a type, what it shows and its state), the home, the canvas's cards and view", result: "json" },
    {
      name: "workbench.layout.set", effect: "reversible", summary: "Put a whole layout in place (its snapshot, `workbench@1`), or some of its areas, each editor a type known here", result: "json", cost: "frame",
      params: [
        { name: "layout", type: "json", doc: "{\"$format\":\"workbench@1\",\"workbench\":{…}}, as workbench.layout.get answers it" },
        { name: "was", type: "json", doc: "with `areas`: the layout as the change being taken back left it, so that only what it did is put back", optional: true },
        { name: "areas", type: "json", doc: "[\"preview\", …]: only these areas and cards are put as `layout` has them (closed where it has none), the others left as they are", optional: true },
      ],
      undo: "the answer's `undo`: workbench.layout.set with the layout before, of the areas the change was of",
      examples: [{ op: "workbench.layout.set", layout: { $format: "workbench@1", workbench: { home: "canvas", windows: [{ id: "main", root: { area: "outline", editor: "outline" } }] } } }],
    },
    { name: "workbench.layout.reset", effect: "reversible", summary: "The project's layout again, without what was laid over it", result: "json", cost: "frame", undo: "the answer's `undo`" },
    {
      name: "workbench.area.open", effect: "reversible", summary: "Open an editor in an area: as a tab beside an area, or split beside it on one side", result: "json", cost: "frame",
      params: [
        { name: "editor", type: "string", doc: "an editor type, as workbench.editors lists them" },
        { name: "of", type: "string", doc: "what it shows: a node's address or a document", optional: true },
        { name: "subject", type: "string", doc: "the designed subject that is in: `document`, `timeline`, `rig`, … (none: the first here that has it)", optional: true },
        { name: "beside", type: "string", doc: "the area it goes beside, taking a panel's share of it (none: the main window's first that is no panel)", optional: true },
        { name: "side", type: "string", doc: "tab (with it), or a side to split on", values: ["tab", "left", "right", "top", "bottom"], optional: true },
        { name: "id", type: "string", doc: "its id (none: one is made from the editor's)", optional: true },
      ],
      undo: "workbench.area.close of the answer's `area`",
      examples: [{ op: "workbench.area.open", editor: "properties", of: "bounce/objects/ball", side: "right" }],
    },
    {
      name: "workbench.area.close", effect: "reversible", summary: "Close an area; a split or a tab group left with one takes its place", result: "json", cost: "frame",
      params: [{ name: "area", type: "string", doc: "the area's id" }], undo: "the answer's `undo`", examples: [{ op: "workbench.area.close", area: "properties" }],
    },
    {
      name: "workbench.area.switch", effect: "reversible", summary: "Make an area another type of editor, keeping where it is (Blender's editor switch)", result: "json", cost: "frame",
      params: [
        { name: "area", type: "string" }, { name: "editor", type: "string", doc: "an editor type" },
        { name: "of", type: "string", doc: "what it shows (none: what the area showed; of an editor that follows the choice, what is chosen)", optional: true },
        { name: "subject", type: "string", doc: "the designed subject that is in (none: the first here that has it)", optional: true },
      ],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.switch", area: "preview", editor: "timeline" }],
    },
    {
      name: "workbench.area.move", effect: "reversible", summary: "Move an area beside another: as a tab with it, or split on a side", result: "json", cost: "frame",
      params: [{ name: "area", type: "string" }, { name: "beside", type: "string" }, { name: "side", type: "string", values: ["tab", "left", "right", "top", "bottom"], optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.move", area: "properties", beside: "outline", side: "bottom" }],
    },
    {
      name: "workbench.area.detach", effect: "reversible", summary: "An area in a window of its own (the host opens one beside the main window), keeping its id, editor, what it shows and its state", result: "json", cost: "frame",
      params: [{ name: "area", type: "string" }, { name: "window", type: "string", doc: "the new window's id (none: window-<area>)", optional: true }, { name: "title", type: "string", doc: "its title (none: the editor and what it shows)", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.detach", area: "properties" }],
    },
    {
      name: "workbench.area.dock", effect: "reversible", summary: "An area of a window of its own put back in the main window beside another (its window closes when it held only it), keeping its id and state", result: "json", cost: "frame",
      params: [{ name: "area", type: "string" }, { name: "beside", type: "string", doc: "the area it goes beside (none: the main window's first that is no panel)", optional: true }, { name: "side", type: "string", values: ["tab", "left", "right", "top", "bottom"], optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.dock", area: "properties", beside: "canvas", side: "right" }],
    },
    {
      name: "workbench.area.show", effect: "reversible", summary: "Bring an area to the front of its tab group", result: "json", cost: "instant",
      params: [{ name: "area", type: "string" }], undo: "the answer's `undo`", examples: [{ op: "workbench.area.show", area: "source" }],
    },
    {
      name: "workbench.area.resize", effect: "reversible", summary: "Move the divider between two areas beside each other: `area`'s side takes `share` of the room the two have together, the others as large as they were", result: "json", cost: "instant",
      keywords: "width height split drag divider larger smaller",
      params: [
        { name: "area", type: "string" },
        { name: "share", type: "number", doc: "0 to 1, of the room of the two sides (neither less than 0.05)" },
        { name: "beside", type: "string", doc: "the area across the divider (none: the one after it in its split, else the one before)", optional: true },
      ],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.resize", area: "properties", beside: "canvas", share: 0.25 }],
    },
    {
      name: "workbench.area.maximize", effect: "reversible", summary: "An area over the whole of its window for now, the others kept as they are; asked again, back among them", result: "json", cost: "instant",
      keywords: "full screen whole fill restore",
      params: [{ name: "area", type: "string" }, { name: "on", type: "bool", doc: "false: back among the others (none: the other of the two)", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.maximize", area: "preview" }],
    },
    {
      name: "workbench.area.state", effect: "reversible", summary: "Set an area's editor state (what it keeps: a scroll, a time, an expanded node)", result: "json", cost: "instant",
      params: [{ name: "area", type: "string" }, { name: "state", type: "json" }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.area.state", area: "preview", state: { time: 0.5 } }],
    },
    {
      name: "workbench.canvas.place", effect: "reversible", summary: "Place a card on the canvas: an editor of a type showing something, where and how large", result: "json", cost: "frame",
      params: [
        { name: "editor", type: "string" }, { name: "of", type: "string", optional: true },
        { name: "subject", type: "string", doc: "the designed subject that is in (none: the first here that has it)", optional: true },
        { name: "x", type: "number", optional: true }, { name: "y", type: "number", optional: true }, { name: "w", type: "number", optional: true }, { name: "h", type: "number", optional: true },
        { name: "id", type: "string", optional: true },
      ],
      undo: "workbench.canvas.remove of the answer's `card`", examples: [{ op: "workbench.canvas.place", editor: "preview", of: "bounce", x: 0, y: 0, w: 480, h: 320 }],
    },
    {
      name: "workbench.canvas.move", effect: "reversible", summary: "Move or resize a card", result: "json", cost: "instant",
      params: [{ name: "card", type: "string" }, { name: "x", type: "number", optional: true }, { name: "y", type: "number", optional: true }, { name: "w", type: "number", optional: true }, { name: "h", type: "number", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.canvas.move", card: "bounce-card", x: 600 }],
    },
    {
      name: "workbench.canvas.remove", effect: "reversible", summary: "Take a card off the canvas", result: "json", cost: "instant",
      params: [{ name: "card", type: "string" }], undo: "the answer's `undo`", examples: [{ op: "workbench.canvas.remove", card: "bounce-card" }],
    },
    {
      name: "workbench.canvas.arrange", effect: "reversible", summary: "The canvas tidied: the documents put somewhere by hand go back to where the canvas lays them out by itself (a card with a state of its own stays)", result: "json", cost: "frame",
      undo: "the answer's `undo`", examples: [{ op: "workbench.canvas.arrange" }],
    },
    {
      name: "workbench.canvas.view", effect: "reversible", summary: "Where the canvas looks and how near: its top left point and zoom (x 0, y 0 and zoom 1: the whole of what lies on it, whatever that is then)", result: "json", cost: "instant",
      params: [{ name: "x", type: "number", optional: true }, { name: "y", type: "number", optional: true }, { name: "zoom", type: "number", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.canvas.view", zoom: 2 }],
    },
    {
      name: "workbench.canvas.expand", effect: "reversible", summary: "A card becomes an area — the same editor and its state, placed in the window — and leaves the canvas", result: "json", cost: "frame",
      params: [{ name: "card", type: "string" }, { name: "beside", type: "string", optional: true }, { name: "side", type: "string", values: ["tab", "left", "right", "top", "bottom"], optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.canvas.expand", card: "bounce-card", side: "right" }],
    },
    {
      name: "workbench.canvas.collapse", effect: "reversible", summary: "An area becomes a card on the canvas — the same editor and its state — and leaves the window", result: "json", cost: "frame",
      params: [{ name: "area", type: "string" }, { name: "x", type: "number", optional: true }, { name: "y", type: "number", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.canvas.collapse", area: "preview", x: 0, y: 400 }],
    },
    {
      name: "workbench.designer.enter", effect: "reversible", summary: "The window becomes the interface of the designer that opens a node (a state machine, a timeline, a rig …) — the nearest to it on the way from the top that one opens — in the canvas's place; leave takes it back", result: "json", cost: "frame",
      params: [{ name: "of", type: "string", doc: "the node" }, { name: "subject", type: "string", doc: "the designed subject it is in" }, { name: "editor", type: "string", doc: "the designer, by its editor type (none: the first that opens it)", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.designer.enter", subject: "machine", of: "player" }],
    },
    {
      name: "workbench.designer.leave", effect: "reversible", summary: "Back from a designer's interface to the canvas, where it was looked at", result: "json", cost: "frame",
      undo: "the answer's `undo`", examples: [{ op: "workbench.designer.leave" }],
    },
    { name: "workbench.editors", effect: "read", summary: "The editor types here: built in and contributed by enabled plugins, each with the kinds it opens whether it shows what is chosen where no place is named (`follows`) and whether it is a designer with an interface of its own (`designer`)", result: "json" },
    {
      name: "workbench.view.get", effect: "read", summary: "Where a participant looks: the area in front of them and their view of the canvas (none: your own)", result: "json",
      params: [{ name: "participant", type: "string", doc: "whose: an actor as openas writes it (none: yours)", optional: true }],
    },
    {
      name: "workbench.view.set", effect: "reversible", summary: "Where you look: the area in front of you, your view of the canvas (each participant has their own)", result: "json", cost: "instant",
      params: [{ name: "area", type: "string", doc: "an area's id (\"\": the canvas)", optional: true }, { name: "x", type: "number", optional: true }, { name: "y", type: "number", optional: true }, { name: "zoom", type: "number", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.view.set", area: "preview" }],
    },
    { name: "workbench.participants", effect: "read", summary: "Who is here: each person and agent with their role, their level, selection and pointer (a person's is theirs: `presence`), the places they hold and what of theirs waits for a person", result: "json" },
    { name: "workbench.roles", effect: "read", summary: "The roles here (role@1): each one's name, what it is for, its level, the subjects it works with and those it reviews, and who has it", result: "json", cost: "instant" },
    {
      name: "workbench.role.define", effect: "reversible", summary: "Define a role, or replace one of the same name: a person's to do. A participant given it asks its subjects alone, works at its level at most and reads its review duties (`changes` with `duties`)",
      result: "json", cost: "instant",
      params: [{ name: "role", type: "json", doc: "{\"$format\":\"role@1\",\"role\":{name, doc, level, subjects, reviews}}" }],
      undo: "the answer's `undo`",
      examples: [{ op: "workbench.role.define", role: { $format: "role@1", role: { name: "reviewer", doc: "Looks at what agents changed", level: "observe", subjects: ["world"], reviews: ["world"] } } }],
    },
    {
      name: "workbench.role.remove", effect: "reversible", summary: "Take a role out of those defined: a person's to do; refused while a participant has it",
      result: "json", cost: "instant", params: [{ name: "name", type: "string", doc: "the role's name" }], undo: "the answer's `undo`",
      examples: [{ op: "workbench.role.remove", name: "reviewer" }],
    },
    {
      name: "workbench.role.set", effect: "reversible", summary: "Give a participant a role, or take theirs away (`role` \"\"): a person's to do; their next request is under it",
      result: "json", cost: "instant",
      params: [{ name: "participant", type: "string", doc: "an actor as openas writes it (`agent:helper`)" }, { name: "role", type: "string", doc: "a defined role's name (\"\": none)" }],
      undo: "the answer's `undo`",
      examples: [{ op: "workbench.role.set", participant: "agent:helper", role: "reviewer" }],
    },
    { name: "workbench.policy.get", effect: "read", summary: "The levels agents work at (policy@1: observe, propose, edit, open; one for all, one an agent) and the access they make", result: "json" },
    {
      name: "workbench.policy.set", effect: "reversible", summary: "Set the level for every agent, or for one: a person raises a level, anyone lowers one", result: "json", cost: "instant",
      params: [{ name: "level", type: "string", values: ["observe", "propose", "edit", "open"] }, { name: "agent", type: "string", doc: "one agent's own, as openas writes an actor (none: every agent)", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "workbench.policy.set", level: "propose", agent: "agent:helper" }],
    },
    {
      name: "workbench.stop", effect: "reversible", summary: "Stop every agent at once: grants and standing approvals taken back, claims let go, transactions under way dropped; what was committed stays and can be taken back", result: "json", cost: "instant",
      undo: "none needed: a person gives grants again; what agents committed is taken back by `undo`", examples: [{ op: "workbench.stop" }],
    },
    {
      name: "workbench.grant", effect: "reversible", summary: "Give an agent a grant (openas §5.5): operations it runs unasked, at its places, until its end, within its budget; or an approval, answering another's questions in the person's stead. A person gives one",
      result: "json", cost: "instant", keywords: "allow permit approver delegate places budget expire invite",
      params: [{ name: "grant", type: "string", doc: "as openas writes one: actor=effect[@operations][#places][|until=…][|runs=…][|answers=…]" }],
      undo: "the answer's `undo`: the grant taken back", examples: [{ op: "workbench.grant", grant: "agent:helper=reversible@document.*#document/shapes|runs=20" }, { op: "workbench.grant", grant: "agent:reviewer=irreversible@document.*|answers=agent:helper" }],
    },
    { name: "workbench.grants", effect: "read", summary: "The grants given here: each one's number, its text, how many requests it let run (an approval: answers it gave)", result: "json" },
    {
      name: "workbench.revoke", effect: "reversible", summary: "Take a grant back by its number: a person takes back any, an agent those given to it",
      result: "json", cost: "instant", params: [{ name: "grant", type: "integer", doc: "its number, as workbench.grants lists it" }],
      undo: "the answer's `undo`: the same grant given again (under a new number)", examples: [{ op: "workbench.revoke", grant: 1 }],
    },
    {
      name: "workbench.facts.verify", effect: "read", summary: "Whether a book of facts is as its hash chain says: this workbench's (each line against its link, the whole against the head it holds), or a copy in a file against the head a participant kept — a line altered, moved, removed or added is found with its place",
      result: "json", cost: "bounded", keywords: "audit tamper chain integrity head",
      params: [
        { name: "file", type: "path", doc: "a book in a file, as workbench.facts.export writes one (none: this workbench's)", optional: true },
        { name: "head", type: "json", doc: "the head kept: {\"count\": 12, \"hash\": \"<64 hex>\"}, as export answers it", optional: true },
      ],
      examples: [{ op: "workbench.facts.verify" }, { op: "workbench.facts.verify", file: "facts.copy.jsonl", head: { count: 12, hash: "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" } }],
    },
    {
      name: "workbench.facts.export", effect: "reversible", summary: "This workbench's book of facts as a file a reader checks without it (each fact a line with its link), and the head to keep and check it against",
      result: "json", cost: "bounded", keywords: "audit save book chain",
      params: [{ name: "file", type: "path", doc: "a new file's name in the project's out/ (none: facts.<count>.jsonl); a person's own request may name a path; a file there is not replaced", optional: true }],
      undo: "delete the file it names", examples: [{ op: "workbench.facts.export", file: "facts.copy.jsonl" }],
    },
    { name: "workbench.plugin.list", effect: "read", summary: "The plugins here: each one's name, version, role, tier, state, why it is refused or failed, its code's hash", result: "json" },
    {
      name: "workbench.plugin.describe", effect: "read", summary: "One plugin whole: its manifest, its contributions and effects, its state and why; a service's program: its process, how often and why it ended, how its bounds are held", result: "json",
      params: [{ name: "name", type: "string" }], examples: [{ op: "workbench.plugin.describe", name: "notes" }],
    },
    {
      name: "workbench.plugin.enable", effect: "reversible", summary: "Enable a plugin: checked against this host and its requirements, activated by what names it. One this user has not agreed to run (found in a project or a directory, not shipped) is a person's decision: their own request (with `answer` for a program or an agent's work), or their approval of another's; enabling is the agreement", result: "json", cost: "bounded",
      params: [{ name: "name", type: "string" }], undo: "workbench.plugin.disable", examples: [{ op: "workbench.plugin.enable", name: "notes" }],
    },
    {
      name: "workbench.plugin.disable", effect: "reversible", summary: "Disable a plugin, and those that require it", result: "json", cost: "bounded",
      params: [{ name: "name", type: "string" }], undo: "workbench.plugin.enable", examples: [{ op: "workbench.plugin.disable", name: "notes" }],
    },
    {
      name: "workbench.plugin.reload", effect: "reversible", summary: "Read a plugin again from where it was found and serve its change at once; a program (a service) whose code changed is agreed to again first, as enabling asks", result: "json", cost: "bounded",
      params: [{ name: "name", type: "string" }], undo: "none: what it reads is its files; their history takes it back", examples: [{ op: "workbench.plugin.reload", name: "notes" }],
    },
    { name: "workbench.status", effect: "read", summary: "The workbench at a glance, as the bar of its window shows it: the project and what of it is not saved, what was done last and by whom, who is here and where, how many requests wait for the person, what agents may do, the plugins that serve and those that fail (why), and — of a window — how it runs (its frames a second, the slowest of them, whether its picture is whole, what draws it)", result: "json", cost: "instant", keywords: "overview glance bar fps frames health who doing", params: [], examples: [{ op: "workbench.status" }] },
    { name: "workbench.shared", effect: "read", summary: "Whether the project is shared with other machines: this window its authority (where it listens, how many are here), or a participant's that follows one (as whom, the link and its round trip, the changes not answered yet, the branch its offline edits were offered as, why it is away or refused)", result: "json", cost: "instant", keywords: "collaborate remote participant offline join", params: [], examples: [{ op: "workbench.shared" }] },
    { name: "workbench.saved", effect: "read", summary: "Whether the project's files are where they last: where that is (the disk, a page's own store), how many changed files are not there yet, and why a write failed", result: "json", cost: "instant", keywords: "unsaved written persist store flush" },
    {
      name: "workbench.save", effect: "reversible", summary: "Write what is not saved yet now, without waiting for its turn; answers as `workbench.saved` does (a page's store finishes a little later: ask it again)", result: "json", cost: "bounded", keywords: "flush persist store",
      undo: "none needed: what was edited is taken back by `undo`", examples: [{ op: "workbench.save" }],
    },
    {
      name: "workbench.settings.get", effect: "read", summary: "The settings, typed, with their values and defaults: the workbench's own, how others' work is shown (`participants.shown`, `.pace`, `.acts`), and each plugin's (`<plugin>.<name>`)", result: "json",
      params: [{ name: "name", type: "string", optional: true }],
    },
    {
      name: "workbench.settings.set", effect: "reversible", summary: "Set a setting to a value of its type. How the work and the window are shown to the person (`participants.*`, `window.appearance`) is theirs: another participant asks them, by an approval", result: "json", cost: "instant",
      params: [{ name: "name", type: "string", doc: "a setting as workbench.settings.get names it" }, { name: "value", type: "json" }],
      undo: "the answer's `undo`",
      examples: [{ op: "workbench.settings.set", name: "participants.shown", value: "pointer" }, { op: "workbench.settings.set", name: "participants.acts", value: { travel: { trail: "shadow" } } }],
    },
  ],
  tasks: [
    {
      name: "lay-out-the-workbench",
      summary: "See the layout, open a properties editor beside the preview, and take it back",
      doc: "workbench.layout.get shows the areas and cards by id; an area or a card is addressed by its id wherever it is. Each change answers `undo`, the request that takes it back: send it as it is. How an area is looked at (its state, the tab in front, one over its window, the canvas's view) is no change of the design: the kernel's `undo` does not take it back.",
      steps: [
        { op: "workbench.layout.get" },
        { op: "workbench.editors" },
        { op: "workbench.area.open", editor: "properties", side: "right" },
      ],
    },
  ],
});
