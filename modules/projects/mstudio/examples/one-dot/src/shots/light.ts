// It lands. The word is alive, and the whole sea with it.
import { animation } from "hanim";
import { BACK_OF_WORD, BAR, BARS, COLOURS, DOT, DOT_RADIUS, FAINT, GLOWS, LETTERS, STEM, X, camera, colour, grow, lamps, move, ring, sea, sequence, shot, spark, wait, water, word } from "../stage";

const seconds = BARS.light * BAR;
const under: [number, number] = [STEM.x, BACK_OF_WORD + 3];  // the light runs out over the water from the stem
const waves = ring(under, 0.05, { speed: 17, height: 1.5, width: 1.8 }) + ring(under, 0.5, { speed: 15, height: 0.7, width: 1.4 });
export const light = animation(
  shot(seconds, { at: [STEM.x - 1.5, 7.5, -6], look: [STEM.x, 11.5, -28], fov: 50 },
    [sea("sea", { count: 230000, light: 0.12, x: [-70, 70], z: [-90, 24], waves }), sea("dawn", { count: 200000, light: 0.75, size: 0.045, x: [-80, 80], z: [-95, 26], colours: COLOURS, dark: true, waves }), water,
      ...word(false, "#05060c").map((letter) => ({ ...letter, glow: GLOWS })), ...lamps(false), spark(DOT, 9, 46, 0.12),
      { id: "ring", color: "#000000", at: DOT, mesh: { cloud: { count: 60000, size: 0.1, light: 0.9, color: ["#ffd9a0", "#ff5c8a", "#4d7bff"], form: { sphere: 0.4 } } } }],
    [
      sequence(grow("dot", [24, 9, 24], 0.07), grow("dot", DOT_RADIUS / 0.12, 0.5, "out_back")),
      ...LETTERS.flatMap((_, index) => {
        const reached = 0.1 + 0.17 * Math.abs(index - 3);  // the light runs out from the stem
        return [
          sequence(wait(reached), colour(`letter-${index}`, "#ffffff", 0.07, "out_quad"), colour(`letter-${index}`, COLOURS[index], 0.55, "out_quad")),
          sequence(wait(reached), colour(`lamp-${index}`, "#ffffff", 0.07, "out_quad"), colour(`lamp-${index}`, COLOURS[index], 0.9, "out_quad")),
          sequence(wait(reached + 0.03), move(`letter-${index}`, [X[index], 1.1, BACK_OF_WORD], 0.2, "out_quad"), move(`letter-${index}`, [X[index], 0, BACK_OF_WORD], 0.55, "out_bounce")),
        ];
      }),
      sequence(wait(0.02), colour("ring", "#ffffff", 0.05), { do: "burst", node: "ring", from: DOT, speed: [26, 20], gravity: 6, color: "#ff8a5a", duration: 2.6 }),
      sequence(wait(0.25), colour("dawn", "#ffffff", 1.3, "out_quad")),
      sequence(camera([STEM.x - 1.7, 7.2, -3], [STEM.x - 0.2, 10.6, -28], 0.9, "out_quad"), camera([0, 3.2, 17], [0, 7.4, -30], seconds - 0.9, "in_out_cubic", 56)),
    ], { light: FAINT }));
