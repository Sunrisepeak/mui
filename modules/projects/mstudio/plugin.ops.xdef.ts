// A plugin as a designed subject (the design 2026-12-20 §16's `plugin dev`, the plan's P2): the subject `plugin` —
// its sources are its own files (its manifest, its catalogs, its code, its views, its cases), each a node of its
// structure whose text is a property written by `plugin.edit`; every edit is put in by reloading the plugin, its
// state kept; its history is the kernel's (commit, branch, switch, revert, diff, merge, tag). An edit made by an
// agent makes that agent its author (§13.8): the plugin does no more than that agent may. ops-gen makes the table
// (src/catalog/plugin_catalog.cppm) and the listings (plugin.ops.json, plugin.ops.md). Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "plugin",
  module: "mstudio",
  partition: "plugin_catalog",
  namespace: "mstudio::plugin_catalog",
  doc: "A plugin of Meng Studio designed while it runs (`mstudio plugin dev`): its files are its sources — `plugin.sources` lists them, `props` of one gives its text and the request that writes it — and an edit (`plugin.edit`) is put in by reloading the plugin with its state kept, or refused with nothing changed when it does not load. Its history is the design's: `plugin.history.commit` keeps the files as they are, `branch`, `switch`, `revert`, `diff`, `merge` and `tag` as for any design. An agent's edit makes it the plugin's author: its operations do no more than that agent may.",
  generated: "src/catalog",
  tasks: [
    {
      name: "change-a-view",
      summary: "Change a plugin's view, see it, keep it or take it back",
      doc: "plugin.sources lists the files; `props` of a view's file gives its text and the request that writes it; plugin.edit with the new text reloads the plugin (its state kept) and the window shows the view at its next frame; plugin.history.commit keeps it; `undo` puts the bytes back.",
      steps: [{ op: "plugin.sources" }, { op: "plugin.history" }],
    },
  ],
  operations: [
    {
      name: "plugin.sources",
      effect: "read",
      summary: "The plugin's files — its sources — each with its kind (manifest, catalog, code, view, cases, file) and size, its author as it is now (who last edited it here, else its manifest's), and the effects it declares",
      params: [],
      result: "json",
      cost: "instant",
      examples: [{ op: "plugin.sources" }],
    },
    {
      name: "plugin.edit",
      effect: "reversible",
      summary: "Writes one of the plugin's files (or several at once) and reloads the plugin, its state kept — or, when it does not load, puts the file back and says why, nothing changed. The editor becomes its author",
      params: [
        { name: "path", type: "string", doc: "the file, inside the plugin's directory (ui/notes.view.xdef.ts)", optional: true },
        { name: "text", type: "string", doc: "its whole new text; null takes the file out; {\"base64\": …} where its bytes are no text (a picture)", optional: true },
        { name: "files", type: "json", doc: "several files at once, path → text (null takes one out; {\"base64\": …} where the bytes are no text): a catalog and the code that defines it change together", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: plugin.edit with the text it had",
      examples: [{ op: "plugin.edit", path: "notes.cases.xdef.ts", text: "// …" }],
    },
    {
      name: "plugin.history",
      effect: "read",
      summary: "The plugin's history: the branch designed on, every branch and tag at its commit, a branch's commits newest first (message, who, when), and whether its files have changes not committed",
      params: [
        { name: "branch", type: "string", doc: "whose commits (the one designed on when absent)", optional: true },
        { name: "limit", type: "integer", doc: "at most this many (50)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      examples: [{ op: "plugin.history" }],
    },
    {
      name: "plugin.history.commit",
      effect: "reversible",
      summary: "Keeps the plugin's files as they are as a commit on the branch designed on (under .mstudio/history in its directory)",
      params: [{ name: "message", type: "string", doc: "what this state of the plugin is" }],
      result: "json",
      cost: "bounded",
      undo: "plugin.history.revert to the commit before",
      examples: [{ op: "plugin.history.commit", message: "the first view" }],
    },
    {
      name: "plugin.history.branch",
      effect: "reversible",
      summary: "A new branch at a commit (the one designed on when absent): an agent tries its way there without touching the others'",
      params: [
        { name: "name", type: "string", doc: "letters, digits, - _ . /" },
        { name: "at", type: "string", doc: "a branch, a tag, a commit", optional: true },
      ],
      result: "json",
      cost: "instant",
      undo: "none: a branch is a name for a commit; it changes no file",
      examples: [{ op: "plugin.history.branch", name: "helper/try" }],
    },
    {
      name: "plugin.history.switch",
      effect: "reversible",
      summary: "Designs on another branch — or shows any commit — its files put in and the plugin reloaded, its state kept; changes not committed are refused unless `force` drops them",
      params: [
        { name: "to", type: "string", doc: "a branch, a tag or a commit" },
        { name: "force", type: "bool", doc: "drop changes not committed", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "plugin.history.switch back",
      examples: [{ op: "plugin.history.switch", to: "main" }],
    },
    {
      name: "plugin.history.revert",
      effect: "reversible",
      summary: "The plugin's files back as they were at a commit, the plugin reloaded, kept as a new commit",
      params: [{ name: "to", type: "string", doc: "a commit: an id, a tag, a branch, or name~n" }],
      result: "json",
      cost: "bounded",
      undo: "plugin.history.revert to the commit it made the step from",
      examples: [{ op: "plugin.history.revert", to: "HEAD~1" }],
    },
    {
      name: "plugin.history.diff",
      effect: "read",
      summary: "What changed between two states of the plugin, file by file: the first line that differs, the lines before and after",
      params: [
        { name: "from", type: "string", doc: "a commit (HEAD when absent)", optional: true },
        { name: "to", type: "string", doc: "a commit (the files now when absent)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      examples: [{ op: "plugin.history.diff" }],
    },
    {
      name: "plugin.history.merge",
      effect: "reversible",
      summary: "Another branch's changes brought in line by line from their common commit; both changing the same lines merges nothing and names the files",
      params: [{ name: "from", type: "string", doc: "a branch (or a commit)" }],
      result: "json",
      cost: "bounded",
      undo: "plugin.history.revert to HEAD~1",
      examples: [{ op: "plugin.history.merge", from: "helper/try" }],
    },
    {
      name: "plugin.history.offer",
      effect: "reversible",
      summary: "Offline edits offered back: texts made elsewhere — a participant's edits while it was offline — as a branch of their own (`offline/<actor>/<name>`) at the commit they were made from; HEAD stays, and a merge from that branch takes them in",
      params: [
        { name: "base", type: "string", doc: "the commit the texts were made from (the head when the participant left)" },
        { name: "texts", type: "json", doc: "each source's path to its text: the state made offline, whole" },
        { name: "name", type: "string", doc: "the branch's last word (`edits` when absent)", optional: true },
        { name: "message", type: "string", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "none: a branch of its own; plugin.history.merge takes it in",
      examples: [{ op: "plugin.history.offer", base: "main~1", texts: { "main.ts": "…" }, name: "train" }],
      next: [{ why: "take the offline edits in", request: { op: "plugin.history.merge", from: "offline/agent-ada/edits" } }],
    },
    {
      name: "plugin.history.tag",
      effect: "reversible",
      summary: "A name for a commit (the last on the branch designed on when absent)",
      params: [
        { name: "name", type: "string", doc: "letters, digits, - _ . /" },
        { name: "at", type: "string", doc: "a commit", optional: true },
      ],
      result: "json",
      cost: "instant",
      undo: "none: a tag is a name for a commit; it changes no file",
      examples: [{ op: "plugin.history.tag", name: "v1" }],
    },
  ],
});
