// The dot stirs, and time turns: the grains come back. Someone sits on the stem beside the light.
import { defineAnimation } from "hanim/define";
import { BAR, BARS, COLOURS, DOT, DOT_RADIUS, STEM, camera, figure, flow, lamps, sea, sequence, shot, spark, wait, water, word } from "./stage";

const seconds = BARS.home * BAR, front = STEM.front;
export default defineAnimation(
  shot(seconds, { at: [STEM.x + 1.5, STEM.top + 1, front + 5], look: [STEM.x + 0.35, STEM.top + 0.98, front - 0.6], fov: 25 },
    [sea("sea", { count: 230000, light: 0.28, size: 0.03, x: [-70, 70], z: [-90, 24], colours: COLOURS }), water, ...word(true), ...lamps(),
      figure([STEM.x + 0.1, STEM.top - 0.4, front + 0.12], 10, {
        plays: [{ clip: "Sitting_Idle_Loop" }],
        looks: [{ name: "aside", joint: "Head", joints: 3, at: "dot", start: 2.4, fade: 1.2, mix: 0.6 }],
      }),
      { id: "grains", color: "#ffffff", mesh: { cloud: { count: 52000, size: 0.01, light: 0.34, color: ["#8a5cff", "#ff5c8a", "#ffd0a0"], along: [0, 1, 0], form: { surface: { y: `${STEM.top}+0.4*sin(2*x)`, x: [-4, 14], z: [-34, -20] } } } } },
      spark([DOT[0] + 0.9, DOT[1] - 0.55, DOT[2] - 2.4], 1.7, 34, DOT_RADIUS)],
    [
      sequence(wait(0.3), flow("grains", { character: "one" }, 1.8, { swirl: 0.9, sweep: 0.35 })),
      sequence(camera([STEM.x + 1.3, STEM.top + 0.98, front + 4.6], [STEM.x + 0.3, STEM.top + 0.98, front - 0.6], 3), camera([3, 6.2, 17], [0, 7.6, -30], seconds - 3, "in_out_cubic", 52)),
    ]));
