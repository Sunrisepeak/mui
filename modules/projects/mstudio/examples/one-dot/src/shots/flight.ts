// Up beside the stone, to where it hangs, nearly out.
import { animation } from "hanim";
import { BAR, BARS, DEEP_NIGHT, DOT, STEM, camera, colour, move, sea, sequence, shot, spark, wait, water, word } from "../stage";

const seconds = BARS.flight * BAR;
// The camera waits at the top of the stem, where something is missing: the light comes up from below, hangs over the
// empty place, and all but goes out.
export const flight = animation(
  shot(seconds, { at: [STEM.x + 1.5, STEM.top + 0.6, STEM.front + 5.6], look: { node: "dot", plus: [0, 0.5, 0], lag: 0.25 }, fov: 54, hand: { amount: 0.012, rate: 0.7 } },
    [sea("sea", { count: 120000, light: 0.1, z: [-60, 14] }), water, ...word(), { ...spark([STEM.x - 0.2, 7.2, STEM.front + 1.3], 4.5, 9, 0.1), scale: 1.5 }],
    [
      sequence(move("dot", [STEM.x, 14.6, STEM.front - 1.6], 1.4, "out_cubic"), wait(0.2), move("dot", DOT, seconds - 1.6, "in_quad")),
      sequence(wait(0.7), colour("dot", "#6a3015", 1.7)),
      camera([STEM.x + 1.3, STEM.top + 2, STEM.front + 4.2], [STEM.x, STEM.top + 2.1, STEM.front - 2.4], 1.7),
    ], { light: { toward: [-0.55, -0.6, 0.35], color: "#8fb0ff", strength: 1.5 }, sky: DEEP_NIGHT }));  // the moon beside the camera: nothing shines but the light
