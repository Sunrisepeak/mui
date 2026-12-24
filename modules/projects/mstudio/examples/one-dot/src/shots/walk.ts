// They walk. The rise and fall of the light stays behind them in the air: a curve no one drew.
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, ORANGE, beside, feet, figure, grains, move, sea, sequence, shot, spark, wait, water, word } from "../stage";

const seconds = BARS.walk * BAR, pace = 0.94, from: Vec3 = [-13, 0, -3];
const swing = 1.45;  // seconds a rise and a fall
const carried = (time: number): Vec3 => {
  const [x, y, z] = beside([from[0] + pace * time, 0, from[2]], 90, [0.3, 1.24, 0.5]);
  return [x, y + 0.17 * Math.sin((2 * Math.PI * time) / swing), z];
};
// Half a swing a step, eased at its ends: the sine by its own nature.
const steps = Array.from({ length: Math.ceil(seconds * 12) }, (_, index) => move("dot", carried((index + 1) / 12), 1 / 12));
export const walk = animation({
  // The camera goes with them, a little after, held by someone who walks too.
  ...shot(seconds, { at: { node: "one", plus: [0.6, 1.05, 6.4], lag: 0.4 }, look: { node: "one", plus: [1.6, 1.15, -3], lag: 0.4 }, fov: 36, hand: { amount: 0.015, rate: 0.8 } },
    [sea("sea", { x: [-40, 30], z: [-50, 6] }), water, ...word(),
      figure(from, 90, {
        plays: [{ clip: "Idle_Loop" }, { clip: "Idle_Lantern_Loop", on: "spine_01", mix: 0.6 }],
        goes: [{ to: [from[0] + 40, from[2]], start: 0 }],
        reaches: [{ name: "carry", joint: "hand_r", to: "dot", mix: 0.92 }],
      }),
      grains(0.22), spark(carried(0), 7, 9), feet()],
    [
      sequence(...steps),
      sequence(wait(2.2), { do: "write_in", object: "law", duration: 1.1 }, wait(2.2), { do: "fade_out", object: "law", duration: 0.9 }),
      // And comes slowly nearer all the while: felt, not seen.
      { do: "camera_to", at: { node: "one", plus: [0.6, 1.05, 5.2], lag: 0.4 }, duration: seconds, ease: "linear" },
    ]),
  objects: [
    { id: "curve", shape: { trace: { of: "dot" } }, stroke: { color: ORANGE, width: 5 }, glow: 1.1 },
    { id: "law", shape: { formula: { latex: "y=\\sin\\theta", size: 60 } }, fill: "#ffd9b8", at: [470, 270] },
  ],
});
