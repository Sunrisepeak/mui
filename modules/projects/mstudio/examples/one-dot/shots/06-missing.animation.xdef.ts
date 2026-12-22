// It looks up. Over the stem there is nothing.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, BEFORE_DAWN, DOT, STEM, beside, camera, figure, grains, sea, shot, spark, water, word } from "./stage";

const here: Vec3 = [STEM.x - 0.5, 0, -20.4], seconds = BARS.missing * BAR;
export default defineAnimation(
  // From far below, the whole stone in the frame and the sky over it, where a dot should be.
  shot(seconds, { at: [STEM.x - 1.9, 0.9, -13.6], look: [STEM.x - 0.1, 4.6, -27], fov: 48, hand: { amount: 0.01, rate: 0.7 } },
    [sea("sea", { count: 120000, x: [-30, 30], z: [-50, 0] }), water, ...word(),
      figure(here, 172, { plays: [{ clip: "Idle_Lantern_Loop" }], looks: [{ name: "up", joint: "Head", joints: 4, at: DOT, start: 0.2, fade: 0.8, mix: 0.9 }] }),
      grains(0.26), spark(beside(here, 172, [0.5, 1.45, 0.25]), 6, 13)],
    [camera([STEM.x - 1.8, 0.8, -13.9], [STEM.x, 5.9, -27], seconds)], { toward: [0.25, -0.5, 0.8], color: "#8fb0ff", strength: 2 }, BEFORE_DAWN));
