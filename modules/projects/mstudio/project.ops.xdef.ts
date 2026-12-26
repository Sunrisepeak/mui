// A project's history (the plan 2026-12-21's CO1): the subject `project` — every domain's sources under one history, as
// a repository's are under git's: a commit holds all of them, a branch is designed on, a merge is made as each domain
// knows its structure, and the edits a participant made offline come back as a branch. Its sources are the domains',
// each path under its subject's name (`document/welcome.animation.xdef.json`). ops-gen makes the table
// (src/catalog/project_catalog.cppm) and the listings (project.ops.json, project.ops.md). Effects are openas's.
import { defineOps } from "mlibs/define";

const at = { name: "at", type: "string", doc: "a branch, a tag, a commit or name~n (HEAD when absent)", optional: true } as const;

export default defineOps({
  product: "project",
  module: "mstudio",
  partition: "project_catalog",
  namespace: "mstudio::project_catalog",
  doc: "The project open in the workbench, whole: `sources` answers every domain's texts, each path under its subject's name; `project.edit` puts several in at once, over domains, all or none; `project.history` and its operations keep commits and branches of them all. A merge takes what each side changed apart and names each place both changed, with the request that takes theirs.",
  generated: "src/catalog",
  tasks: [
    {
      name: "try-and-keep",
      summary: "Try a change on a branch of the project and take it in",
      doc: "project.history.commit keeps the project as it is; project.history.branch and .switch go to a branch of one's own; edit with the domains' operations and commit; .switch back and project.history.merge takes the branch in. project.history.diff shows what differs at any step.",
      steps: [{ op: "project.history" }, { op: "project.history.diff" }],
    },
  ],
  operations: [
    {
      name: "project.edit",
      effect: "reversible",
      summary: "Edits the sources of the project's domains, several at once: a whole text put in, or one stretch of a text changed; each domain reads its own whole, and one that refuses leaves every domain as it was. A source not named stays as it is; the answer names the lines changed",
      params: [
        { name: "texts", type: "json", doc: "path → {\"find\": …, \"put\": …}, one stretch of its text put anew (`find` is in it exactly once; its line breaks are kept), or its whole new text (a new source), or null to take it out; the path is under its subject's name (document/src/stage.ts)" },
        { name: "expects", type: "json", doc: "path → the hash its text has now, as an earlier answer gave it (null: it is not there); one that is another by now refuses the whole as a conflict", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: project.edit with the texts there were, expecting those put in",
      examples: [{ op: "project.edit", texts: { "document/src/stage.ts": { find: "index < 3 ? \"#ff7a08\"", put: "index < 3 ? \"#1f7bff\"" } } }],
    },
    {
      name: "project.history",
      effect: "read",
      summary: "The project's history: the branch designed on, every branch and tag at its commit, a branch's commits newest first (message, who, when, the sources changed), and whether there are changes not committed",
      params: [
        { name: "branch", type: "string", doc: "whose commits (the one designed on when absent)", optional: true },
        { name: "limit", type: "integer", doc: "at most this many (50)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      examples: [{ op: "project.history" }],
    },
    {
      name: "project.history.commit",
      effect: "reversible",
      summary: "Keeps every domain's sources as they are as a commit on the branch designed on (under .mstudio/history in the project)",
      params: [{ name: "message", type: "string", doc: "what this state of the project is" }],
      result: "json",
      cost: "bounded",
      undo: "none is needed: a commit changes no source",
      examples: [{ op: "project.history.commit", message: "the ball lands softer" }],
    },
    {
      name: "project.history.branch",
      effect: "reversible",
      summary: "A new branch at a commit: a way tried there touches nobody else's",
      params: [{ name: "name", type: "string", doc: "letters, digits, - _ . /" }, at],
      result: "json",
      cost: "instant",
      undo: "none is needed: a branch is a name for a commit; it changes no source",
      examples: [{ op: "project.history.branch", name: "helper/softer" }],
    },
    {
      name: "project.history.switch",
      effect: "reversible",
      summary: "Designs on another branch, or shows any commit: every domain's sources put in as they are there. Changes not committed are refused unless `force` drops them",
      params: [
        { name: "to", type: "string", doc: "a branch, a tag or a commit" },
        { name: "force", type: "bool", doc: "drop changes not committed", optional: true },
        { name: "at", type: "string", doc: "with a branch: the commit to put it at (what the undo of a merge asks)", optional: true },
        { name: "texts", type: "json", doc: "changes not committed to have there besides, path → text (what an undo puts back)", optional: true },
        { name: "expects", type: "json", doc: "path → the hash its text has now, as an answer gave it; refused as a conflict where one is another by now", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: project.history.switch back, with the changes dropped",
      examples: [{ op: "project.history.switch", to: "main" }],
    },
    {
      name: "project.history.revert",
      effect: "reversible",
      summary: "Every domain's sources back as they were at a commit, kept as a new commit",
      params: [{ name: "to", type: "string", doc: "a commit: an id, a tag, a branch, or name~n" }],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: project.history.switch back, the branch at the commit it was at",
      examples: [{ op: "project.history.revert", to: "HEAD~1" }],
    },
    {
      name: "project.history.diff",
      effect: "read",
      summary: "What changed between two states of the project, source by source: the first line that differs, the lines before and after",
      params: [
        { name: "from", type: "string", doc: "a commit (HEAD when absent)", optional: true },
        { name: "to", type: "string", doc: "a commit (the project now when absent)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      examples: [{ op: "project.history.diff" }],
    },
    {
      name: "project.history.merge",
      effect: "reversible",
      summary: "Another branch's changes taken in, as each domain knows its structure: what either side changed alone is taken, the same change once; a place both changed apart merges nothing and is named by its address with the request that takes theirs",
      params: [
        { name: "from", type: "string", doc: "a branch or a commit" },
        { name: "keep", type: "json", doc: "places to keep as ours: [{address, property}], as the refusal names them", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: project.history.switch back, the branch at the commit it was at",
      examples: [{ op: "project.history.merge", from: "helper/softer" }],
    },
    {
      name: "project.history.offer",
      effect: "reversible",
      summary: "Edits made offline offered back: the project's texts as a participant left them, as a branch of their own (`offline/<actor>/<name>`) at the commit they were made from. What is designed on stays; a merge takes them in",
      params: [
        { name: "base", type: "string", doc: "the commit the texts were made from" },
        { name: "texts", type: "json", doc: "each source's path to its text: the project as made offline, whole" },
        { name: "name", type: "string", doc: "the branch's last word (`edits` when absent)", optional: true },
        { name: "message", type: "string", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "none is needed: a branch of its own; it changes no source",
      examples: [{ op: "project.history.offer", base: "main~1", texts: { "document/welcome.animation.xdef.json": "{ … }" }, name: "train" }],
      next: [{ why: "take the offline edits in", request: { op: "project.history.merge", from: "offline/person-ana/train" } }],
    },
    {
      name: "project.history.tag",
      effect: "reversible",
      summary: "A name for a commit",
      params: [{ name: "name", type: "string", doc: "letters, digits, - _ . /" }, at],
      result: "json",
      cost: "instant",
      undo: "none is needed: a tag is a name for a commit; it changes no source",
      examples: [{ op: "project.history.tag", name: "v1" }],
    },
  ],
});
