// The assets' operations (the design 2026-12-20 §15, the plan's R1–R2): the subject `asset` of a project — each asset a
// description (`asset@1`, a text the history commits) naming a block of content by its hash, the block kept once in
// the content-addressed store beside the history. An import is an operation: replayed with the same file and the same
// settings, it gives the same block and the same description; its origin and licence go with it. ops-gen makes the
// table (src/catalog/catalog.cppm) and the listings (asset.ops.json, asset.ops.md). Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "asset",
  module: "mstudio.assets",
  namespace: "mstudio::assets::catalog",
  doc: "A project's assets: images, fonts, drawings, animations and scenes imported into their working form (PNG, OpenType, SVG, Lottie, glTF), each described by `asset@1` — its identity, its content's hash, where it came from, its licence and author, whether a person has looked at it — with the content kept once, by its hash, beside the history.",
  generated: "src/catalog",
  operations: [
    { name: "asset.list", effect: "read", summary: "The project's assets: each one's id, kind, content hash, licence and whether a person has reviewed it", result: "json" },
    {
      name: "asset.get", effect: "read", summary: "An asset's description (`asset@1`): its identity, content, origin, licence, rights and review", result: "json",
      params: [{ name: "id", type: "string" }], examples: [{ op: "asset.get", id: "logo" }],
    },
    {
      name: "asset.import", effect: "reversible", summary: "Import a file as an asset in its working form — an image as PNG, a font as OpenType, an SVG drawing, a Lottie animation, a glTF scene, a sound (WAV) with its tempo, beats and onsets, a film (WebM) — its origin and licence recorded, what the format's owner did not take listed in its facts; the same file with the same settings gives the same asset",
      result: "json", cost: "bounded",
      params: [
        { name: "file", type: "path", doc: "the file: PNG, WebP or JPEG for an image; OpenType (.otf, .ttf) for a font; SVG for a drawing; Lottie (.json) for an animation; glTF (.glb, or a .gltf holding its buffers) for a scene; WAV for a sound; WebM (VP9) for a film, in Meng Studio's program" },
        { name: "license", type: "string", doc: "its licence, an SPDX identifier (CC0-1.0, OFL-1.1, LicenseRef-…)" },
        { name: "id", type: "string", doc: "its id: letters, digits, '-' and '_' (none: the file's name without its extension)", optional: true },
        { name: "author", type: "string", doc: "who made it", optional: true },
        { name: "settings", type: "json", doc: "the importer's settings, kept with the origin (none: {})", optional: true },
        { name: "generated", type: "json", doc: "a generator's output: {model, prompt, seed, request} — kept as its origin, with the agent that asked; it waits for a person's review", optional: true },
      ],
      undo: "asset.remove of the answer's `id`",
      examples: [{ op: "asset.import", file: "art/logo.png", license: "CC0-1.0", author: "the studio" }],
    },
    {
      name: "asset.settings", effect: "reversible", summary: "Change an imported asset's settings: it is imported again from the file it came from, kept beside the store, and its working form and facts follow",
      result: "json", cost: "bounded",
      params: [
        { name: "id", type: "string" },
        { name: "settings", type: "json", doc: "an image's `max_side` (its longer side at most, halved until within); `platforms`: each platform's (desktop, web, mobile) `max_side` and `format` (png, webp) for an image" },
      ],
      undo: "the answer's `undo`: the settings before", examples: [{ op: "asset.settings", id: "logo", settings: { max_side: 1024, platforms: { mobile: { max_side: 256 } } } }],
    },
    {
      name: "asset.derive", effect: "read", summary: "An asset made into a platform's form (desktop, web, mobile): a product outside the history, made once for the same block, platform, settings and deriver and found again after; an image is WebP on the Web, at the size its settings say",
      result: "json", cost: "bounded",
      params: [{ name: "id", type: "string" }, { name: "platform", type: "string", values: ["desktop", "web", "mobile"] }],
      examples: [{ op: "asset.derive", id: "logo", platform: "web" }],
    },
    {
      name: "asset.set", effect: "reversible", summary: "Set what a person says of an asset: its licence, author, rights or label", result: "json", cost: "instant",
      params: [
        { name: "id", type: "string" },
        { name: "property", type: "string", values: ["license", "author", "rights", "label"] },
        { name: "value", type: "string" },
      ],
      undo: "the answer's `undo`", examples: [{ op: "asset.set", id: "logo", property: "author", value: "the studio" }],
    },
    {
      name: "asset.review", effect: "reversible", summary: "Mark an asset reviewed (an agent's or a generator's work looked at), or not: a person's to say, an agent's request is refused", result: "json", cost: "instant",
      params: [{ name: "id", type: "string" }, { name: "reviewed", type: "bool", optional: true }],
      undo: "the answer's `undo`", examples: [{ op: "asset.review", id: "logo" }],
    },
    {
      name: "asset.remove", effect: "reversible", summary: "Take an asset's description out of the project; its content stays in the store", result: "json", cost: "instant",
      params: [{ name: "id", type: "string" }], undo: "asset.put of the description it answers", examples: [{ op: "asset.remove", id: "logo" }],
    },
    {
      name: "asset.put", effect: "reversible", summary: "Put a description (`asset@1`) in the project whose content is in the store: what asset.remove takes back", result: "json", cost: "instant",
      params: [{ name: "description", type: "json", doc: "{\"$format\":\"asset@1\",\"asset\":{…}}, as asset.get answers it" }],
      undo: "asset.remove of its id",
    },
    {
      name: "asset.references", effect: "read", summary: "Where an asset is referred to: the project's texts that name its id", result: "json", cost: "bounded",
      params: [{ name: "id", type: "string" }], examples: [{ op: "asset.references", id: "logo" }],
    },
    {
      name: "asset.history", effect: "read", summary: "The assets' history: the branch worked on, every branch and tag at its commit, a branch's commits newest first, and whether the descriptions have changes not committed",
      params: [
        { name: "branch", type: "string", doc: "whose commits (the one worked on when absent)", optional: true },
        { name: "limit", type: "integer", doc: "at most this many (50)", optional: true },
      ],
      result: "json", cost: "bounded", examples: [{ op: "asset.history" }],
    },
    {
      name: "asset.history.commit", effect: "reversible", summary: "Keeps the descriptions as they are as a commit on the branch worked on (under .studio/history in the project); their blocks are the store's",
      params: [{ name: "message", type: "string", doc: "what this state of the assets is" }],
      result: "json", cost: "bounded", undo: "none: a commit adds to the history; it changes no description", examples: [{ op: "asset.history.commit", message: "the logo" }],
    },
    {
      name: "asset.history.branch", effect: "reversible", summary: "A new branch at a commit (the one worked on when absent)",
      params: [
        { name: "name", type: "string", doc: "letters, digits, - _ . /" },
        { name: "at", type: "string", doc: "a branch, a tag, a commit", optional: true },
      ],
      result: "json", cost: "instant", undo: "none: a branch is a name for a commit; it changes no description", examples: [{ op: "asset.history.branch", name: "helper/try" }],
    },
    {
      name: "asset.history.switch", effect: "reversible", summary: "Works on another branch — or shows any commit — its descriptions put in; refused when a block they name is no longer in the store (not retained), or with changes not committed unless `force` drops them",
      params: [
        { name: "to", type: "string", doc: "a branch, a tag or a commit" },
        { name: "force", type: "bool", doc: "drop changes not committed", optional: true },
        { name: "at", type: "string", doc: "with a branch: the commit to put it at (what the undo of a merge asks)", optional: true },
        { name: "texts", type: "json", doc: "changes not committed to have there besides, path → text (what an undo puts back)", optional: true },
        { name: "expects", type: "json", doc: "path → the hash its text has now, as an answer gave it; refused as a conflict where one is another by now", optional: true },
      ],
      result: "json", cost: "bounded", undo: "asset.history.switch back", examples: [{ op: "asset.history.switch", to: "main" }],
    },
    {
      name: "asset.history.diff", effect: "read", summary: "The descriptions that differ between two commits, or between a commit and the project as it is, by lines",
      params: [
        { name: "from", type: "string", doc: "a commit (the branch's last when absent)", optional: true },
        { name: "to", type: "string", doc: "a commit (none: the project as it is)", optional: true },
      ],
      result: "json", cost: "bounded", examples: [{ op: "asset.history.diff" }],
    },
    {
      name: "asset.history.tag", effect: "reversible", summary: "A name for a commit that is never moved; a tagged commit is always retained",
      params: [
        { name: "name", type: "string", doc: "letters, digits, - _ . /" },
        { name: "at", type: "string", doc: "a branch, a tag, a commit", optional: true },
      ],
      result: "json", cost: "instant", undo: "none: a tag names a commit; it changes no description", examples: [{ op: "asset.history.tag", name: "first" }],
    },
    {
      name: "asset.history.retention", effect: "reversible", summary: "Which branches the history keeps and for how long (`retention@1`, the workspace's data): each rule's branches — a name, or a prefix ending in `*` — keep the commits they reach, or those of its last `days`; each tag's commit and the last commit of the branch worked on and of each kept branch are always kept; no rule set keeps everything",
      params: [{ name: "keep", type: "json", doc: "the rules, in order, the first a branch matches its own: [{\"branches\":\"main\"},{\"branches\":\"*\",\"days\":30}] (none: read it)", optional: true }],
      result: "json", cost: "bounded", undo: "asset.history.retention with the `keep` it answered before",
      examples: [{ op: "asset.history.retention" }, { op: "asset.history.retention", keep: [{ branches: "main" }, { branches: "*", days: 30 }] }],
    },
    {
      name: "asset.collect", effect: "irreversible", summary: "Take out of the store the blocks no retained history names — neither the descriptions now nor any commit the retention keeps — and record the collection (`.studio/collected.jsonl`); a dry run lists them and takes nothing",
      params: [{ name: "dry_run", type: "bool", doc: "list what would be taken, take nothing", optional: true }],
      result: "json", cost: "bounded", undo: "none: a block taken is gone — a dry run first says which; an asset of a commit no longer retained is imported again",
      examples: [{ op: "asset.collect", dry_run: true }],
    },
  ],
  tasks: [
    {
      name: "import-an-image",
      summary: "Import an image with its licence, read its description back, and see that it is not reviewed yet",
      doc: "An import answers the description and `undo`. The same file with the same settings gives the same content hash and the same description, wherever it is imported.",
      steps: [
        { op: "asset.import", file: "art/logo.png", license: "CC0-1.0" },
        { op: "asset.get", id: "logo" },
        { op: "asset.list" },
      ],
    },
    {
      name: "keep-and-collect",
      summary: "Say which branches the assets' history keeps, see what a collection would take, then take it",
      doc: "asset.history.retention with `keep` sets the policy (the commits it retains are counted); asset.collect with `dry_run` lists the blocks no retained history names and their bytes; without it they are taken out and the collection recorded. Every retained commit still switches in, its blocks byte for byte.",
      steps: [
        { op: "asset.history.retention", keep: [{ branches: "main" }, { branches: "*", days: 30 }] },
        { op: "asset.collect", dry_run: true },
        { op: "asset.collect" },
      ],
    },
  ],
});
