// They walk. The rise and fall of the light stays behind them in the air: a curve no one drew.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, ORANGE, beside, camera, each_frame, figure, grains, grow, move, sea, sequence, shot, spark, wait, water, word } from "./stage";

const seconds = BARS.walk * BAR, pace = 0.975 * 1.15, from: Vec3 = [-13, 0, -3];
const carried = (time: number): Vec3 => {
  const [x, y, z] = beside([from[0] + pace * time, 0, from[2]], 90, [0.3, 1.22, 0.52]);
  return [x, y + 0.17 * Math.sin((2 * Math.PI * time) / 1.45), z];
};
const beads = Array.from({ length: Math.floor(seconds * 16) }, (_, index) => index / 16);
export default defineAnimation(
  shot(seconds, { at: [-12.4, 1.05, 3.4], look: [-11.4, 1.15, -6], fov: 36 },
    [sea("sea", { x: [-40, 30], z: [-50, 6] }), water, ...word(),
      figure(from, 90, { plays: [{ clip: "Walk_Loop", speed: 1.15 }], reaches: [{ name: "carry", joint: "hand_r", to: "dot", mix: 0.9 }] }),
      grains(0.2), spark(carried(0), 7, 9),
      ...beads.map((time, index) => ({ id: `bead-${index}`, mesh: { sphere: 0.012 }, color: ORANGE, glow: 2.2, at: carried(time), scale: 0.001 }))],
    [
      each_frame(seconds, (now, next) => move("dot", carried(next), next - now)),
      move("one", [from[0] + pace * seconds, 0, from[2]], seconds),
      camera([-12.4 + pace * seconds, 1.05, 3.4], [-11.4 + pace * seconds, 1.15, -6], seconds, "linear"),
      ...beads.map((time, index) => sequence(wait(time + 0.02), grow(`bead-${index}`, 1, 0.05))),
    ]));
