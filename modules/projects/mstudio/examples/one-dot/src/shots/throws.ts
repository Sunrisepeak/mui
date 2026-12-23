// It bends, and gives the light away. Every sound stops. (The next shot takes the light over while it rises.)
import { animation, type Vec3 } from "hanim";
import { BAR, BARS, DEEP_NIGHT, DOT, SOFT, STEM, figure, grains, hand, sea, sequence, shot, spark, wait, water, word } from "../stage";

const here: Vec3 = [STEM.x - 0.3, 0, -21.6], seconds = BARS.throws * BAR;
const swings = 2.3;
/** When it leaves the hand: where the clip's hand is open and fastest. */
export const leaves = swings + 0.31;
export const throws = animation(
  // Low before the stone, looking up past the one who throws; the camera's eye goes with the light when it leaves.
  shot(seconds, { at: [STEM.x + 2.6, 0.45, -18.6], look: { node: "one", plus: [0, 1.25, 0] }, fov: 44, hand: { amount: 0.012, rate: 1.1 } },
    [sea("sea", { count: 120000, light: 0.16, x: [-30, 30], z: [-50, 0] }), water, ...word(),
      figure(here, 176, {
        plays: [{ clip: "Idle_Lantern_Loop" }, { clip: "Crouch_Idle_Loop", start: 0.8, fade: 0.7 }, { clip: "OverhandThrow", start: swings, fade: 0.12, loop: false }, { clip: "Idle_Loop", start: swings + 1.25, fade: 0.5 }],
        looks: [{ name: "up", joint: "Head", joints: 4, at: DOT, mix: 0.85 }],
        hands: [{ hand: "hand_r", curl: 0.45, until: leaves, fade: 0.05 }],
      }),
      grains(0.26, { character: "one" }, 60000), { ...spark([0, 0, 0], 9, 16), at: { node: "one", joint: "hand_r", plus: [0, 0.09, 0], turned: true } }],
    [
      sequence(wait(leaves), { do: "place_to", node: "dot", to: [STEM.x - 0.4, 11.2, STEM.front + 1.5], duration: 1.35, ease: "out_sine" }),
      sequence(wait(leaves - 0.05), { do: "camera_to", look: { node: "dot", lag: 0.12 }, duration: 0.5, ease: "in_out_sine" }),
      sequence(wait(leaves + 0.2), { do: "camera_to", fov: 27, duration: 1.4, ease: "in_out_sine" }),
      sequence(wait(leaves), hand(0.05, 2.6, 0.2), hand(0.006, 0.6, 1)),
    ], { light: { ...SOFT, strength: 1.4 }, sky: DEEP_NIGHT }));
