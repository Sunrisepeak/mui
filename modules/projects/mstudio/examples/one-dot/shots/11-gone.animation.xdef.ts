// It has given its light away; what it was made of goes with the wind.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, COLOURS, DOT, DOT_RADIUS, camera, figure, lamps, sea, sequence, shot, spark, wait, water, word } from "./stage";

const here: Vec3 = [-1.2, 0, -9], seconds = BARS.gone * BAR;
export default defineAnimation(
  shot(seconds, { at: [-1.9, 1.35, -3.6], look: [-0.2, 4.4, -30], fov: 44 },
    [sea("sea", { count: 200000, light: 0.28, size: 0.03, x: [-60, 60], z: [-80, 6], colours: COLOURS }), water, ...word(true), ...lamps(),
      figure(here, 180, { plays: [{ clip: "Idle_Loop" }] }, true),
      { id: "grains", color: "#ffffff", mesh: { cloud: { count: 42000, size: 0.011, light: 0.34, color: ["#ffb27a", "#ff5c8a", "#8a5cff"], along: [0, 1, 0], form: { character: "one" } } } },
      spark(DOT, 3, 34, DOT_RADIUS)],
    [
      sequence(wait(1), { do: "burst", node: "grains", from: [here[0] + 1.2, -0.4, here[2] + 1.2], speed: [0.8, 0.7], gravity: -0.35, color: "#ff8a5a", duration: seconds - 1 }),
      camera([-2.4, 1.55, -4.9], [-0.4, 4.8, -30], seconds),
    ]));
