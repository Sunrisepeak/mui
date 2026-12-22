// Up beside the stone, to where it hangs, nearly out.
import { defineAnimation } from "hanim/define";
import { BAR, BARS, DEEP_NIGHT, DOT, STEM, colour, hand, move, sea, sequence, shot, spark, through, wait, water, word } from "./stage";

const seconds = BARS.flight * BAR;
// The camera is the light's: it goes up after it, a little late, and hangs where it hangs.
const under = (right: number, up: number, away: number) => ({ node: "dot", plus: [right, up, away] as [number, number, number], lag: 0.22 });
const above = (up: number, away = 0) => ({ node: "dot", plus: [0, up, away] as [number, number, number], lag: 0.12 });
export default defineAnimation(
  shot(seconds, { at: under(0.5, -0.6, 4.2), look: above(1.3, -2), fov: 50, hand: { amount: 0.02, rate: 0.7 } },
    [sea("sea", { count: 120000, light: 0.1, z: [-60, 14] }), water, ...word(), spark([STEM.x - 0.2, 8.4, STEM.front + 1.4], 4, 9, 0.1)],
    [
      sequence(move("dot", [STEM.x, 15.4, STEM.front - 0.6], 2.3, "out_cubic"), wait(0.45), move("dot", DOT, seconds - 2.75, "in_quad")),
      colour("dot", "#6a3015", 2.6),
      through({ at: under(1, 0.2, 5), look: above(-0.5), for: 1.8 }, { at: under(1.3, 1, 5.4), look: above(-0.8), for: seconds - 1.8 }),
      sequence(wait(2.3), hand(0.05, 1.1, 0.6)),
    ], { toward: [-0.55, -0.6, 0.35], color: "#8fb0ff", strength: 1.5 }, DEEP_NIGHT));  // the moon beside the camera: nothing shines but the light
