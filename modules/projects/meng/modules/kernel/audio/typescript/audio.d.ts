// "meng/audio" (meng.audio): music and sounds made in code (D-421).
//
//     import { music, sounds } from "meng/audio";
//     export const theme = music({ tempo: 128, instruments: {…}, patterns: {…}, sections: {…}, arrangement: { loop: ["a"] } });
//     export const hits = sounds({ hit: { layers: [{ wave: "noise", length: 0.1 }] } });

/** What a function of content makes: a value of one kind, which other content may hold and a tool draws, plays or writes. */
export interface Content<Kind extends string> {
    readonly kind: Kind;
}

// ── sounds ──

/** A number, or [from, to] over the layer's length. */
export type Glide = number | [number, number];
/** One source of a sound: an oscillator, noise or a recording, shaped. */
export interface SoundLayer {
    wave?: "sine" | "triangle" | "square" | "saw" | "noise" | "recording";
    /** Seconds after the sound starts. */
    at?: number;
    /** Seconds. */
    length?: number;
    /** Hz. */
    pitch?: Glide;
    envelope?: { attack?: number; hold?: number; decay?: number; sustain?: number; release?: number };
    filter?: { kind?: "lowpass" | "highpass" | "bandpass"; cutoff?: Glide; q?: number };
    gain?: number;
    pan?: number;
    drive?: number;
    seed?: number;
    /** A recording's layer: its name, and its speed (1: as recorded). */
    recording?: string;
    speed?: Glide;
    doc?: string;
    name?: string;
}
export interface Sound {
    gain?: number;
    bus?: string;
    layers: SoundLayer[];
    doc?: string;
}
/** A bank of sounds, each by its name. */
export declare function sounds(sounds: { [name: string]: Sound }): Content<"sound">;

// ── music ──

export interface Adsr {
    attack?: number;
    decay?: number;
    sustain?: number;
    release?: number;
}
/** How an instrument sounds: a built-in patch shaded (`base`), or an engine's own. */
export interface Patch {
    base?: string;
    engine?: "analog" | "fm" | "pluck" | "drum";
    gain?: number;
    glide?: number;
    drive?: number;
    amp?: Adsr;
    osc?: { wave?: "sine" | "triangle" | "square" | "saw" | "noise"; unison?: number; detune?: number; spread?: number; width?: number; pwm?: number; pwm_rate?: number; sub?: number; noise?: number };
    fm?: { ratio?: number; index?: number; sustain?: number; decay?: number; feedback?: number };
    pluck?: { brightness?: number; decay?: number; pick?: number };
    drum?: { tone?: number; pitch?: number; from?: number; sweep?: number; decay?: number; modes?: number; noise?: number; noise_decay?: number; metal?: number; click?: number; bursts?: number };
    filter?: Adsr & { kind?: "none" | "lowpass" | "highpass" | "bandpass"; cutoff?: number; q?: number; envelope?: number; keytrack?: number };
    vibrato?: { depth?: number; rate?: number; delay?: number };
    doc?: string;
}
export interface Instrument {
    patch: string;
    bus?: string;
    gain?: number;
    pan?: number;
    legato?: number;
    humanize?: number;
    transpose?: number;
    voices?: number;
    /** A level for each bus it sends to. */
    sends?: { [bus: string]: number };
    /** Open (`x`) and shut (`.`) sixteenths. */
    gate?: string;
    choke?: string;
    doc?: string;
}
export type MusicEffect =
    | { kind: "lowpass" | "highpass" | "bandpass"; cutoff?: number; q?: number; wet?: number; dry?: number }
    | { kind: "echo"; time?: number; beats?: number; feedback?: number; pingpong?: boolean; wet?: number; dry?: number }
    | { kind: "reverb"; size?: number; damping?: number; width?: number; predelay?: number; wet?: number; dry?: number }
    | { kind: "chorus"; delay?: number; depth?: number; rate?: number; voices?: number; wet?: number; dry?: number };
export interface Bus {
    to?: string;
    gain?: number;
    effects?: MusicEffect[];
    /** Ducked under another bus (a kick under the bass). */
    duck?: { key: string; depth?: number; threshold?: number; attack?: number; release?: number };
    doc?: string;
}
/** Notes as text ("D5 . F5 G5 | A5:2"), or a lane of steps an instrument ("x...x..."). */
export interface Pattern {
    instrument?: string;
    notes?: string;
    lanes?: { [instrument: string]: string };
    /** A note: "1/16", "1/12" (triplets) … */
    step?: string;
    swing?: number;
    doc?: string;
}
export interface MusicLayer {
    pattern: string;
    instrument?: string;
    /** It plays while the intensity is in [from, to). */
    intensity?: [number, number];
    at?: number;
    times?: number;
    transpose?: number;
    gain?: number;
}
export interface Section {
    bars: number;
    layers?: MusicLayer[];
    doc?: string;
}
export interface Music {
    doc?: string;
    name?: string;
    /** Beats a minute. */
    tempo?: number;
    /** [beats in a bar, the beat's note]. */
    meter?: [number, number];
    gain?: number;
    patches?: { [name: string]: Patch };
    instruments?: { [name: string]: Instrument };
    buses?: { [name: string]: Bus };
    patterns?: { [name: string]: Pattern };
    sections?: { [name: string]: Section };
    arrangement: { intro?: string[]; loop: string[]; outro?: string[] };
}
/** A piece. */
export declare function music(piece: Music): Content<"music">;
