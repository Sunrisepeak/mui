// A hand goes out to it. The light draws back; then it comes, and rests in the palm.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, SOFT, beside, camera, figure, grains, move, sea, sequence, shot, spark, wait, water, word } from "./stage";

const here: Vec3 = [-6.9, 0, 1.6];
const palm = beside(here, 60, [0.1, 1.28, 0.6]);
const off = (x: number, y: number, z: number): Vec3 => [palm[0] + x, palm[1] + y, palm[2] + z];
export default defineAnimation(
  shot(BARS.touch * BAR, { at: off(1.05, 0.22, 0.78), look: off(0.02, 0.03, -0.02), fov: 24, focus: "dot", aperture: 0.012 },
    [sea("sea", { count: 60000, light: 0.14, x: [-30, 20], z: [-40, 8] }), water, ...word(),
      figure(here, 60, {
        plays: [{ clip: "Idle_Loop" }],
        reaches: [{ name: "touch", joint: "hand_r", to: "palm", start: 0.3, fade: 1.1, mix: 1 }],
        looks: [{ name: "watch", joint: "Head", joints: 3, at: "dot", mix: 0.9 }],
      }),
      grains(0.32, { character: "one" }, 90000),
      spark(off(0, 0.12, 0), 3.2, 3.2, 0.032),
      { id: "palm", mesh: { sphere: 0.001 }, hidden: true, at: off(-0.05, -0.05, -0.03) }],
    [
      sequence(wait(1.35), move("dot", off(0.13, 0.24, 0.02), 0.26, "out_cubic"), wait(1), move("dot", off(0, 0.075, 0), 0.9, "in_out_cubic")),
      camera(off(0.92, 0.19, 0.66), off(0.02, 0.05, -0.01), BARS.touch * BAR),
    ], SOFT));
