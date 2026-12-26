// The component breakout's operations for agents (convergence plan §10.3,
// §8.4): its field's actions, and the tiers an agent player is held to. The
// field's contract (contract/field.contract.xdef.ts) defines the actions;
// this catalog says what each costs, how it is undone and which tier uses it.
// ops-gen writes the listing (media/ops/breakout.ops.json) and its reference.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "breakout",
  doc: "Play the component breakout as an agent: at the human tier as a person plays, or assisted with the field's direct actions. The application must allow agent players: the field's `agent_player` is `human` or `assist` (`off` refuses `field.observe` and `field.play`), the person can turn it off, and every call is admitted by the host's access (meng.agent.control). The field's `hash` (its semantic value) is the simulation's checksum: the same actions at the same steps give the same bytes, so a game replays. The headless tests are `tests/agent_player_test.cpp`: an external agent through the protocol finishes a game at the human tier, twice to the same checksum; the tiers' differences; off refuses.",
  generated: "media/ops",
  operations: [
    {
      name: "field.observe",
      effect: "read",
      summary: "What an agent player is shown at its tier: the step, the paddle, the balls, score, lives and bricks; assist also the rules and the hidden bricks",
      result: "json",
    },
    {
      name: "field.play",
      effect: "reversible",
      summary: "A person's actions: the arrows held, Space, Z — taking effect the tier's reaction after the step it saw",
      params: [
        { name: "seen", type: "integer", doc: "the step it decided on (observe's step)" },
        { name: "axis", type: "number", doc: "−1 … 1: the arrows held (0 neither)" },
        { name: "launch", type: "bool", doc: "Space held" },
        { name: "look", type: "bool", doc: "Z held: the whole of a tall room" },
      ],
      result: "json",
      cost: "frame",
      undo: "play again: actions hold only until the next",
    },
    {
      name: "field.intend",
      effect: "reversible",
      summary: "The intent the next play carries, never played: where it means the paddle to be and why — kept in the record, drawn with agent_overlay",
      params: [
        { name: "target", type: "number", doc: "0 … 1 (below 0: nowhere in particular)" },
        { name: "note", type: "string", doc: "why, 80 characters" },
      ],
      result: "json",
      undo: "another field.intend",
    },
    {
      name: "field.move_to",
      effect: "reversible",
      summary: "Moves the paddle toward x (0 … 1) at once, as a pointer does",
      params: [{ name: "x", type: "number" }],
      cost: "frame",
      undo: "field.release gives the paddle back",
    },
    {
      name: "field.aim",
      effect: "reversible",
      summary: "Holds the launch's aim until the launch",
      params: [{ name: "across", type: "number", doc: "−1.2 … 1.2 per up" }],
      undo: "the aim sweeps again after the launch",
    },
    {
      name: "field.launch",
      effect: "reversible",
      summary: "Sends the ball on the paddle up, along the aim",
      undo: "field.rewind (100 sparks) takes it back",
    },
    {
      name: "field.rewind",
      effect: "reversible",
      summary: "Back that many frames for 100 sparks; playing on from there is a new branch",
      params: [{ name: "frames", type: "integer", doc: "at most 240 (2 s)" }],
      cost: "bounded",
      undo: "none: the sparks are spent (the branch it left is gone)",
    },
    { name: "field.next", effect: "reversible", summary: "On from a room over", undo: "field.restart plays the room again" },
  ],
  tiers: [
    {
      name: "human",
      doc: "As a person plays: what is drawn, a tenth of a second to react, ten actions a second",
      view: "drawn",
      reaction_ms: 100,
      actions_per_second: 10,
      operations: ["field.observe", "field.intend", "field.play", "field.next"],
    },
    {
      name: "assist",
      doc: "Privileged: everything shown, no delay, no limit, the field's direct actions",
      view: "full",
      reaction_ms: 0,
      actions_per_second: 0,
      operations: ["field.observe", "field.intend", "field.play", "field.move_to", "field.aim", "field.launch", "field.rewind", "field.next"],
    },
  ],
  tasks: [
    {
      name: "look-at-the-room",
      summary: "Read what a player is shown: the step, the paddle, the balls, score, lives and bricks",
      doc: "Know the tier first. `human` is a person's: the player is shown what is drawn, its actions take effect a tenth of a second after the step it saw, ten a second at most. `assist` is privileged and says so in the record. `field.observe` (a read) gives the step, the paddle, the balls (where, how fast, whether one waits on the paddle), score, lives, bricks left, and whether the room is over. Look often, as it is a read.",
      steps: [
        { op: "field.observe" },
      ],
    },
    {
      name: "play-a-moment",
      summary: "Hold the arrows from the step just seen, and read the room again",
      doc: "`field.play` takes `seen`, the step observed, and what is held: `axis` (−1 … 1, the arrows), `launch` (Space), `look` (Z). The answer says the step it takes effect, and it holds until the next `field.play`. Act at most at the tier's rate: a refusal says why (off, too often, or a step not yet played). What the tier showed is what was decided on, so keep `field.observe`'s step with each play.",
      steps: [
        { op: "field.observe" },
        { op: "field.play", seen: { $last: "/step" }, axis: 1, launch: false, look: false },
        { op: "field.observe" },
      ],
    },
    {
      name: "say-why-before-acting",
      summary: "Tell the review where the paddle is meant to be and why",
      doc: "Say why before acting: `field.intend` is never played; it goes into the record and is drawn over the play when `agent_overlay` is on, so a reviewer sees what the player saw, what it meant and what it did. For review, `record` exports the plays with their intent and `replay` plays a record alone from the room's start; with `agent_overlay` its frames show the intent exactly as the live play did (the same pixels at the same step).",
      steps: [
        { op: "field.intend", target: 0.5, note: "centre under the ball" },
      ],
    },
    {
      name: "go-on-to-the-next-room",
      summary: "Move on when the room is over",
      doc: "When the room is over, `field.next` goes on to the next. Every room is tried at once by `widget-breakout-playtest [--rooms 1,2,3,4,5] [--players 4] [--minutes 2] [--out DIR]`: it plays every room headless at a person's tier (the field's `human` tier, through the protocol), once per player of four skills (how often it looks, how far its aim is off: seeded), and writes `playtest.xdef.json`: per room how often it was cleared, the median time, lives lost, the longest stretch with nothing scored, where the paddle missed (fifths of the width); each problem (out of lives, out of time, quiet over 30 s) with its record, replayed to the same bytes before it is reported. It runs far faster than real time, so a whole run of the five rooms takes seconds. Read it as a designer: a room nobody clears, or misses piling up in one fifth, is a place to look, and the record (`replay`) shows it happen.",
      steps: [
        { op: "field.next" },
      ],
    },
  ],
});
