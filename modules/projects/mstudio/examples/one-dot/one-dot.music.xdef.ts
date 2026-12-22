import { defineMusic } from "omui/define";

export default defineMusic({
  doc: `The score of the film One dot: 100 beats a minute, a bar every 2.4 s, twelve bars for its 28.95 s. A minor,
no drums: a sine pad while the letters stand alone, a cold arpeggio with the dot that goes round, the whole harmony
over the sea of points, nothing but a rising noise while time runs back, and an open C major under the last word.
What strikes (the dot landing, a touch) is not here: those are cues on their exact frames (one-dot.video.xdef.ts).`,
  name: "one-dot",
  tempo: 100,
  meter: [4, 4],
  gain: 0.55,

  patches: {
    glass_pad: {
      base: "pad",
      osc: { wave: "saw", unison: 5, detune: 18, spread: 0.9 },
      amp: { attack: 1.2, decay: 2, sustain: 0.85, release: 1.6 },
      filter: { cutoff: 1100, envelope: 1.4, attack: 1.6, decay: 3, sustain: 0.6, release: 1.6 },
    },

    sine_pad: {
      engine: "analog",
      gain: 0.2,
      osc: { wave: "triangle", unison: 3, detune: 6, spread: 0.7 },
      amp: { attack: 1.8, decay: 2, sustain: 0.9, release: 2.2 },
      filter: { kind: "lowpass", cutoff: 1800, q: 0.6 },
    },

    cold_arp: {
      base: "fm_pluck",
      fm: { ratio: 3, index: 2.2, decay: 0.09 },
      amp: { decay: 0.35, release: 0.15 },
    },

    riser: {
      engine: "analog",
      osc: { wave: "noise" },
      amp: { attack: 3.6, decay: 1, sustain: 1, release: 0.05 },
      filter: { kind: "bandpass", cutoff: 400, q: 1.4, envelope: 4.5, attack: 3.8, decay: 1, sustain: 1, release: 0.05 },
      gain: 0.5,
    },
  },

  instruments: {
    pads: { patch: "glass_pad", bus: "pads", gain: 0.42, legato: 1, voices: 10, sends: { space: 0.35 } },
    air: { patch: "sine_pad", bus: "pads", gain: 0.5, legato: 1, voices: 6, sends: { space: 0.5 } },
    arp: { patch: "cold_arp", gain: 0.42, pan: -0.15, humanize: 0.15, voices: 8, sends: { echo: 0.3, space: 0.25 } },
    sub: { patch: "sub_bass", bus: "low", gain: 0.7, legato: 1, voices: 2 },
    riser: { patch: "riser", gain: 0.3, legato: 1, voices: 1, sends: { space: 0.4 } },
  },

  buses: {
    space: { effects: [{ kind: "reverb", size: 0.9, damping: 0.35, predelay: 0.02, wet: 1, dry: 0 }, { kind: "highpass", cutoff: 220 }] },
    echo: { effects: [{ kind: "echo", beats: 0.75, feedback: 0.4, pingpong: true, wet: 1, dry: 0 }, { kind: "highpass", cutoff: 400 }, { kind: "lowpass", cutoff: 6500 }] },
    pads: { effects: [{ kind: "chorus", delay: 0.014, depth: 0.004, rate: 0.25, wet: 0.4 }] },
    low: {},
  },

  patterns: {
    // Am9 | Fmaj7 | Cadd9 | G6
    air_open: { instrument: "air", step: "1/1", notes: "E5+A5 | C5+E5" },
    sub_open: { instrument: "sub", step: "1/1", notes: ". | F1" },
    pads_main: { instrument: "pads", step: "1/1", notes: "A3+C4+E4+B4 | F3+A3+C4+E4 | C3+G3+D4+E4 | G3+B3+D4+E4" },
    sub_main: { instrument: "sub", step: "1/1", notes: "A1 | F1 | C2 | G1" },
    // The dot goes round: a figure that turns, eight to the bar, then sixteen over the sea.
    arp_round: {
      instrument: "arp",
      step: "1/8",
      notes: `A4! E5 B5 E5 C5 E5 B5 E5 |
F4! C5 E5 C5 A4 C5 E5 C5 |
C5! G5 D6 G5 E5 G5 D6 G5 |
G4! D5 E5 D5 B4 D5 F#5 D5 |
`,
    },
    arp_sea: {
      instrument: "arp",
      step: "1/16",
      notes: `A4! C5 E5 B5 A5 E5 C5 E5 A4! C5 E5 B5 A5 E5 C5 E5 |
F4! A4 C5 E5 F5 E5 C5 A4 F4! A4 C5 E5 F5 E5 C5 A4 |
C5! E5 G5 D6 E6 D6 G5 E5 C5! E5 G5 D6 E6 D6 G5 E5 |
`,
    },
    air_moment: { instrument: "air", step: "1/1", notes: "E5+B5 | E5+B5" },
    sub_moment: { instrument: "sub", step: "1/1", notes: "A1 | ." },
    rise: { instrument: "riser", step: "1/16", notes: "A4:16" },
    // Fmaj7 to C major, let go of before the last frame.
    pads_end: { instrument: "pads", step: "1/4", notes: "F3+A3+C4+E4:4 | C3+G3+D4+E4:2 . ." },
    air_end: { instrument: "air", step: "1/4", notes: "C5+A5:4 | E5+G5+D6:2 . ." },
    sub_end: { instrument: "sub", step: "1/4", notes: "F1:4 | C2:2 . ." },
    arp_end: { instrument: "arp", step: "1/8", notes: "F4! C5 E5 A5 E5 C5 A4 C5 | C5! G5 D6 E6 G6:4! |" },
  },

  sections: {
    letters: { bars: 2, layers: [{ pattern: "air_open" }, { pattern: "sub_open" }] },
    round: { bars: 3, layers: [{ pattern: "pads_main", times: 1 }, { pattern: "arp_round", times: 1 }, { pattern: "sub_main", times: 1 }] },
    sea: { bars: 3, layers: [{ pattern: "pads_main", times: 1 }, { pattern: "arp_sea" }, { pattern: "sub_main", times: 1 }] },
    moment: { bars: 2, layers: [{ pattern: "air_moment" }, { pattern: "sub_moment" }, { pattern: "rise", at: 1 }] },
    end: { bars: 2, layers: [{ pattern: "pads_end" }, { pattern: "air_end" }, { pattern: "sub_end" }, { pattern: "arp_end" }] },
    rest: { bars: 1, layers: [] },
  },

  arrangement: { intro: ["letters", "round", "sea", "moment", "end"], loop: ["rest"] },
});
