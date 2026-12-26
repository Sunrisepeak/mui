// The kernel's review requests (D-482..D-484): a person marks a held picture of any design, hands the marks over, and
// agents take them. They are the session's own requests, not a subject's: `describe` and `find` read this catalog as the
// subject `review`. ops-gen makes the table (src/review/catalog.cppm) and the listings. Effects are openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "review",
  module: "meng.agent",
  namespace: "meng::agent::review::catalog",
  doc: "A review: a round of marks on one held version of a design, then agents do them. While it is made it holds nothing and agents are told only that it is under way. A mark is an annotation: `annotate` {subject, at, text} with `asks` (change, question, keep), `box` [x, y, width, height] as fractions of the node's box, `ink` (lines x, y, x, y, … in the same fractions), `pictures` (files' names), `with` (other nodes), `puts` {property: value} (the change itself, as the reviewer would have it: put in as it is, or say why not), `seen` {size, scale, source, values, picture}; `remove` takes a draft out. Handed over, `reviews` lists every mark with what happened to its place since that version (`since`). A kept place is held from then until its reviewer resolves the mark; a taken one is its taker's until done. `mark` on any write records its batch on the mark.",
  generated: "src/review",
  operations: [
    {
      name: "review.begin", effect: "reversible", summary: "Begin a review of the picture as it is now, or take up one left; then `annotate` puts marks on it", result: "json",
      params: [
        { name: "version", type: "json", doc: "what the window calls the version it holds; a number is the change book's place; none: now", optional: true },
        { name: "time", type: "number", doc: "the moment held, of what has time", optional: true },
      ],
      undo: "review.leave",
      examples: [{ op: "review.begin" }],
    },
    {
      name: "review.submit", effect: "reversible", summary: "Hand every mark over at once, with overall words; each names who last changed its place", result: "json",
      params: [{ name: "words", type: "string", doc: "what is said of the whole", optional: true }],
      undo: "resolve each mark (a person's)",
      examples: [{ op: "review.submit", words: "the bar first" }],
    },
    {
      name: "review.leave", effect: "reversible", summary: "Leave the review without handing it over: its drafts are kept", result: "json",
      undo: "review.begin",
      examples: [{ op: "review.leave" }],
    },
    {
      name: "review.take", effect: "reversible", summary: "Take a mark to do: its place is yours until you say done; answers the mark whole, with what changed there since", result: "json",
      params: [{ name: "mark", type: "integer", doc: "the mark's id, as `reviews` lists them" }],
      undo: "review.done, or a person resolves it",
      examples: [{ op: "review.take", mark: 7 }],
    },
    {
      name: "review.done", effect: "reversible", summary: "Say a mark you took is done; to ask its reviewer instead, `annotate` {id, text, ask: true}", result: "json",
      params: [
        { name: "mark", type: "integer", doc: "the mark's id" },
        { name: "text", type: "string", doc: "what was done, to its reviewer", optional: true },
      ],
      undo: "a person opens it again (`resolve` {id, open: true})",
      examples: [{ op: "review.done", mark: 7, text: "the width no longer follows the picture" }],
    },
  ],
  tasks: [
    {
      name: "mark-and-hand-over",
      summary: "Hold the picture, mark what to change or keep, and hand the marks to the agents",
      doc: "review.begin; then `annotate` once for each mark (subject, at, text, asks); review.submit hands them over. Agents go on working meanwhile.",
      steps: [{ op: "review.begin" }, { op: "review.submit", words: "see the marks" }],
    },
    {
      name: "do-a-mark",
      summary: "Take a mark of a review handed over, change the design for it, and say it is done",
      doc: "`reviews` lists the marks (or ui.wait {review: true} waits for them). review.take one; make its changes, each with `mark`: its id; review.done.",
      steps: [{ op: "review.take", mark: 7 }, { op: "review.done", mark: 7 }],
    },
  ],
});
