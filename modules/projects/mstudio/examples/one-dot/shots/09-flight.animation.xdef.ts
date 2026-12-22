// Up beside the stone, to where it hangs, nearly out.
import { defineAnimation } from "hanim/define";
import { BAR, BARS, DOT, STEM, camera, colour, move, sea, sequence, shot, spark, wait, water, word } from "./stage";

const seconds = BARS.flight * BAR;
export default defineAnimation(
  shot(seconds, { at: [STEM.x + 0.5, 3, -19.5], look: [STEM.x, 6, -27], fov: 52 },
    [sea("sea", { count: 120000, light: 0.1, z: [-60, 14] }), water, ...word(), spark([STEM.x, 2.6, -24], 3, 8, 0.1)],
    [
      sequence(move("dot", [STEM.x, 15.4, -26.6], 2.3, "out_quart"), wait(0.45), move("dot", DOT, seconds - 2.75, "in_quad")),
      colour("dot", "#4a2210", 2.6),
      sequence(camera([STEM.x + 1.1, 14.4, -19.2], [STEM.x, 14.6, -27], 2.3, "out_quart"), camera([STEM.x + 1.5, 14.2, -18.6], [STEM.x, 13.9, -27], seconds - 2.3)),
    ]));
