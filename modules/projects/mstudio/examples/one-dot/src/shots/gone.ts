// It has given its light away. It stands before the word it made whole; and what it was made of goes after the light.
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, COLOURS, DOT, DOT_RADIUS, FAINT, camera, colour, feet, figure, flow, grow, lamps, parallel, sea, sequence, shot, spark, wait, water, word } from "../stage";

const here: Vec3 = [-3.4, 0, 12.6], seconds = BARS.gone * BAR, goes = 0.9;
const stands = { plays: [{ clip: "Idle_Loop" }], looks: [{ name: "up", joint: "Head", joints: 3, at: DOT, mix: 0.7 }] };
export const gone = animation(
  shot(seconds, { at: [-1.9, 1.05, 16.6], look: [-0.6, 5.2, -27], fov: 44 },
    [sea("sea", { count: 260000, light: 0.28, size: 0.03, x: [-60, 60], z: [-80, 22], colours: COLOURS }), water, ...word(true), ...lamps(),
      // The one its grains are on, unseen; and its dark body, which is gone with the first of them.
      figure(here, 184, stands, true), { ...figure(here, 184, stands), id: "body" },
      { id: "grains", color: "#ffffff", at: DOT, mesh: { cloud: { count: 90000, size: 0.011, light: 0.3, color: ["#ffb27a", "#ff5c8a", "#8a5cff"], along: [0, 1, 0], form: { character: "one" } } } },
      // The same grains farther on, where a near one's size is too small to see: larger, lit once they go.
      { id: "stream", color: "#000000", at: DOT, mesh: { cloud: { count: 36000, size: 0.045, light: 0.3, color: ["#ffb27a", "#ff7a8a", "#ffd9b0"], along: [0, 1, 0], form: { character: "one" } } } },
      spark(DOT, 3, 34, DOT_RADIUS), feet(1.1)],
    [
      sequence(wait(goes), flow("grains", { ball: 1.8 }, seconds - goes + 0.4, { swirl: 0.05, sweep: 0.6, ease: "in_quad" })),
      sequence(wait(goes), parallel(colour("stream", "#ffffff", 0.5), flow("stream", { ball: 1.8 }, seconds - goes - 0.3, { swirl: 0.06, sweep: 0.55, ease: "in_out_sine" }))),
      sequence(wait(2.4), grow("dot", 1.18, 0.8, "in_out_sine"), grow("dot", 1, 0.7, "in_out_sine")),  // it takes them in
      sequence(wait(goes), grow("body", 0.001, 0.05)),
      sequence(wait(goes + 0.5), colour("feet", "#000000", 1.4)),  // its light goes too, a little after
      camera([-1.7, 1.2, 15.4], [-0.4, 5.6, -27], seconds),
    ], { light: FAINT }));
