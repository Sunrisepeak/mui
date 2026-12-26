// A hand goes out to it. The light draws back; then it comes, and rests in the palm.
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, SOFT, beside, camera, figure, grains, move, sea, sequence, shot, spark, wait, water, word } from "../stage";

const here: Vec3 = [-6.9, 0, 1.6], facing = 60;
/** Seen this near its grains are finer, and more. */
const CLOSE = { count: 240000, size: 0.0055, light: 0.16, color: ["#7a5cff", "#ff5c8a", "#ffb27a"], along: [0, 1, 0] as Vec3 };
/** From the open hand: to the figure's right, up, and forward. */
const palm = (right: number, up: number, ahead: number): Vec3 => beside(here, facing, [0.16 + right, 1.24 + up, 0.5 + ahead]);
/** When it draws back, and when it has come to rest on the palm. */
export const shies = 1.2, rests = shies + 0.26 + 1 + 0.9;
export const touch = animation(
  // From its side: the arm comes in from the left, the light waits on the right.
  shot(BARS.touch * BAR, { at: palm(0.86, 0.14, 0.1), look: palm(0, 0.12, 0.05), fov: 29, focus: "dot", aperture: 0.002 },
    [sea("sea", { count: 60000, light: 0.14, x: [-30, 20], z: [-40, 8] }), water, ...word(),
      figure(here, facing, {
        plays: [{ clip: "Idle_Loop" }],
        reaches: [{ name: "touch", joint: "hand_r", to: "palm", start: 0.2, fade: 1.1, mix: 1 }],
        turns: [{ joint: "hand_r", keys: [{ time: 0, to: { axis: [1, 0, 0], degrees: 0 } }, { time: 1.4, to: { axis: [1, 0, 0], degrees: 90 } }] }],
        hands: [{ hand: "hand_r", curl: { thumb: 0.05, index: 0.08, middle: 0.14, ring: 0.2, pinky: 0.26 } }, { hand: "hand_r", curl: { thumb: 0.2, index: 0.3, middle: 0.34, ring: 0.4, pinky: 0.45 }, start: 3.2, fade: 0.8 }],
        looks: [{ name: "watch", joint: "Head", joints: 3, at: "dot", mix: 0.9 }],
      }),
      { ...grains(0.12, { character: "one" }, 260000), mesh: { cloud: { ...CLOSE, form: { character: "one" } } } },
      spark(palm(0, 0.1, 0.14), 2.6, 2.4, 0.026),
      { id: "palm", mesh: { sphere: 0.001 }, hidden: true, at: palm(0, 0, -0.08) }],
    [
      sequence(wait(shies), move("dot", palm(-0.02, 0.2, 0.3), 0.26, "out_cubic"), wait(1), move("dot", palm(0, 0.045, 0.03), 0.9, "in_out_cubic")),
      camera(palm(0.74, 0.13, 0.09), palm(0, 0.09, 0.05), BARS.touch * BAR),
    ], { light: SOFT }));
