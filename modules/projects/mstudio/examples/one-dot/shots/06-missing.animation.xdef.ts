// It looks up. Over the stem there is nothing.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, DOT, LANTERN, SOFT, STEM, beside, camera, figure, grains, sea, shot, spark, water, word } from "./stage";

const here: Vec3 = [STEM.x - 0.9, 0, -20.2];
export default defineAnimation(
  shot(BARS.missing * BAR, { at: [STEM.x - 2.2, 1.15, -16.6], look: [STEM.x - 0.2, 5.2, -27], fov: 50 },
    [sea("sea", { count: 120000, x: [-30, 30], z: [-50, 0] }), water, ...word(),
      figure(here, 172, { plays: [{ clip: "Idle_Lantern_Loop" }], looks: [{ name: "up", joint: "Head", joints: 4, at: DOT, start: 0.2, fade: 0.8, mix: 0.9 }] }),
      grains(0.2), spark(beside(here, 172, LANTERN), 6.5, 15)],
    [camera([STEM.x - 2, 0.85, -17], [STEM.x - 0.1, 8.2, -27.5], BARS.missing * BAR)], SOFT));
