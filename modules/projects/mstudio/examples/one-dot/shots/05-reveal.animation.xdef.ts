// A wall, and its own shadow on it. The camera rises: it is a word.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, BEFORE_DAWN, LANTERN, MOON, beside, figure, grains, sea, shot, spark, through, water, word } from "./stage";

const here: Vec3 = [-2.6, 0, -23], seconds = BARS.reveal * BAR;
export default defineAnimation(
  shot(seconds, { at: [-5, 1.5, -19.8], look: [-1.5, 1.9, -27], fov: 40 },
    [sea("sea", { count: 170000, z: [-60, 14] }), water, ...word(),
      figure(here, 140, { plays: [{ clip: "Idle_Lantern_Loop" }] }), grains(0.2), spark(beside(here, 140, LANTERN), 7, 17, 0.08)],
    // One rise: it leaves the wall slowly and does not stop again until the word is whole.
    [through({ at: [-4.6, 1.6, -18.6], look: [-1.2, 2.4, -27], for: 1.4 }, { at: [-3.4, 7.5, 8], look: [0, 6.6, -30], fov: 46, for: seconds - 1.4 })],
    { ...MOON, strength: 2.6 }, BEFORE_DAWN));  // the stones stand black against it, their edges lit
