// The light is failing, and with it the one it is lent to. It walks; it runs.
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, colour, feet, figure, grains, hand, sea, sequence, shot, spark, wait, water, word } from "../stage";

const seconds = BARS.run * BAR, from: Vec3 = [-26, 0, -14], jogs = 0.7, sprints = 2.2;
// Low beside them and close, a little behind what they do; the light is in their hand.
const beside_them = (right: number, ahead: number, lag: number) => ({ node: "one", plus: [right, 0.72, ahead] as Vec3, lag });
const watched = { node: "one", plus: [0.5, 1.15, 0] as Vec3, lag: 0.06 };
const flicker: [number, string][] = [[0, "#ff8a3d"], [0.4, "#7a3a18"], [0.55, "#ff8a3d"], [1.3, "#5a2a12"], [1.45, "#d9702f"], [2.4, "#401d0c"], [2.6, "#a8541f"], [3.6, "#33170a"], [4.6, "#5a2a12"]];
export const run = animation(
  shot(seconds, { at: beside_them(1.7, 4.8, 0.18), look: watched, fov: 44, hand: { amount: 0.03, rate: 2.2 } },
    [sea("sea", { count: 180000, x: [-50, 30], z: [-60, 2] }), water, ...word(),
      figure(from, 90, {
        plays: [{ clip: "Idle_Loop" }, { clip: "Idle_Lantern_Loop", on: "spine_01", mix: 0.55 }],
        goes: [{ to: [40, from[2]], start: 0, gait: "Walk_Loop" }, { to: [40, from[2]], start: jogs, gait: "Jog_Fwd_Loop" }, { to: [40, from[2]], start: sprints, gait: "Sprint_Loop" }],
      }),
      grains(0.26), { ...spark([0, 0, 0], 6, 8, 0.06), at: { node: "one", joint: "hand_r", plus: [0, 0.08, 0], turned: true } }, feet()],
    [
      { do: "camera_to", at: beside_them(0.2, 4.3, 0.18), duration: seconds, ease: "linear" },
      sequence(wait(sprints), hand(0.07, 3.2, 0.8)),
      ...flicker.map(([time, to]) => sequence(wait(time + 0.01), colour("dot", to, 0.12))),
      sequence(wait(1.3), colour("feet", "#4a1a28", seconds - 1.5)),  // the water loses it too
    ]));
