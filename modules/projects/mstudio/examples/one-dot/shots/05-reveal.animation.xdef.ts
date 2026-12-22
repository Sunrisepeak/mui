// A wall, and its own shadow on it. The camera rises: it is a word.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, LANTERN, beside, camera, figure, grains, sea, sequence, shot, spark, water, word } from "./stage";

const here: Vec3 = [-2.6, 0, -23], seconds = BARS.reveal * BAR;
export default defineAnimation(
  shot(seconds, { at: [-5, 1.5, -19.8], look: [-1.5, 1.9, -27], fov: 40 },
    [sea("sea", { count: 170000, z: [-60, 14] }), water, ...word(),
      figure(here, 140, { plays: [{ clip: "Idle_Lantern_Loop" }] }), grains(0.2), spark(beside(here, 140, LANTERN), 7, 17, 0.08)],
    [sequence(camera([-4.6, 1.6, -18.6], [-1.2, 2.4, -27], 1.4), camera([-3.4, 7.5, 8], [0, 6.6, -30], seconds - 1.4, "in_out_cubic", 46))]));
