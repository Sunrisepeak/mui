// Night. A word stands in the water, and something is missing from it. One star over it comes loose, falls and strikes.
import { animation } from "hanim";
import { BAR, BARS, camera, colour, grow, move, parallel, ring, sea, sequence, shot, spark, wait, water, word } from "../stage";

/** When it strikes the water. */
export const strikes = 2.3;
export const fall = animation(
  shot(BARS.fall * BAR, { at: [-9, 1, 13], look: [-3, 3.2, -20], fov: 38 },
    [...word(), sea("sea", { waves: ring([-6, 2], strikes, { height: 0.8, width: 0.6 }) + ring([-6, 2], strikes + 0.35, { height: 0.4 }) + ring([-6, 2], strikes + 0.8, { height: 0.2 }) }), water, { ...spark([7, 15.6, -38], 6, 26, 0.12), scale: 2.6 },
      { id: "splash", color: "#000000", at: [-6, 0, 2], mesh: { cloud: { count: 7000, size: 0.02, light: 0.5, color: ["#ff9a4a", "#ff5c8a", "#2b5cff"], form: { sphere: 0.12 } } } }],
    [
      sequence(wait(0.9), parallel(move("dot", [-6, 0.08, 2], strikes - 0.9, "in_quad"), grow("dot", 1, strikes - 0.9, "in_quad")),
        parallel(grow("dot", [1.9, 0.5, 1.9], 0.06), { do: "burst", node: "splash", from: [-6, 0, 2], speed: [3.2, 2.4], gravity: 3.2, color: "#ff9a4a", duration: 1.6 }),
        grow("dot", 1, 0.4, "out_back")),
      sequence(wait(strikes - 0.05), colour("splash", "#ffffff", 0.05)),
      camera([-7.6, 0.7, 8.2], [-5.2, 1.2, -14], BARS.fall * BAR),
    ]));
