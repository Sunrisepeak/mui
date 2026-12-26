// The world panel's cases, as an agent asks them, over their fixture (`fixtures/`: a world of meng's — a floor, a crate
// that falls onto it and a hero with a player's seat) with meng's worlds beside it: no seats while it is not played; the
// world played, its one seat listed, the crate landing among the events; a step played; stopped, its seats gone.
import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "seats-only-while-played",
      steps: [
        { ask: { op: "world.panel.seats", of: "yard" }, gives: { rows: [], playing: false } },
        { ask: { op: "world.panel.events", of: "yard" }, gives: { rows: [{ kind: "touch", one: "floor", other: "crate" }] } },
      ],
    },
    {
      name: "play-step-stop",
      steps: [
        { ask: { op: "world.panel.play", of: "yard" }, gives: { playing: "yard", seats: ["yard/entities/hero"] } },
        { ask: { op: "world.panel.seats", of: "yard" }, gives: { rows: [{ at: "yard/entities/hero", view: "player", tier: "human", sitter: "" }], playing: true } },
        { ask: { op: "world.panel.step", steps: 12 }, gives: { played: 12, frame: 12 } },
        { ask: { op: "world.panel.stop" }, gives: { stopped: "yard" } },
        { ask: { op: "world.panel.seats", of: "yard" }, gives: { rows: [], playing: false } },
      ],
    },
  ],
});
