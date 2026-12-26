// A game's operations as a subject of the agent kernel (D-162, D-173): what an
// Agent does with a game running on its own through meng.runtime — see what
// a player is shown, play as a person plays, step and seek the game's time,
// ask what would be. ops-gen makes the runtime's table
// (src/catalog.cppm) and the listings (src/world.ops.json, world.ops.md);
// effects are openas's, admission is meng.agent.control's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "world",
  module: "meng.runtime",
  namespace: "meng::runtime",
  generated: "src",
  doc: "Observe a game running on its own, play it as a person does, step and seek its time, and ask what would be. A game's endpoint is listed by name with the interface `meng.world@0.1`; ask `subjects` first: the subject `world` says what it can do (observation, control, time, preview) and what it cannot yet (causes, history). What the game draws is its renderer's (mrender) and, in a window, omui's; why a state is what it is comes with the kernels' records of causes. A game shown in omui is played through the same actions (`meng.ui`, the bridge).",
  operations: [
    {
      name: "world.observe",
      effect: "read",
      summary: "What a player on this tier is shown at this frame, with the frame and the state's hash; from a seat, what its sitter is shown (a person's view, or the senses of the one it drives)",
      params: [{ name: "seat", type: "string", doc: "a seat of the game (`world.state` lists them): its view (the first seat's when none)", optional: true }],
      result: "json",
    },
    {
      name: "world.state",
      effect: "read",
      summary: "The frame, the state's hash, whether the game is over, the frames it can be sought within, its pace (live, lockstep, turns) and its seats with who sits in each",
      result: "json",
    },
    {
      name: "world.act",
      next: [{ why: "play steps on: the action shows from `effective`", request: { op: "world.step" } }, { why: "read what a player is shown now", request: { op: "world.observe" } }],
      effect: "reversible",
      summary: "A player's actions, as a person's: the state shows them from `effective`, no sooner than the tier's reaction after `seen`, and they hold until the next. From a seat its sitter alone acts; naming none, the first seat, while no one else sits in it",
      params: [
        { name: "seat", type: "string", doc: "the seat it acts from, sat in through `sit` (the first seat when none)", optional: true },
        { name: "seen", type: "integer", doc: "the frame they were decided on (the latest played when none is given)", optional: true },
        { name: "buttons", type: "json", doc: "the buttons held, by index: [0] (what each is, where the game says: `controls` in the answer of world.state)", optional: true },
        { name: "axis", type: "json", doc: "up to four axes, each -1 to 1: [1] (what each is, where the game says: `controls` in the answer of world.state)", optional: true },
        { name: "pointer", type: "json", doc: "[x, y], each 0 to 1 of the game's area", space: "plane", optional: true },
      ],
      result: "json",
      undo: "world.seek to the frame before it took effect",
    },
    {
      name: "world.step",
      next: [{ why: "read what a player is shown now", request: { op: "world.observe" } }],
      effect: "reversible",
      summary: "Plays steps; only where the agent steps the game (an owner's clock refuses it). A game at the pace lockstep stops where a seated participant has not acted for the next step, turns where the seat whose turn it is has not: the answer's `waiting` says for whom",
      params: [
        { name: "steps", type: "integer", doc: "how many (1 when none is given)", optional: true },
        { name: "watch", type: "string", doc: "a place in what the player is shown, read as the steps go by: a JSON pointer into the view (\"/score\"; \"\" is the whole view). The answer's `watched` is [{frame, value}]", optional: true },
        { name: "every", type: "integer", doc: "with `watch`: read every this many steps (1 when none is given), and after the last; at most 600 readings", optional: true },
      ],
      keywords: ["trace", "sample", "follow", "changes", "rises", "falls", "during", "while"],
      result: "json",
      cost: "bounded",
      undo: "world.seek to the frame it began at",
    },
    {
      name: "world.seek",
      next: [{ why: "read where the game's time is", request: { op: "world.state" } }],
      examples: [{ frame: 0 }],
      effect: "reversible",
      summary: "Returns to a frame within the history kept; what is played from there is a new branch",
      params: [{ name: "frame", type: "integer", doc: "the frame to return to" }],
      result: "json",
      cost: "bounded",
      undo: "none within the runtime: what came after the frame is another branch's",
    },
    {
      name: "world.branch",
      effect: "read",
      summary: "What would be if given actions were given now: the future's view and hash some steps ahead — the actions taking effect as the tier's reaction allows, as `world.act` would have them; the game itself untouched",
      params: [
        { name: "steps", type: "integer", doc: "how far ahead (1 when none is given)", optional: true },
        { name: "seat", type: "string", doc: "the seat the actions would come from, one the asker sits in (the first seat when none)", optional: true },
        { name: "buttons", type: "json", doc: "held from when the action takes effect, pressed as it does", optional: true },
        { name: "axis", type: "json", optional: true },
        { name: "pointer", type: "json", space: "plane", optional: true },
        { name: "then", type: "json", doc: "what follows: actions each with `after`, the step of the branch it is given at (a press and its release)", optional: true },
        { name: "watch", type: "string", doc: "a place in the future's view, read as its steps go by: a JSON pointer (\"/score\"). The answer's `watched` is [{frame, value}]", optional: true },
        { name: "every", type: "integer", doc: "with `watch`: read every this many steps (1 when none is given), and after the last; at most 600 readings", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "world.inputs",
      next: [{ why: "play it again from the first step and compare", request: { op: "world.replay" } }],
      examples: [{ since: 0 }],
      effect: "read",
      summary: "An episode's record: every seat's actions by the step they took effect at, with who gave each — what an evaluation keeps",
      params: [
        { name: "since", type: "integer", doc: "from this step (0 when none is given)", optional: true },
        { name: "limit", type: "integer", doc: "at most this many (1000 when none is given)", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "world.replay",
      examples: [{}],
      effect: "read",
      summary: "The game played again through each step's recorded input — no one seated, no agent asked — from its first state when its host keeps every step, else from the earliest frame kept, to a frame: its hash, and at the frame it is at, whether it is the same bits",
      params: [{ name: "to", type: "integer", doc: "the frame to play to (where the game is when none is given)", optional: true }],
      result: "json",
      cost: "bounded",
    },
  ],
  tiers: [
    { name: "human", doc: "As a person plays: shown what is drawn, a tenth of a second's reaction, ten actions a second.", view: "drawn", reaction_ms: 100, actions_per_second: 10, operations: ["world.observe", "world.state", "world.act", "world.step", "world.seek", "world.branch", "world.inputs", "world.replay"] },
    { name: "assist", doc: "Privileged: shown everything, no reaction time, no limit.", view: "full", reaction_ms: 0, actions_per_second: 0, operations: ["world.observe", "world.state", "world.act", "world.step", "world.seek", "world.branch", "world.inputs", "world.replay"] },
  ],
  tasks: [
    {
      name: "take-a-seat",
      summary: "Sit in a seat of the game and play from it: a player's slot or a character's, the same way",
      doc: "`seats` with `subject: \"world\"` lists the game's seats: what each shows its sitter (`player`, or `senses`: what the one it drives perceives), its tier, who may sit and who does. `sit` takes one for a while (renew it by sitting again); then `world.act` and `world.observe` name it with `seat`. Under the pace lockstep the game waits for every seated participant each step; `leave` lets the seat go.",
      steps: [
        { op: "world.state" },
        { op: "world.observe" },
      ],
    },
    {
      name: "evaluate-in-lockstep",
      summary: "An evaluation: the world waits for its seated participants (pace lockstep), each looks from its seat and acts, the step is played; the episode's record replays to the same bits without them",
      doc: "Under the pace lockstep (`world.play` with `pace: \"lockstep\"`) a step is played once every occupied seat has acted for it; `world.step` answers `waiting` with the seats it waits for. Look from a seat (`world.observe` with `seat`), act from it (`world.act`), step. `world.inputs` is the episode's record — who did what at which step — and `world.replay` plays the game again from its first state through it, with no one seated: the same hash is the evaluation reproduced.",
      steps: [
        { op: "world.state" },
        { op: "world.observe" },
        { op: "world.act", axis: [1] },
        { op: "world.step" },
        { op: "world.inputs" },
        { op: "world.replay" },
      ],
    },
    {
      name: "look-at-the-game",
      summary: "Read what a player is shown and where the game's time is",
      doc: "`world.state` says the frame, the state's hash, and whether the agent steps the game or its owner's clock does. `world.observe` says what a player is shown, on the tier played on: `human` is shown what a person sees and acts as a person can; `assist` is privileged and is not a fair player. Look first, and decide on that frame.",
      steps: [
        { op: "world.observe" },
        { op: "world.state" },
      ],
    },
    {
      name: "play-a-moment",
      summary: "Hold an axis as a player does, play half a second, and look again",
      doc: "Act with `world.act`, saying the frame decided on (`seen`). Its answer says the frame from which the state shows it (`effective`): on the `human` tier no sooner than a tenth of a second after `seen`. An action holds, like a key, until the next; a press is a change from not held to held. Where the agent steps the game, `world.step` plays it on: step past `effective` before judging what the action did. Where the owner's clock steps it, observe again instead. A refused action says why (more often than the tier allows, a frame not yet played): slow down or observe again, do not repeat it.",
      steps: [
        { op: "world.act", axis: [1] },
        { op: "world.step", steps: 30 },
        { op: "world.observe" },
      ],
    },
    {
      name: "watch-it-change",
      summary: "Hold an axis and read what the player is shown every ten steps while half a second is played: one request for the whole stretch (`watch` takes a place in the view, as \"/score\"; \"\" is all of it)",
      steps: [
        { op: "world.act", axis: [1] },
        { op: "world.step", steps: 30, watch: "", every: 10 },
      ],
    },
    {
      name: "ask-before-acting",
      summary: "See where an action would lead some steps ahead, the game itself untouched",
      doc: "Before an action whose outcome matters, ask `world.branch` what would be some steps ahead holding it: the future's view, the game itself untouched, and its hash is the hash of the same steps played. Compare two branches rather than trying one and seeking back.",
      steps: [
        { op: "world.branch", steps: 30, axis: [1] },
        { op: "world.state" },
      ],
    },
    {
      name: "go-back-and-try-otherwise",
      summary: "Play on, return to an earlier frame and play from there as a new branch",
      doc: "To try otherwise, `world.seek` back to a frame within the history kept: what is played from there is a new branch, and what was held is let go. The same requests at the same frames give the same hash: play a sequence twice and compare `world.state`. Keep the frames, the actions and the hashes: they are the replay.",
      steps: [
        { op: "world.step", steps: 30 },
        { op: "world.seek", frame: 0 },
        { op: "world.state" },
      ],
    },
  ],
});
