// The light is failing, and with it the one it is lent to. It walks; it runs.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, beside, camera, colour, each_frame, figure, grains, move, sea, sequence, shot, spark, wait, water, word } from "./stage";

const seconds = BARS.run * BAR, from: Vec3 = [-26, 0, -14], jogs = 0.7, sprints = 2.2;
// How far it has gone: the camera's and the light's to follow; its feet decide it (walk 0.94, jog 5.5, sprint 8 metres a second).
const speed = (time: number) => (time < jogs ? 0.94 : time < sprints ? 0.94 + 4.56 * Math.min(1, (time - jogs) / 0.6) : 5.5 + 2.5 * Math.min(1, (time - sprints) / 0.6));
const gone = (time: number) => {
  const parts = Math.max(1, Math.floor(time * 96));
  return Array.from({ length: parts }, (_, index) => speed(((index + 0.5) * time) / parts)).reduce((sum, one) => sum + one, 0) * (time / parts);
};
const carried = (time: number): Vec3 => {
  const [x, y, z] = beside([from[0] + gone(time), 0, from[2]], 90, [0.26, 1.28, 0.42]);
  return [x, y + 0.05 * Math.sin(time * 17), z];
};
// Held in the hand of someone who runs beside.
const held = (rate: number, phase: number) => 0.035 * Math.sin(rate * phase) + 0.02 * Math.sin(rate * 2.7 * phase + 2);
const eye = (time: number): [Vec3, Vec3] => {
  const x = from[0] + gone(time), along = time / seconds;
  return [[x + 1.7 - 1.5 * along + 0.35 * Math.sin(time * 2.1) + held(9, time), 0.72 + held(11, time + 1), -9.2 - 0.5 * along + held(7, time + 2)], [x + 0.5, 1.15 + 1.4 * held(8, time + 3), -14]];
};
const flicker: [number, string][] = [[0, "#ff8a3d"], [0.4, "#7a3a18"], [0.55, "#ff8a3d"], [1.3, "#5a2a12"], [1.45, "#d9702f"], [2.4, "#401d0c"], [2.6, "#a8541f"], [3.6, "#33170a"], [4.6, "#5a2a12"]];
export default defineAnimation(
  shot(seconds, { at: eye(0)[0], look: eye(0)[1], fov: 44 },
    [sea("sea", { count: 180000, x: [-50, 30], z: [-60, 2] }), water, ...word(),
      figure(from, 90, {
        plays: [{ clip: "Idle_Loop" }, { clip: "Idle_Lantern_Loop", on: "spine_01", mix: 0.55 }],
        goes: [{ to: [40, from[2]], start: 0, gait: "Walk_Loop" }, { to: [40, from[2]], start: jogs, gait: "Jog_Fwd_Loop" }, { to: [40, from[2]], start: sprints, gait: "Sprint_Loop" }],
        reaches: [{ name: "carry", joint: "hand_r", to: "dot", mix: 0.85 }],
      }),
      grains(0.26), spark(carried(0), 6, 8, 0.06)],
    [
      each_frame(seconds, (now, next) => move("dot", carried(next), next - now)),
      each_frame(seconds, (now, next) => camera(...eye(next), next - now, "linear")),
      ...flicker.map(([time, to]) => sequence(wait(time + 0.01), colour("dot", to, 0.12))),
    ]));
