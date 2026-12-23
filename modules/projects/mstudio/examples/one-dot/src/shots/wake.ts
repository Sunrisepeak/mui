// The grains rise round the light and become someone, who gets up and looks for it.
import { animation } from "hanim";
import { BAR, BARS, camera, colour, figure, flow, grains, move, sea, sequence, shot, spark, wait, water, word } from "../stage";

const here: [number, number, number] = [-6.9, 0, 1.6];
export const wake = animation(
  shot(BARS.wake * BAR, { at: [-4.6, 0.55, 4.6], look: [-6.6, 0.35, 1.6], fov: 34 },
    [sea("sea", { count: 90000, x: [-30, 20], z: [-40, 8] }), water, ...word(),
      figure(here, 118, {  // side on, toward the light
        plays: [{ clip: "LayToIdle", start: 2.4, speed: 0.42, loop: false }, { clip: "Idle_Loop", start: 5.6, fade: 0.6 }],
        looks: [{ name: "watch", joint: "Head", joints: 3, at: "dot", start: 4.4, fade: 1, mix: 0.8 }],
      }, true),
      // Its grains lie on the water about where it will be, and turn about that place as they gather.
      { ...grains(0.34, { surface: { y: "0.01*sin(3*x)-0.02", x: [-4, 4], z: [-4, 4] } }, 60000, true), at: here },
      spark([-6, 0.55, 2], 6, 9, 0.075)],
    [
      colour("grains", "#ffffff", 0.8),
      sequence(wait(0.35), flow("grains", { character: "one" }, 2.3, { swirl: 2.4, sweep: 0.35 })),
      sequence(move("dot", [-6.05, 1.35, 1.35], 4.5, "in_out_sine"), move("dot", [-6.15, 1.5, 1.1], 2.4, "in_out_sine")),  // to its side, for it to look at
      camera([-3.9, 1.15, 3.6], [-6.6, 1, 1.7], BARS.wake * BAR),
    ]));
