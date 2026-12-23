// "meng/video" (meng.video): a film made in code (D-421).
//
//     import { film } from "meng/video";
//     import { fall } from "./shots/fall";                    // an animation, made in its own module
//     export default film({ size: [1920, 804], fps: 24, cut: [fall, { animation: wake, seconds: 4, dissolve: 0.5 }] });

/** What a function of content makes: a value of one kind, which other content may hold and a tool draws, plays or writes. */
export interface Content<Kind extends string> {
    readonly kind: Kind;
}

/** A film: its size, rate and length, where its frames come from, its sound track. */
export interface Film {
    doc?: string;
    /** [width, height], in pixels. */
    size?: [number, number];
    /** Frames a second, or "30000/1001". */
    fps?: number | string;
    seconds?: number;
    frames?: number;
    from?:
        | { card: "sync" }
        | { png: string }
        | { view: string }
        | { animation: string | Content<"animation"> };
    /** Its shots, one after another: an animation, whole; or part of it, from `start`, `seconds` long, come to through `dissolve` seconds. */
    cut?: (Content<"animation"> | { animation: string | Content<"animation">; seconds?: number; start?: number; dissolve?: number })[];
    audio?: {
        rate?: number;
        /** A piece ("meng/audio"), or the file of one. */
        music?: string | Content<"music">;
        /** One number, or from a time on. */
        intensity?: number | { at: number; value: number }[];
        /** A bank ("meng/audio"), or the file of one. */
        sounds?: string | Content<"sound">;
        recordings?: { [name: string]: string };
        /** Recordings laid under the film (a WAV, or a WebM's Opus): from `from` to `to` in each, heard from `at` on. */
        laid?: { file: string; at?: number; from?: number; to?: number; gain?: number; fade_in?: number; fade_out?: number }[];
        /** What the sounds are heard through, in order: a room, an echo, a filter. */
        effects?: { kind: "lowpass" | "highpass" | "bandpass" | "echo" | "reverb" | "chorus"; [setting: string]: number | boolean | string }[];
        /** A sound on a frame's first sample, or at a time (seconds): one of `frame` and `at`. */
        cues?: { sound: string; frame?: number; at?: number; gain?: number; pan?: number; pitch?: number }[];
        /** The sync card's. */
        beeps?: boolean;
        doc?: string;
    };
}
/** A film. */
export declare function film(film: Film): Content<"video">;
