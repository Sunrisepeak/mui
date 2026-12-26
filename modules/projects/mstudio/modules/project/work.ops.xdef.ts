// The work's record as a designed subject of the workbench (D-442): a project's recorded sessions read as they are —
// who did what, when and why —, a first cut of one, how one act of it is shown, and its film. Records are read only;
// reading runs nothing. A cut is made from the record alone, at once; a film is made by another process of the command
// (`mstudio serve`), which the program that opens the workbench gives. ops-gen makes the catalog (src/works/catalog.cppm), the listing
// (work.ops.json) and the reference (work.ops.md); effects are openas's.
import { defineOps } from "mlibs/define";

const record = { name: "record", type: "string", doc: "a record or a list, by its name (`work.list`): the session's own file without `.requests.jsonl`, a list's without `.requests.xdef.ts`" };
const cut = { name: "cut", type: "string", doc: "a cut's name: `<name>.timeline.xdef.json` in the project, without the ending (`work.cut` answers it)" };

export default defineOps({
  product: "work",
  module: "mstudio.project.works",
  namespace: "mstudio::work::ops",
  doc: "The work done in this project, on record: each session (a record) and each list of requests written by hand, its participants and their acts in order, each act `#<number>` as a film numbers it. Read it with `tree` (record → participant → act), `props` (what, where, the value before and after, why, how it ended) and `time`; none of it runs anything. work.cut makes a first cut of a record at once, from the record alone, a timeline the timeline editor opens; work.act changes how one act of it is shown, or leaves it out; work.film makes its film, a job (work.job, work.cancel).",
  generated: "src/works",
  operations: [
    {
      name: "work.list",
      effect: "read",
      summary: "The records and lists of the project, the latest first: each one's name, when it began, how long it was, how many acts and whose",
      params: [],
      result: "json",
      cost: "bounded",
      examples: [{ op: "work.list" }],
      keywords: "sessions history yesterday recorded log who did what",
    },
    {
      name: "work.since",
      effect: "read",
      summary: "What others changed since a participant's last act in a session: how many changes, each one's second, who made it and what was asked (another program's write is one too)",
      params: [
        { name: "participant", type: "string", doc: "who is catching up, as openas writes one short (`agent:ada`, `person:you`); one who did nothing there has missed all of it" },
        { name: "record", type: "string", doc: "the session (the latest record)", optional: true },
        { name: "from", type: "number", doc: "what changed after this second of it (when they left), instead of after their last act", optional: true },
      ],
      result: "json",
      cost: "bounded",
      examples: [{ op: "work.since", participant: "person:you" }],
      next: [{ why: "see what happened meanwhile as a film: a cut of the stretch", request: { op: "work.cut", record: { $last: "/record" }, name: "meanwhile", from: { $last: "/since" } } }],
      keywords: "catch up missed meanwhile changes while away",
    },
    {
      name: "work.cut",
      effect: "reversible",
      summary: "The first cut of a record, a timeline to go on from (`<name>.timeline.xdef.json` in the project), made at once from the record alone (its times, kinds and places' names): each act long enough to be seen and its intent read, the stretches where nothing happened pressed. Its camera track has nothing on it: the camera follows what is done, worked out as it is played",
      params: [
        record,
        { name: "name", type: "string", doc: "the cut's name (the record's): letters, digits, `-` and `_`. `.catch-up` is the stretch looked at and thrown away: no part of the history or of the record, made again over what is there, taken away when the project is opened", optional: true },
        { name: "rules", type: "string", doc: "how it is directed, a `<name>.direction.xdef.ts` of the project (direction@1)", optional: true },
        { name: "from", type: "number", doc: "only a stretch of the record: from this second of it", optional: true },
        { name: "to", type: "number", doc: "… and to this one", optional: true },
        { name: "within", type: "number", doc: "the film at most this long, in seconds: where it would be longer, all of it goes faster", optional: true },
        { name: "pace", type: "string", doc: "how fast it goes, the record itself unchanged: `real` (as made, the thinking with it), `shown` (as the window showed it; what nobody measured, as made) or `even` (every shot as long as the next, nothing between); none: as the director paces it", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: the cut taken away",
      examples: [{ op: "work.cut", record: "2026-12-23T06-05-00Z" }],
      keywords: "video edit timeline first cut director shots",
    },
    {
      name: "work.act",
      effect: "reversible",
      summary: "How one act of a cut's record is shown, or that it is not: an entry `#<number>` in a table of acts beside the cut (`<cut>.acts.xdef.json`, acts@1) and, on its track `acts`, a clip that holds the table. With `hidden` it is not shown; else what is given (`hand`, `pieces`, `reversed`, `sound`) is how it moves; with nothing given, as it was before this entry. One change, one undo",
      params: [
        cut,
        { name: "act", type: "integer", doc: "the act's number, from 1 (`#41` in `tree` is 41)" },
        { name: "hidden", type: "bool", doc: "not shown", optional: true },
        { name: "hand", type: "string", doc: "what the pointer does there: press, drag, carry, none, or a cue's name", optional: true },
        { name: "pieces", type: "json", doc: "what is drawn: up to 8 of {draw, play, amount, text, at, lasts, stays, color, width}", optional: true },
        { name: "reversed", type: "bool", doc: "played backwards", optional: true },
        { name: "sound", type: "string", doc: "a cue's sound", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "the answer's `undo`: the cut and its table as they were",
      examples: [{ op: "work.act", cut: "2026-12-23T06-05-00Z", act: 12, hidden: true }],
      keywords: "hide leave out motion effect style emphasise",
    },
    {
      name: "work.film",
      effect: "irreversible",
      summary: "A cut made into a film by another process (a WebM with the cut's sound when `out` ends in `.webm`, else an animated WebP): a job, answered at once with its number; work.job says how it goes, work.cancel ends it and leaves no file",
      params: [
        cut,
        { name: "out", type: "string", doc: "the film's file, in the project (out/<cut>.webp)", optional: true },
        { name: "fps", type: "integer", doc: "frames a second (10; a WebM 60)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "none: delete the film",
      examples: [{ op: "work.film", cut: "2026-12-23T06-05-00Z" }],
      next: [{ why: "see how it goes", request: { op: "work.job" } }],
      keywords: "video render export movie webm webp",
    },
    {
      name: "work.job",
      effect: "read",
      summary: "The films being made, or one of them: its number, cut, file, state (running, done, failed, cancelled), how long it has run, and why it failed or what it wrote",
      params: [{ name: "job", type: "integer", doc: "the job's number (all of them when absent)", optional: true }],
      result: "json",
      cost: "instant",
      examples: [{ op: "work.job" }],
      keywords: "progress status render",
    },
    {
      name: "work.cancel",
      effect: "reversible",
      summary: "A film being made ended: its process ends, and it leaves no file",
      params: [{ name: "job", type: "integer", doc: "the job's number (work.job)" }],
      result: "json",
      cost: "instant",
      undo: "work.film again",
      examples: [{ op: "work.cancel", job: 1 }],
      keywords: "stop abort",
    },
    {
      name: "work.restore",
      effect: "reversible",
      summary: "Files of a cut as they were: what an `undo` of work.cut or work.act asks. Refused when a file is no longer what that change left",
      params: [{ name: "files", type: "json", doc: "[{file, text (null: taken away), left (the hash the change left)}]" }],
      result: "json",
      cost: "instant",
      undo: "the answer's `undo`: the change made again",
      examples: [{ op: "work.restore", files: [] }],
      keywords: "undo revert",
    },
  ],
  tasks: [
    {
      name: "catch-up",
      summary: "What others did since you last acted: how many changes, whose and when; then that stretch alone as a cut to watch",
      doc: "work.since answers the session, your last second of it (or the `from` given) and the changes after it. The cut of that stretch is a timeline like any other: the timeline editor draws its picture, work.act changes how an act of it is shown, work.film makes its film.",
      steps: [
        { op: "work.list" },
        { op: "work.since", participant: "person:you" },
        { op: "work.cut", record: { $last: "/record" }, name: "meanwhile", from: { $last: "/since" }, within: 20 },
      ],
    },
    {
      name: "film-a-session",
      summary: "A session on record made into a film: a first cut, one act of it hidden, the film made while you go on",
      doc: "A cut is made from the record alone, at once. The film is a job: work.job says how it goes, work.cancel ends it and leaves no file. `undo` takes the last change of the cut back.",
      steps: [
        { op: "work.list" },
        { op: "work.cut", record: { $last: "/records/0/name" }, name: "session" },
        { op: "work.act", cut: "session", act: 1, hidden: true },
        { op: "work.film", cut: "session" },
        { op: "work.job" },
      ],
    },
  ],
});
