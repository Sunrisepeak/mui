// The light stirs, and gives back what went into it. Someone sits on the stem beside it.
import { animation, type Vec3 } from "hanim";
import { BALL_PARTS, BAR, BARS, COLOURS, DOT, DOT_RADIUS, FAINT, STEM, ball, camera, colour, figure, flow, grow, lamps, move, parallel, sea, sequence, shot, wait, water, word } from "../stage";

const seconds = BARS.home * BAR, settled = seconds - 2, front = STEM.front;
const seat: Vec3 = [STEM.x + 0.1, STEM.top - 0.4, front + 0.12], light: Vec3 = [DOT[0] + 0.9, DOT[1] - 0.55, DOT[2] - 2.4], above: Vec3 = [DOT[0], DOT[1] + 0.5, DOT[2]];
const sits = { plays: [{ clip: "Sitting_Idle_Loop" }], looks: [{ name: "aside", joint: "Head", joints: 3, at: "dot", start: 2.6, fade: 1.2, mix: 0.6 }] };
/** Who made what, under the word once the camera has come to rest. */
const credits = [
  { id: "made", text: "made in code with hanim and Meng Studio", y: 722 },
  { id: "music", text: "music: “Wildflowers” by Scott Buckley, CC BY 4.0", y: 754 },
];
export const home = animation({
  ...shot(seconds, { at: [STEM.x + 1.5, STEM.top + 1, front + 5], look: [STEM.x + 0.35, STEM.top + 0.98, front - 0.6], fov: 25 },
    [sea("sea", { count: 230000, light: 0.28, size: 0.03, x: [-70, 70], z: [-90, 24], colours: COLOURS }), water, ...word(true), ...lamps(),
      figure(seat, 10, sits, true), { ...figure(seat, 10, sits), id: "body", scale: 0.001 },
      // Out of the light, on its near side, to where someone sits.
      { id: "grains", color: "#000000", at: light, mesh: { cloud: { count: 60000, size: 0.011, light: 0.34, color: ["#8a5cff", "#ff5c8a", "#ffd0a0"], along: [0, 1, 0], form: { ball: DOT_RADIUS * 0.98 } } } },
      ...ball(light, DOT_RADIUS)],
    [
      ...BALL_PARTS.flatMap((part, index) => [
        sequence(grow(part, 1.04, 0.3, "in_out_sine"), grow(part, 1, 0.5, "in_out_sine")),
        { do: "turn_to", node: part, to: { axis: [0.2, 0.97, 0.1] as Vec3, degrees: 80 - 15 * index }, duration: seconds, ease: "linear" },
      ]),
      // As the eye goes back it rises to where it belongs, and leaves room for who sits under it.
      ...["dot", ...BALL_PARTS].map((part) => sequence(wait(3), move(part, above, settled - 3, "in_out_cubic"))),
      sequence(wait(0.25), parallel(colour("grains", "#ffffff", 0.3), flow("grains", { character: "one" }, 2, { swirl: 0.7, sweep: 0.5 }))),
      sequence(wait(2.05), grow("body", 1, 0.02)),  // behind its grains, as they close
      sequence(camera([STEM.x + 1.3, STEM.top + 0.98, front + 4.6], [STEM.x + 0.3, STEM.top + 0.98, front - 0.6], 3.2), camera([1.6, 5.2, 13], [-0.3, 7.2, -30], settled - 3.2, "in_out_cubic", 50), camera([1.7, 5.2, 13.5], [-0.3, 7.2, -30], seconds - settled, "out_sine")),
      sequence(wait(settled - 0.4), parallel(...credits.map(({ id }) => ({ do: "fade_in", object: id, duration: 0.7 }) as const))),
    ], { light: FAINT }),
  objects: credits.map(({ id, text, y }) => ({ id, shape: { text: { text, size: 21 } }, fill: "#c9d3ff", at: [960, y] as [number, number] })),
});
