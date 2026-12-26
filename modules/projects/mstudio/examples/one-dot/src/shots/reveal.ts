// A wall, and its own shadow on it. The camera rises: it is a word.
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, BEFORE_DAWN, MOON, figure, grains, held, sea, shot, through, water, word } from "../stage";

const here: Vec3 = [-2.6, 0, -23], seconds = BARS.reveal * BAR;
export const reveal = animation(
  shot(seconds, { at: [-5, 1.5, -19.8], look: [-1.5, 1.9, -27], fov: 40 },
    [sea("sea", { count: 170000, z: [-60, 14] }), water, ...word(),
      figure(here, 140, { plays: [{ clip: "Idle_Lantern_Loop" }] }), grains(0.2), held(6, 11, 0.08)],
    // One rise: it leaves the wall slowly and does not stop again until the word is whole.
    [through({ at: [-4.6, 1.6, -18.6], look: [-1.2, 2.4, -27], for: 1.4 }, { at: [-1.2, 8.2, 13], look: [-0.6, 6.2, -30], fov: 50, for: seconds - 1.4 })],
    // The stones stand black against the sky to the last, their edges lit; the moon's pool on the water is out of the frame.
    { light: { ...MOON, toward: [0.8, -0.5, 0.45], strength: 2.2 }, sky: BEFORE_DAWN, fade: 170 }));
