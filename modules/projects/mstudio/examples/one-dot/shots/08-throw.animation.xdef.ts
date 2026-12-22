// It bends, and gives the light away. Every sound stops.
import { defineAnimation, type Vec3 } from "hanim/define";
import { BAR, BARS, DOT, SOFT, STEM, beside, camera, figure, grains, move, sea, sequence, shot, spark, water, word } from "./stage";

const here: Vec3 = [STEM.x - 0.3, 0, -22.4], seconds = BARS.throw * BAR;
const by = (right: number, up: number, ahead: number) => beside(here, 176, [right, up, ahead]);
const ways: [number, Vec3, string][] = [[0.55, [0.12, 1.28, 0.42], "in_out_sine"], [0.6, [0.18, 0.72, 0.48], "in_out_cubic"], [0.3, [0.18, 0.7, 0.46], "linear"], [0.27, [0.05, 2, 0.42], "in_quad"]];
export default defineAnimation(
  shot(seconds, { at: [STEM.x + 3.4, 0.5, -20.6], look: [STEM.x - 0.1, 1.45, -22.6], fov: 46 },
    [sea("sea", { count: 120000, light: 0.16, x: [-30, 30], z: [-50, 0] }), water, ...word(),
      figure(here, 176, {
        plays: [{ clip: "Idle_Loop" }, { clip: "Crouch_Idle_Loop", start: 0.55, fade: 0.55 }, { clip: "Idle_Loop", start: 1.45, fade: 0.24 }],
        reaches: [{ name: "hold", joint: "hand_r", to: "palm", mix: 1 }, { name: "both", joint: "hand_l", to: "palm", mix: 0.9, until: 1.8, fade: 0.3 }],
        looks: [{ name: "up", joint: "Head", joints: 3, at: DOT, mix: 0.8 }],
      }),
      grains(0.26, { character: "one" }, 40000), spark(by(0.1, 1.25, 0.42), 7, 12),
      { id: "palm", mesh: { sphere: 0.001 }, hidden: true, at: by(0.1, 1.17, 0.4) }],
    [
      sequence(...ways.map(([time, [right, up, ahead], ease]) => move("dot", by(right, up, ahead), time, ease)), move("dot", by(0.02, 2.12, 0.44), 0.03), move("dot", [STEM.x, 16, -26.4], 1.9, "out_cubic")),
      sequence(...ways.map(([time, [right, up, ahead], ease]) => move("palm", by(right, up - 0.09, ahead - 0.03), time, ease)), move("palm", by(0.1, 2, 0.4), 0.4, "out_quad"), move("palm", by(0.24, 1.5, 0.4), 1.2, "in_out_sine")),
      sequence(camera([STEM.x + 3, 0.42, -20.4], [STEM.x - 0.1, 1.5, -22.6], 1.62), camera([STEM.x + 2.7, 0.36, -20.1], [STEM.x - 0.1, 9.5, -25.8], seconds - 1.62, "out_cubic")),
    ], { ...SOFT, strength: 1.4 }));
