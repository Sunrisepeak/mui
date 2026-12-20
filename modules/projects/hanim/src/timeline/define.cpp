// The declarations of "hanim/define" (hanim.timeline:define).
module hanim.timeline;

import std;

namespace hanim::timeline {

std::string_view define_types() {
    return R"ts(// hanim/define — hanim's data formats written as TypeScript data modules
// (D-139, D-209): a timeline. A module's default export is one define call,
// evaluated to the JSON hanim reads.

/** What a define call makes: the document of one kind, evaluated to JSON. */
export interface Defined<Kind extends string> {
    readonly kind: Kind;
}

// ── timelines (hanim.timeline) ─────────────────────────────────────────

/** A time: "90f" (frames), "1.5s", "250ms", "123fl" (flicks), or a number of seconds. */
export type Time = string | number;
/** A key of a property: [time, value], or [time, value, ease] ("out_cubic", "cubic-bezier(…)", "hold"). */
export type Key = [Time, number] | [Time, number, string];
export interface Clip {
    name?: string;
    /** What it shows or plays: a file, "shot:<name>", "line:<id>" … */
    source?: string;
    at?: Time;
    length: Time;
    /** Where in its source it begins. */
    in?: Time;
    speed?: number;
    level?: number;
    fade?: { in?: Time; out?: Time; ease?: string };
    properties?: { name: string; keys: Key[] }[];
    doc?: string;
}
export interface Track {
    name?: string;
    kind?: "video" | "audio" | "animation" | "events";
    muted?: boolean;
    clips?: Clip[];
    doc?: string;
}
export interface Timeline {
    doc?: string;
    name?: string;
    /** Frames a second, or "30000/1001". */
    rate?: number | string;
    sample_rate?: number;
    /** [width, height]. */
    size?: [number, number];
    markers?: { at: Time; name: string }[];
    tracks?: Track[];
}
/** `export default defineTimeline({ name: "promo", rate: 60, tracks: [{ name: "picture", kind: "video", clips: […] }] })`. */
export declare function defineTimeline(timeline: Timeline): Defined<"timeline">;
)ts";
}

}  // namespace hanim::timeline
