// What the film One dot sounds like where something strikes: pitched in its score's A minor, each played on its frame's
// first sample (one-dot.video.xdef.ts).
import { defineSound } from "omui/define";

export default defineSound({
  // The dot lands: a bell-like A over a low thump.
  sting: {
    layers: [
      {
        wave: "sine",
        length: 1.8,
        pitch: 880,
        envelope: { attack: 0.001, decay: 1.7, sustain: 0, release: 0.08 },
        gain: 0.2,
      },
      {
        wave: "sine",
        length: 1.2,
        pitch: 2637,
        envelope: { attack: 0.001, decay: 1.1, sustain: 0, release: 0.08 },
        gain: 0.07,
        pan: -0.25,
      },
      {
        wave: "sine",
        length: 0.35,
        pitch: [120, 45],
        envelope: { attack: 0.001, decay: 0.33, sustain: 0, release: 0.02 },
        gain: 0.45,
      },
    ],
  },

  // A thing that crosses the stage: filtered noise sweeping up and away.
  whoosh: {
    layers: [
      {
        wave: "noise",
        length: 0.9,
        envelope: { attack: 0.35, decay: 0.5, sustain: 0, release: 0.05 },
        filter: { kind: "bandpass", cutoff: [300, 3200], q: 1.2 },
        gain: 0.42,
        seed: 11,
      },
    ],
  },

  // A letter comes: a soft tick.
  tick: {
    layers: [
      {
        wave: "noise",
        length: 0.025,
        envelope: { attack: 0.0005, decay: 0.022, sustain: 0, release: 0.002 },
        filter: { kind: "bandpass", cutoff: 3200, q: 1.6 },
        gain: 0.14,
        seed: 5,
      },
      {
        wave: "triangle",
        length: 0.02,
        pitch: 1100,
        envelope: { attack: 0.0005, decay: 0.018, sustain: 0, release: 0.002 },
        gain: 0.05,
      },
    ],
  },

  // One thing turning into another: a swept chime.
  morph: {
    layers: [
      {
        wave: "noise",
        length: 0.45,
        envelope: { attack: 0.12, decay: 0.3, sustain: 0, release: 0.03 },
        filter: { kind: "bandpass", cutoff: [5200, 900], q: 2.2 },
        gain: 0.3,
        seed: 17,
      },
      {
        wave: "sine",
        length: 0.6,
        pitch: [1319, 1760],
        envelope: { attack: 0.004, decay: 0.55, sustain: 0, release: 0.04 },
        gain: 0.1,
      },
    ],
  },

  // Time running back: a whine falling through the second.
  tape: {
    layers: [
      {
        wave: "saw",
        length: 1.0,
        pitch: [1400, 220],
        envelope: { attack: 0.02, decay: 0.95, sustain: 0, release: 0.03 },
        filter: { kind: "bandpass", cutoff: [2600, 500], q: 1.5 },
        gain: 0.12,
      },
      {
        wave: "noise",
        length: 1.0,
        envelope: { attack: 0.05, decay: 0.9, sustain: 0, release: 0.05 },
        filter: { kind: "highpass", cutoff: 2500, q: 0.7 },
        gain: 0.1,
        seed: 37,
      },
    ],
  },

  // The dot seated: a pure A6 with its octave, and a long tail.
  ping: {
    layers: [
      {
        wave: "sine",
        length: 1.6,
        pitch: 1760,
        envelope: { attack: 0.002, decay: 1.55, sustain: 0, release: 0.05 },
        gain: 0.32,
      },
      {
        wave: "sine",
        length: 0.9,
        pitch: 3520,
        envelope: { attack: 0.001, decay: 0.85, sustain: 0, release: 0.05 },
        gain: 0.08,
        pan: 0.2,
      },
    ],
  },
});
