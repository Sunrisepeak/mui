// What is heard in One Dot beside its music. The light has a voice, a bell; everything pitched is of the music's notes
// (E♭ major: E♭ F G B♭ C). When each is heard is said in film.ts.
import { sounds, type SoundLayer } from "meng/audio";

const Eb2 = 77.78, Bb4 = 466.16, Eb5 = 622.25, Bb5 = 932.33, Eb6 = 1244.5, F6 = 1396.9, Bb6 = 1864.7;
const rings = (length: number) => ({ attack: 0.002, decay: length - 0.06, sustain: 0, release: 0.05 });
const swells = (length: number, until: number) => ({ attack: until, decay: length - until - 0.05, sustain: 0, release: 0.05 });
/** The light's voice at a pitch: a bell, its octave and its twelfth, dying one after another. */
const bell = (pitch: number, length: number, gain: number): SoundLayer[] => [
  { wave: "sine", length, pitch, envelope: rings(length), gain },
  { wave: "sine", length: length * 0.6, pitch: pitch * 2, envelope: rings(length * 0.6), gain: gain * 0.35, pan: 0.2 },
  { wave: "sine", length: length * 0.35, pitch: pitch * 3, envelope: rings(length * 0.35), gain: gain * 0.16, pan: -0.25 },
];
const air = (length: number, until: number, cutoff: number | [number, number], gain: number, seed: number, q = 0.9): SoundLayer => ({
  wave: "noise", length, envelope: swells(length, until), filter: { kind: "bandpass", cutoff, q }, gain, seed,
});

export const bank = sounds({
  // It comes down out of the dark, its pitch with it.
  falls: {
    layers: [
      { wave: "sine", length: 1.8, pitch: [Bb6, Bb4], envelope: { attack: 1.5, decay: 0.25, sustain: 0, release: 0.05 }, gain: 0.05 },
      air(1.8, 1.6, [5200, 900], 0.1, 3, 2.4),
    ],
  },
  // It strikes the water: a blow, the splash, its voice.
  strikes: {
    layers: [
      { wave: "sine", length: 1.4, pitch: [Eb2 * 1.6, Eb2 / 2], envelope: { attack: 0.002, decay: 1.3, sustain: 0, release: 0.05 }, gain: 0.6 },
      { wave: "noise", length: 0.9, envelope: { attack: 0.002, decay: 0.85, sustain: 0, release: 0.04 }, filter: { kind: "lowpass", cutoff: [5200, 300], q: 0.7 }, gain: 0.26, seed: 7 },
      ...bell(Bb5, 2.6, 0.13),
    ],
  },
  // Grains gather into someone.
  gathers: { layers: [air(3.2, 2.2, [700, 4200], 0.13, 19, 1.6), air(3.2, 2.5, [2400, 7800], 0.05, 23, 2)] },
  // It draws back, quick and small; and comes to rest in a palm.
  shies: { layers: [{ wave: "sine", length: 0.4, pitch: [Eb6, Bb6], envelope: rings(0.4), gain: 0.1 }, air(0.35, 0.08, [2500, 6000], 0.07, 29)] },
  rests: { layers: bell(Bb5, 3, 0.16) },
  // A foot on the water.
  step: {
    layers: [
      { wave: "sine", length: 0.11, pitch: [380, 720], envelope: { attack: 0.003, decay: 0.1, sustain: 0, release: 0.005 }, gain: 0.09 },
      { wave: "noise", length: 0.16, envelope: { attack: 0.002, decay: 0.15, sustain: 0, release: 0.005 }, filter: { kind: "bandpass", cutoff: [2600, 900], q: 0.8 }, gain: 0.09, seed: 31 },
    ],
  },
  // The same foot from far away: less of what is bright, a breath longer.
  step_far: {
    layers: [
      { wave: "sine", length: 0.13, pitch: [330, 560], envelope: { attack: 0.006, decay: 0.12, sustain: 0, release: 0.005 }, gain: 0.08 },
      { wave: "noise", length: 0.2, envelope: { attack: 0.006, decay: 0.19, sustain: 0, release: 0.005 }, filter: { kind: "bandpass", cutoff: [1300, 500], q: 0.8 }, gain: 0.1, seed: 31 },
    ],
  },
  // What is missing: the ground of the sound gives way.
  dark: {
    layers: [
      { wave: "saw", length: 2.8, pitch: [Eb2, Eb2 * 0.75], envelope: { attack: 0.05, decay: 2.6, sustain: 0, release: 0.1 }, filter: { kind: "lowpass", cutoff: [420, 70], q: 0.8 }, gain: 0.28 },
      { wave: "sine", length: 2.8, pitch: [Eb2 / 2, Eb2 * 0.375], envelope: { attack: 0.01, decay: 2.7, sustain: 0, release: 0.08 }, gain: 0.5 },
    ],
  },
  // It leaves the hand; it is on its way, alone.
  leaves: { layers: [air(0.8, 0.12, [500, 5200], 0.34, 37, 1.1), { wave: "sine", length: 0.7, pitch: [Bb4, Bb6], envelope: rings(0.7), gain: 0.06 }] },
  soars: {
    layers: [
      { wave: "sine", length: 3.5, pitch: [Bb5, Bb5 * 1.5], envelope: swells(3.5, 3.1), gain: 0.05, pan: -0.3 },
      { wave: "sine", length: 3.5, pitch: [Eb6, Bb6], envelope: swells(3.5, 3.2), gain: 0.035, pan: 0.3 },
      air(3.5, 3.3, [500, 5200], 0.07, 41, 1.4),
    ],
  },
  // It is where it belongs.
  lands: {
    layers: [
      { wave: "sine", length: 2.6, pitch: [Eb2 * 2, Eb2 / 2], envelope: { attack: 0.002, decay: 2.5, sustain: 0, release: 0.05 }, drive: 0.4, gain: 0.8 },
      { wave: "noise", length: 2.2, envelope: { attack: 0.002, decay: 2.1, sustain: 0, release: 0.05 }, filter: { kind: "lowpass", cutoff: [9000, 200], q: 0.7 }, gain: 0.36, seed: 43 },
      ...bell(Bb5, 3.6, 0.2),
      ...bell(F6, 3, 0.07),
    ],
  },
  // A letter lights: its cues raise it, a note a letter.
  letter: { layers: bell(Eb5, 1.8, 0.13) },
  // Someone is grains again, and the wind has them.
  scatters: { layers: [air(2.6, 0.5, [5200, 700], 0.2, 47, 1.2), air(2, 0.25, [9000, 3000], 0.06, 53, 2)] },
});
