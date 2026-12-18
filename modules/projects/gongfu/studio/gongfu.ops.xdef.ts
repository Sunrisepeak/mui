// gongfu's operations (convergence plan §10.3): what an Agent does with
// fighters — gongfu.studio's subject `gongfu` behind the tool kernel's entries
// (`gongfu-studio fighter.check showcase/fighting/fighters`, `gongfu-studio mcp`;
// records out, exit 0 done / 1 failed / 2 arguments that make no request).
// ops-gen makes the table the command serves them by (src/catalog), the
// listing (gongfu.ops.json, for MCP) and the reference (gongfu.ops.md); effects
// are openas's. The
// fighters themselves are data (`<name>.fighter.gongfu.toml`, its look and
// moves) written with any editor; a match is played through a host's stage
// (the fighting showcase's `press`, `turn` and `inputs` actions).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "gongfu",
  module: "gongfu.studio",
  namespace: "gongfu::studio::ops",
  doc: "Make and check fighters: hurtboxes baked from the animation, contact sheets, stage pictures, art cut from sheets, the roster's balance. Each operation is `gongfu-studio <verb> …` (`fighter.bake` is `gongfu-studio bake`, `roster.versus` is `gongfu-studio versus`): JSON on standard output, exit 0 done, 1 failed with its problems, 2 a wrong command.",
  generated: "src/catalog",
  operations: [
    {
      name: "fighter.check",
      effect: "read",
      summary: "Whether each fighter's baked hurtboxes are what its look and moves make now (stale ones name the command that fixes them)",
      params: [{ name: "dir", type: "path", doc: "a directory of fighters" }],
      result: "json",
      cost: "bounded",
    },
    {
      name: "fighter.bake",
      effect: "reversible",
      summary: "Bake each fighter's hurtboxes from its look's animation into <name>.boxes.gongfu.toml",
      params: [{ name: "dir", type: "path", doc: "a directory of fighters" }],
      result: "json",
      cost: "bounded",
      undo: "the files are derived: restore the previous ones from version control (or bake again from the sources)",
    },
    {
      name: "fighter.embed",
      effect: "reversible",
      summary: "Write the fighters as a module partition for a program; refused while a bake is stale",
      params: [
        { name: "dir", type: "path" },
        { name: "module", type: "string", doc: "the program's module" },
        { name: "namespace", type: "string" },
        { name: "out", type: "path", doc: "the .cppm written" },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete or restore the written file",
    },
    {
      name: "fighter.sheet",
      effect: "reversible",
      summary: "A contact sheet of a fighter's clips with their boxes, frame by frame, as PNG",
      params: [
        { name: "dir", type: "path" },
        { name: "name", type: "string", doc: "the fighter" },
        { name: "out", type: "path", doc: "the PNG written" },
        { name: "clips", type: "string", doc: "clips by name, a,b", optional: true },
        { name: "frames", type: "string", doc: "frames, 0,12", optional: true },
        { name: "cell", type: "number", doc: "a frame's size in pixels", optional: true },
        { name: "columns", type: "integer", optional: true },
        { name: "boxes", type: "bool", doc: "draw the boxes (default true)", optional: true },
        { name: "palette", type: "integer", doc: "the fighter's colour variant", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the written picture",
    },
    {
      name: "stage.picture",
      effect: "reversible",
      summary: "A stage as a frame of the game: its layers, two fighters for scale, the camera framing them as the game does",
      params: [
        { name: "dir", type: "path", doc: "the stages' directory" },
        { name: "name", type: "string", doc: "<name>.stage.gongfu.toml" },
        { name: "out", type: "path" },
        { name: "fighters", type: "path", doc: "a fighters' directory", optional: true },
        { name: "who", type: "string", doc: "two fighters from it: a,b", optional: true },
        { name: "at", type: "number", optional: true },
        { name: "apart", type: "number", doc: "units between the fighters", optional: true },
        { name: "frame", type: "integer", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the written picture",
    },
    {
      name: "art.cut",
      effect: "reversible",
      summary: "Cut a sheet of drawn parts on a flat background into pieces: each keyed out and written as a PNG, listed with its region",
      params: [
        { name: "sheet", type: "path", doc: "the sheet PNG" },
        { name: "out", type: "path", doc: "the directory written" },
        { name: "key", type: "string", doc: "the background, r,g,b", optional: true },
        { name: "gap", type: "integer", optional: true },
        { name: "min", type: "integer", doc: "the smallest piece's area", optional: true },
        { name: "alpha", type: "integer", optional: true },
        { name: "scale", type: "number", optional: true },
        { name: "webp", type: "number", doc: "the atlas as lossy WebP at this quality (else PNG)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the written pieces",
    },
    {
      name: "art.picture",
      effect: "reversible",
      summary: "A picture made ready for a look: keyed out, trimmed to what it shows, scaled to a width, written as PNG or WebP",
      params: [
        { name: "file", type: "path" },
        { name: "out", type: "path" },
        { name: "key", type: "string", optional: true },
        { name: "trim", type: "bool", optional: true },
        { name: "width", type: "integer", optional: true },
        { name: "quality", type: "number", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the written picture",
    },
    {
      name: "roster.versus",
      effect: "read",
      summary: "Bots play every pair of the directory's fighters, sides swapped: wins, damage, supers and round length per pair; each fighter's win rate and where its damage comes from",
      params: [
        { name: "dir", type: "path" },
        { name: "rounds", type: "integer", doc: "per pair (200)", optional: true },
        { name: "seed", type: "integer", optional: true },
        { name: "system", type: "path", doc: "a system file other than the default", optional: true },
      ],
      result: "json",
      cost: "heavy",
    },
  ],
  tasks: [
    {
      name: "keep-the-bakes-current",
      summary: "Whether the baked hurtboxes are current, then bake them again",
      doc: "A fighter is data: `<name>.fighter.gongfu.toml` (its moves, frame data, boxes), its look (`.look.gongfu.toml`: the drawn parts, bones and clips) and its pictures beside them; a problem is reported with the move and the field, at line and column, so an existing fighter is read before one is written. `fighter.check` says whether the baked hurtboxes are current; a stale one names the command that fixes it. The fighter's files (moves, look) are edited with any editor, then `fighter.bake` the directory: the hurtboxes follow the animation, so a limb reaching out past the stance gets its box. A `.boxes.gongfu.toml` is never edited by hand. `fighter.check` reports every fighter `current` when done, and a program's build (`gongfu.rules` runs `fighter.embed`) refuses stale boxes.",
      steps: [
        { op: "fighter.check", dir: "showcase/fighting/fighters" },
        { op: "fighter.bake", dir: "showcase/fighting/fighters" },
      ],
    },
    {
      name: "look-at-what-you-changed",
      summary: "Look at a fighter's clips with their boxes, then at a stage with two fighters for scale",
      doc: "`fighter.sheet` draws every clip with its boxes, frame by frame: the active frames' boxes are where the limb is, not on the first frame. `stage.picture` shows a stage with two fighters for scale.",
      steps: [
        { op: "fighter.sheet", dir: "showcase/fighting/fighters", name: "kata", out: "kata-sheet.png" },
        { op: "stage.picture", dir: "showcase/fighting/stages", name: "gate", fighters: "showcase/fighting/fighters", who: "kata,ke", out: "gate.png" },
      ],
    },
    {
      name: "check-the-balance",
      summary: "Let bots play every pair and read each fighter's win rate and where its damage comes from",
      doc: "`roster.versus` has bots play every pair of the directory's fighters, sides swapped: read each fighter's win rate and where its damage comes from. A balance claim cites the report (its rounds and seed), never one game. Playing a match is a host's: the fighting showcase's stage (`press`, `turn`, `inputs`, its catalog of actions in its contract), and a match replays: the stage's `inputs` (both pads, frame by frame, and the checksum) played again give the same checksum. The rules of play (fixed-point simulation, rollback) are gongfu's library API.",
      steps: [
        { op: "roster.versus", dir: "showcase/fighting/fighters", rounds: 50, seed: 1 },
      ],
    },
  ],
});
