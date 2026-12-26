// What the acts of participants sound like in a film (`mstudio work film --sound acts`): the names the theme's table of
// motions gives them (omui's default_acts, `ActMotion::sound`), each short, quiet and dry, all of one key (D major), of
// struck partials and filtered noise, so that a hand is heard at work and nothing beeps. Each tells its act.
import { sounds, type SoundLayer } from "meng/audio";

const D3 = 146.83, A3 = 220, D4 = 293.66, A4 = 440, D5 = 587.33, Fs5 = 739.99, A5 = 880, D6 = 1174.66;

/** A partial struck: at once, gone by `length`. */
const struck = (pitch: number | [number, number], length: number, gain: number, at = 0): SoundLayer => ({
  wave: "sine", at, length, pitch, envelope: { attack: 0.0015, decay: length - 0.008, sustain: 0, release: 0.005 }, gain,
});
/** Something of wood or glass struck: its note and two partials that are no overtones of it, dying sooner. */
const mode = (pitch: number, length: number, gain: number, at = 0): SoundLayer[] => [
  struck(pitch, length, gain, at), struck(pitch * 2.76, length * 0.45, gain * 0.3, at), struck(pitch * 5.4, length * 0.22, gain * 0.12, at),
];
/** A touch of a surface: a breath of noise about `cutoff`. */
const touch = (length: number, cutoff: number, gain: number, seed: number, q = 1.4, at = 0): SoundLayer => ({
  wave: "noise", at, length, envelope: { attack: 0.0004, decay: length - 0.003, sustain: 0, release: 0.002 }, filter: { kind: "bandpass", cutoff, q }, gain, seed,
});

export default sounds({
  // A finger on glass.
  press: { layers: [touch(0.018, 2600, 0.14, 3), ...mode(D5, 0.08, 0.1)] },
  // A frame drawn out: air going up, and the corner it stops at.
  draw: {
    layers: [
      { wave: "noise", length: 0.2, envelope: { attack: 0.13, decay: 0.05, sustain: 0, release: 0.02 }, filter: { kind: "bandpass", cutoff: [800, 3400], q: 2.2 }, gain: 0.12, seed: 5 },
      struck(A5, 0.07, 0.05, 0.16),
    ],
  },
  // A frame let go: air falling away.
  let_go: {
    layers: [
      { wave: "noise", length: 0.18, envelope: { attack: 0.008, decay: 0.16, sustain: 0, release: 0.01 }, filter: { kind: "bandpass", cutoff: [3200, 600], q: 1.8 }, gain: 0.11, seed: 7 },
      struck([A4, D4], 0.12, 0.05),
    ],
  },
  // A carried thing set down: its weight, then the wood under it.
  set_down: {
    layers: [
      struck([A3 * 1.2, D3], 0.14, 0.17),
      { wave: "noise", length: 0.05, envelope: { attack: 0.001, decay: 0.045, sustain: 0, release: 0.003 }, filter: { kind: "lowpass", cutoff: [1400, 300], q: 0.8 }, gain: 0.11, seed: 11 },
      ...mode(A3, 0.09, 0.07, 0.004),
    ],
  },
  // A value changed: the smallest of them.
  tick: { layers: [touch(0.008, 6200, 0.12, 13, 3), struck(D6, 0.032, 0.09)] },
  // The same backwards: it swells to where the tick began, and stops.
  untick: {
    layers: [
      { wave: "sine", length: 0.06, pitch: D6, envelope: { attack: 0.055, decay: 0, sustain: 1, release: 0.004 }, gain: 0.07 },
      { wave: "noise", at: 0.046, length: 0.014, envelope: { attack: 0.011, decay: 0, sustain: 1, release: 0.002 }, filter: { kind: "bandpass", cutoff: 6200, q: 3 }, gain: 0.12, seed: 13 },
    ],
  },
  // A refusal: two knocks, low.
  knock: {
    layers: [
      ...mode(D3, 0.08, 0.2), touch(0.02, 420, 0.22, 17, 0.9),
      ...mode(D3, 0.09, 0.17, 0.11), touch(0.02, 420, 0.18, 19, 0.9, 0.11),
    ],
  },
  // A question: two notes going up.
  ask: { layers: [...mode(Fs5, 0.11, 0.09), ...mode(A5, 0.15, 0.09, 0.09)] },
  // Words: a soft one, no edge to it.
  word: {
    layers: [
      { wave: "sine", length: 0.16, pitch: D5, envelope: { attack: 0.03, decay: 0.12, sustain: 0, release: 0.01 }, gain: 0.07 },
      { wave: "sine", length: 0.13, pitch: Fs5, envelope: { attack: 0.04, decay: 0.08, sustain: 0, release: 0.01 }, gain: 0.03 },
      { wave: "noise", length: 0.1, envelope: { attack: 0.025, decay: 0.07, sustain: 0, release: 0.005 }, filter: { kind: "bandpass", cutoff: 1300, q: 1.2 }, gain: 0.05, seed: 23 },
    ],
  },
});
