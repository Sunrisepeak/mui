// It looks up. Over the stem there is nothing.
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, BEFORE_DAWN, DOT, MOON, STEM, beside, camera, colour, feet, figure, grains, sea, sequence, shot, spark, wait, water, word } from "../stage";

const here: Vec3 = [STEM.x - 0.5, 0, -20.4], seconds = BARS.missing * BAR;
export const missing = animation(
  // From far below, the whole stone in the frame and the sky over it, where a dot should be.
  shot(seconds, { at: [STEM.x - 1.9, 0.9, -13.6], look: [STEM.x - 0.1, 4.6, -27], fov: 48, hand: { amount: 0.01, rate: 0.7 } },
    [sea("sea", { count: 120000, x: [-30, 30], z: [-50, 0] }), water, ...word(),
      figure(here, 172, { plays: [{ clip: "Idle_Lantern_Loop" }], looks: [{ name: "up", joint: "Head", joints: 4, at: DOT, start: 0.2, fade: 0.8, mix: 0.9 }] }),
      grains(0.26), spark(beside(here, 172, [0.5, 1.45, 0.25]), 6, 13), feet()],
    [camera([STEM.x - 1.8, 0.8, -13.9], [STEM.x, 5.9, -27], seconds),
      sequence(wait(0.3), colour("feet", "#240d14", 1.3))], { light: { ...MOON, strength: 2 }, sky: BEFORE_DAWN }));
