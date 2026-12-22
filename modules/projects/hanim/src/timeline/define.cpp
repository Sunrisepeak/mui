// The declarations of "hanim/define" (hanim.timeline:define).
module hanim.timeline;

import std;

namespace hanim::timeline {

std::string_view define_types() {
    return R"ts(// hanim/define — hanim's data formats written as TypeScript data modules
// (D-139, D-209): a timeline, a machine, an animation. A module's default export is one define call,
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
    /** A cue by default; a beat or an onset carries a strength (0 … 1). */
    markers?: { at: Time; name: string; kind?: "cue" | "beat" | "onset" | "word" | "chapter"; strength?: number }[];
    tracks?: Track[];
}
/** `export default defineTimeline({ name: "promo", rate: 60, tracks: [{ name: "picture", kind: "video", clips: […] }] })`. */
export declare function defineTimeline(timeline: Timeline): Defined<"timeline">;

// ── machines (hanim.machine) ───────────────────────────────────────────

/** A condition over inputs: a comparison, `all`, `any` or `not` of conditions, or true (always) and false (never). */
export type Condition =
    | boolean
    | { input: string; is: boolean }
    | { input: string; fired: true }
    | { input: string; "==": number } | { input: string; "!=": number }
    | { input: string; "<": number } | { input: string; "<=": number }
    | { input: string; ">": number } | { input: string; ">=": number }
    | { all: Condition[] } | { any: Condition[] } | { not: Condition };
export interface MachineInput {
    name: string;
    type: "boolean" | "number" | "trigger";
    initial?: boolean | number;
    doc?: string;
}
/** What a state plays: a source the host resolves by name, at a speed; with a length, looped or held at its end. */
export interface Play {
    source: string;
    speed?: number;
    /** Seconds. */
    length?: number;
    loop?: boolean;
}
export interface MachineState {
    name: string;
    /** Its children all active at once (regions). */
    parallel?: boolean;
    /** The child entered first. */
    initial?: string;
    states?: MachineState[];
    play?: Play;
    /** Where a designer draws it: [x, y] (no meaning to the machine). */
    at?: [number, number];
    doc?: string;
}
export interface MachineTransition {
    /** A state's name, or "*" for every state. */
    from: string;
    to: string;
    on?: string;
    when?: Condition;
    /** Taken this many seconds after its state was entered. */
    after?: number;
    /** The crossfade's seconds (the machine's `blend` when unset). */
    fade?: number;
    ease?: string;
    doc?: string;
}
/** A property bound to an input: mapped by `from` → `to` (through `ease`: a curve); both ways, a change to the property writes the input. */
export interface Binding {
    property: string;
    input: string;
    map?: { from?: [number, number]; to?: [number, number]; ease?: string; clamp?: boolean };
    both_ways?: boolean;
}
/** A write of a trial, at its second. */
export type Write = { at: number; set: string; value: number | boolean } | { at: number; fire: string } | { at: number; send: string };
export interface Machine {
    doc?: string;
    /** What states play, by name (the order a host's sources are counted in); from the plays when unset. */
    sources?: string[];
    inputs?: MachineInput[];
    events?: string[];
    states: MachineState[];
    initial?: string;
    transitions?: MachineTransition[];
    /** Compound states, each crossfading its active child. */
    layers?: string[];
    blend?: { fade?: number; ease?: string };
    bindings?: Binding[];
    /** Writes at instants to try it by: what an editor plays and seeks. */
    trial?: Write[];
    /** The trial's seconds. */
    length?: number;
}
/** `export default defineMachine({ inputs: [{ name: "hovered", type: "boolean" }], states: [{ name: "idle" }, { name: "hover" }], … })`. */
export declare function defineMachine(machine: Machine): Defined<"machine">;

// ── animations (hanim.document) ─────────────────────────────────────────

export type Vec2 = [number, number];
export type Vec3 = [number, number, number];
/** "#rgb", "#rrggbb" or "#rrggbbaa". */
export type Color = string;
/** "linear", "in_out_cubic", "out_back", "cubic-bezier(…)", "spring(…)" … (`hanim document format --part ease`). */
export type Ease = string;
/** A turn: a quaternion [x, y, z, w], or an axis and its degrees. */
export type Turn = [number, number, number, number] | { axis: Vec3; degrees: number };
export type Gradient = { linear: [Vec2, Vec2]; stops: Color[] } | { radial: [number, number, number]; stops: Color[] };

/** What an object of the plane is: one key says it. */
export type Shape =
    | { rect: Vec2 | { size: Vec2; radius?: number } } | { circle: number } | { ellipse: Vec2 }
    | { polygon: Vec2[] } | { star: { points: number; outer: number; inner: number } } | { path: string }
    | { text: string | { text: string; size?: number; weight?: number; spacing?: number; split?: "none" | "letters" | "words"; align?: "centre" | "left" | "right" } }
    | { formula: { latex: string; size?: number } }
    | { graph: { x: number[]; y: number[]; size: Vec2; functions: { y: string; color?: Color }[] } }
    | { combine: { how: "unite" | "subtract" | "intersect" | "exclude"; of: string[]; keep?: boolean } }
    | { [link: string]: unknown };
export interface PlaneObject {
    id: string;
    shape: Shape;
    /** Where it stands: a place, or taken from others (`hanim document format --part links`). */
    at?: unknown;
    fill?: Color | Gradient;
    stroke?: { color: Color | Gradient; width?: number };
    rotation?: number;
    scale?: number | Vec2;
    glow?: number;
    reach?: number;
    hidden?: boolean;
    pinned?: boolean;
}

/** What a node of the world is: one key says it. */
export type Mesh =
    | { box: Vec3 } | { sphere: number } | { cylinder: { radius: number; height: number } }
    | { text: { text: string; size?: number; weight?: number; spacing?: number; thickness?: number } }
    | { plate: { path: string; thickness?: number; unit?: number } }
    | { surface: { y: string; x?: Vec2; z?: Vec2; cells?: number } } | { axes: number } | { gltf: string }
    | { cloud: { form: Form; count?: number; size?: number; color?: Color[]; along?: Vec3; light?: number; rim?: number; vary?: number; seed?: number } };
/** What points of light lie on. */
export type Form =
    | { sphere: number } | { box: Vec3 } | { torus: Vec2 } | { surface: { y: string; x?: Vec2; z?: Vec2 } }
    | { character: string } | { text: { text: string; height?: number } } | { [form: string]: unknown };
/** A place, or a node's (a figure's joint's) as it is at the moment, `plus` in the world's axes or, `turned`, in its own:
 *  where a camera is or looks (it may `lag` behind), where a node is held or goes (no `lag`). */
export type Point = Vec3 | { node: string; joint?: string; plus?: Vec3; turned?: boolean; lag?: number };
export interface WorldNode {
    id: string;
    mesh: Mesh;
    color?: Color;
    roughness?: number;
    metallic?: number;
    glow?: number;
    reach?: number;
    hidden?: boolean;
    at?: Point;
    rotation?: Turn;
    scale?: number | Vec3;
    character?: {
        plays?: { clip: string; start?: number; speed?: number; fade?: number; loop?: boolean; [more: string]: unknown }[];
        looks?: { name: string; joint: string; joints?: number; at: string | Vec3; start?: number; until?: number; fade?: number; mix?: number }[];
        reaches?: { name: string; joint: string; to: string | Vec3; start?: number; until?: number; fade?: number; mix?: number }[];
        turns?: { joint: string; keys: { time: number; to: Turn; ease?: Ease }[] }[];
        [more: string]: unknown;
    };
}
/** A step: what it does, and to what. `sequence` and `parallel` hold others. */
export type Step =
    | { do: "sequence" | "parallel" | "stagger" | "loop"; items: Step[]; [more: string]: unknown }
    | { do: "wait"; duration: number }
    | { do: "marker"; name: string }
    | { do: string; object?: string; node?: string; duration?: number; ease?: Ease; [more: string]: unknown };
export interface Animation {
    size?: Vec2;
    background?: Color | [Color, Color];
    look?: string | { [setting: string]: unknown };
    objects?: PlaneObject[];
    emitters?: { [setting: string]: unknown }[];
    world?: {
        camera?: {
            at?: Point; look?: Point; fov?: number; roll?: number; focus?: string | Point; aperture?: number;
            hand?: { amount: number; rate?: number; seed?: number };
        };
        light?: Vec3 | { toward?: Vec3; color?: Color; strength?: number };
        ambient?: Color;
        shadows?: boolean;
        /** A surface of a `roughness` up to 0.5 shows the meshes about it: water at night, a polished floor. */
        reflections?: boolean;
        nodes: WorldNode[];
    };
    program: Step;
}
/** `export default defineAnimation({ size: [1280, 720], objects: […], program: { do: "sequence", items: […] } })`: every word as `hanim document format` tells it. */
export declare function defineAnimation(animation: Animation): Defined<"animation">;
)ts";
}

}  // namespace hanim::timeline
