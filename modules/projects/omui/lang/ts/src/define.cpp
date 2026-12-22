// omui's define modules (omui.lang.ts:define), the same everywhere, over the tool kernel's evaluator (mlibs.ts).
module omui.lang.ts;

import std;
import mlibs.ts;
import mcpplibs.os;
import hanim.timeline;

namespace omui::lang::ts {

std::string define_module_source(bool spec) {
    std::vector<mlibs::ts::DefinedKind> kinds;  // every one of omui's kinds at its first major version
    for (const auto kind : spec ? std::span<const std::string_view>(spec_kinds) : std::span<const std::string_view>(omui_kinds)) kinds.push_back({kind, 1});
    return std::format("// {}/define: what a data module's default export is (omui.lang.ts:define, D-157).\n", spec ? "openmui" : "omui") +
           mlibs::ts::define_module(kinds);
}

mlibs::ts::DataOptions data_options(mlibs::ts::DataOptions options) {
    options.modules.push_back({"openmui/define", define_module_source(true)});
    options.modules.push_back({"omui/define", define_module_source(false)});
    std::vector<mlibs::ts::DefinedKind> hanim;
    for (const auto kind : hanim::timeline::define_kinds) hanim.push_back({kind, 1});
    options.modules.push_back({"hanim/define", mlibs::ts::define_module(hanim)});
    std::vector<mlibs::ts::DefinedKind> foundation;
    for (const auto kind : foundation_kinds) foundation.push_back({kind, 1});
    options.modules.push_back({"mlibs/define", mlibs::ts::define_module(foundation)});
    return options;
}

std::expected<std::string, std::string> data_text(const std::filesystem::path& file) {
    if (file.filename().generic_u8string().ends_with(u8".xdef.ts")) {
        auto data = evaluate(file);
        if (!data) return std::unexpected(data.error().text());
        return data->snapshot();
    }
    auto text = mcpplibs::os::fs::read(file);
    if (!text) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(file), text.error().message()));
    return std::move(*text);
}

std::string_view omui_define_types() {
    return R"ts(// omui/define — omui's own data formats written as TypeScript data modules
// (D-139, D-157): an application's configuration, its looks and sounds.
// A module's default export is one define call, evaluated to the JSON omui reads.

/** What a define call makes: the document of one kind, evaluated to JSON. */
export interface Defined<Kind extends string> {
    readonly kind: Kind;
}

// ── an application's configuration (omui.config.ts) ──────────────────────

/** How far agents may go (D-155): what the build says, a developer's full control, or asking the person before what cannot be undone. */
export type AgentMode = "automatic" | "development" | "dual-user";
/** What the interaction recorder keeps (D-148). */
export type RecordLevel = "off" | "errors" | "actions" | "interactions" | "full";
/** A setting in development (`omui dev`) and in a release (`omui run`). */
export interface ByMode<T> {
    development?: T;
    release?: T;
}
/** How open runtime generation is (D-144): nothing, view documents only, code with the components and verbs listed, or everything. */
export type Openness = "off" | "data" | "limited" | "all";
/** Interface generated while the application runs (generate.*): where it may go and how far. */
export interface Generation {
    /** In development "all" and in a release "off", unless said. */
    open?: ByMode<Openness>;
    /** Where generated interface may go, each with what it is for: a slot (`{ extras: "cards under the plan" }`), or
     *  the application's theme (`{ look: { kind: "theme", doc: "the colours a user's agent may change" } }`: a draft is an
     *  overlay of the tokens it changes). */
    surfaces?: { [slot: string]: string | { doc?: string; kind?: "view" | "theme" } };
    /** What "limited" lets a draft use. */
    components?: string[];
    verbs?: string[];
    /** The design shown in place (generate.replay): how the application was designed, as the replay design.history.export
     *  writes (`"design/main.replay.xdef.json"`, from here), each step played in it under its caption; with `course`, the
     *  id of a path of the application's own its steps lie on where a step has it (the site's O), else the card's line;
     *  with `show`, the timeline design.show made of it (`"design/main.show.timeline.xdef.json"`): each step played for its
     *  beat, what it changes presented over most of the beat. */
    replay?: string | { file: string; course?: string; show?: string };
}
export interface Config {
    agent?: ByMode<AgentMode>;
    record?: ByMode<RecordLevel>;
    generation?: Generation;
    /** Whether the designer is linked (D-149): in development by default; a release leaves it out at compile time unless the application is a design tool that ships it. */
    designer?: ByMode<boolean>;
}
/** `export default defineConfig({ agent: { release: "dual-user" } })`; a switch given at launch wins. */
export declare function defineConfig(config: Config): Defined<"config">;

// ── looks (omui.theme; until their formats join the spec) ───────────────

/** "#rgb", "#rrggbb", "#rrggbbaa", or an exact alpha as CSS writes it: "#0f172a / 0.08". */
export type Colour = string;
/** A text style, field by field: a layer over a theme keeps the fields it does not name. */
export interface TextStyle {
    size?: number;
    weight?: number;
    line_height?: number;
    letter_spacing?: number;
    /** First preferred. */
    families?: string[];
}
export interface ShadowLayer {
    x?: number;
    y?: number;
    blur?: number;
    spread?: number;
    color?: Colour;
}
/** The key light's shadow, and under it a wide, faint ambient one. */
export interface Shadow extends ShadowLayer {
    /** 0 … 1: how much of the colour of what casts it the shadow takes. */
    tint?: number;
    ambient?: ShadowLayer;
}
/** Another token's name ("motion.instant"), a tween (milliseconds) or a spring. */
export type MotionToken =
    | string
    | { duration?: number; easing?: string; delay?: number }
    | { stiffness?: number; damping?: number; mass?: number; delay?: number };
/** The design tokens a layer sets (a theme's whole set, or what it changes). */
export interface Tokens {
    /** Corners' continuous curvature: 0 circular, about 0.6 iOS's. */
    corner_smoothing?: number;
    colors?: { [name: string]: Colour };
    text?: { [name: string]: TextStyle };
    spacing?: { [name: string]: number };
    radius?: { [name: string]: number };
    shadows?: { [name: string]: Shadow };
    motion?: { [token: string]: MotionToken };
    /** Other participants' marks: the parts `pointer`, `selection`, `claim`, `focus`, `label`, or one participant's
     *  (`pointer:agent:ada`) or a role's (`pointer@reviewer`), which starts from its part. */
    marks?: { [part: string]: Mark };
}
/** How a mark looks. A figure is a vector path or a picture in `box` logical pixels, `hot` the place that points. */
export interface Mark {
    /** A token or a colour; "": the participant's own. */
    color?: string;
    width?: number;
    /** Dashes and gaps; []: solid. */
    dash?: number[];
    radius?: number;
    /** Seconds a pointer rests before it becomes a dot; 0: it stays. */
    stay?: number;
    hidden?: boolean;
    figure?: { path?: string; picture?: string; box?: [number, number]; hot?: [number, number]; edge?: number; edge_color?: string };
}
/** A theme (a whole set, or the changes to the one it `extends`), or an overlay over any theme. */
export interface Theme extends Tokens {
    doc?: string;
    extends?: string;
    dark?: boolean;
    /** A layer over whichever theme it is composed with: it extends nothing and says nothing of dark. */
    overlay?: boolean;
    /** Controls' metrics, scaled: 0.5 … 2 (compact: 0.8). */
    density?: number;
    /** A scheme, not a theme: the two themes it stands for, by the person's preference for a light or a dark
     *  appearance (`system` is the default pack's). It sets nothing else but `doc`. */
    scheme?: { light: string; dark: string };
}
/** `export default defineTheme({ light: {…}, dark: { extends: "light", dark: true, … }, mine: { scheme: { light: "light", dark: "dark" } } })`. */
export declare function defineTheme(themes: { [name: string]: Theme }): Defined<"theme">;

/** An effect on the window, a component type or `role:<role>`: its parameters by name, a colour by the theme's name. */
export interface EffectRule {
    effect: string;
    /** Seconds. */
    duration?: number;
    delay?: number;
    ease?: string;
    transition?: number;
    usage?: "appearance" | "feedback";
    /** A parameter's endpoints, played over `duration`. */
    animate?: { [param: string]: [number, number] };
    reverse?: boolean;
    [param: string]: string | number | boolean | object | undefined;
}
/** A motion for a slot: a recipe's name, candidates in order, or a recipe with its fields. */
export type SlotMotion = string | string[] | { [field: string]: unknown };
export type Slot = "update" | "enter" | "exit" | "state" | "reorder" | "replace";
/** A style pack (S2): a theme to start from, the tokens it changes, its effects and motions; the semantic tree the same under every one. */
export interface Style extends Tokens {
    doc?: string;
    /** "dark", or a theme and overlays: "light+compact". */
    theme: string;
    /** Seconds a switch to it is seen as a cross-fade (0.35). */
    crossfade?: number;
    effects?: { [selector: string]: EffectRule };
    /** A slot's motion for every node the rules move, or a type's or a role's slots. */
    motions?: { [slotOrTarget: string]: SlotMotion | { [slot in Slot]?: SlotMotion } };
}
/** `export default defineStyle({ neon: { theme: "dark", effects: { button: { effect: "neon", radius: 12 } } } })`. */
export declare function defineStyle(styles: { [name: string]: Style }): Defined<"style">;

// ── sound and music (meng.audio) ─────────────────────────────────────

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
/** `export default defineSound({ hit: { layers: [{ wave: "noise", length: 0.1 }] } })`. */
export declare function defineSound(sounds: { [name: string]: Sound }): Defined<"sound">;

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
/** `export default defineMusic({ name: "study", tempo: 128, instruments: {…}, …, arrangement: { loop: ["a"] } })`. */
export declare function defineMusic(piece: Music): Defined<"music">;

// ── subtitles ─────────────────────────────────────────────────────────

/** A film's lines, each in both languages. */
export declare function defineSubtitles(subtitles: { doc?: string; lines: { [id: string]: { zh: string; en: string } } }): Defined<"subtitles">;

// ── videos (meng.video) ───────────────────────────────────────────────

/** A video: its size, rate and length, where its frames come from, its sound track. */
export interface Video {
    doc?: string;
    width?: number;
    height?: number;
    /** Frames a second, or "30000/1001". */
    fps?: number | string;
    seconds?: number;
    frames?: number;
    from?:
        | { card: "sync" }
        | { png: string }
        | { view: string }
        | { animation: string }
        /** Shots one after another: each an animation document, from `start`, `seconds` long (none: to its end), come to through `dissolve` seconds. */
        | { cut: { animation: string; seconds?: number; start?: number; dissolve?: number }[] };
    audio?: {
        rate?: number;
        /** A piece (`theme.music.xdef.ts`), relative to the description. */
        music?: string;
        /** One number, or from a time on. */
        intensity?: number | { at: number; value: number }[];
        sounds?: string;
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
/** `export default defineVideo({ width: 1280, height: 720, fps: 30, seconds: 3, from: { card: "sync" } })`. */
export declare function defineVideo(video: Video): Defined<"video">;

// ── a program's own effects (mrender.effect) and canvas behaviours ───────

/** A parameter: its range and default (animatable like any property). */
export interface EffectParam {
    name: string;
    default?: number;
    min?: number;
    max?: number;
    doc?: string;
}
/** A pixel effect: its Slang shader (`<name>.slang`, entry `<name>_fs` unless named) and its parameters. */
export interface PixelEffect {
    name: string;
    doc?: string;
    shader?: string;
    entry?: string;
    /** How far it reaches outside its layer: logical pixels, or a parameter's name. */
    reach?: number | string;
    params?: EffectParam[];
}
/** `export default defineEffect({ name: "scanlines", reach: 0, params: [{ name: "strength", default: 0.5 }] })`. */
export declare function defineEffect(effect: PixelEffect): Defined<"effect">;
/** A canvas event a behaviour's state answers. */
export type BehaviorEvent = "pointer_down" | "pointer_move" | "pointer_up" | "pointer_cancel" | "tap" | "key";
/** A transition: taken when `when` holds (the event's fields and the declared `vars`), to a state (none: internal), doing operations. */
export interface BehaviorTransition { when?: string; to?: string; do?: string | string[] }
/** A state: what entering and leaving it do, what it answers, and its children (`initial` among them, or `parallel`: all at once). */
export interface BehaviorState {
    entry?: string | string[];
    exit?: string | string[];
    on?: { [event in BehaviorEvent]?: BehaviorTransition | BehaviorTransition[] };
    states?: { [name: string]: BehaviorState };
    initial?: string;
    parallel?: boolean;
    doc?: string;
    /** Where a designer draws it: `[120, 40]`; read by no canvas. */
    at?: [number, number];
}
/** An action a behaviour adds to a node: when it is offered, its arguments' types, what it does. */
export interface BehaviorAction { when?: string; args?: { [name: string]: string }; do: string | string[]; effect?: "read" | "reversible" | "irreversible" | "external"; answer?: string; doc?: string }
/** A canvas behaviour: a statechart over a canvas's events (compiled to mlibs.statechart's), its variables, states and actions. */
export interface Behavior {
    on?: "canvas";
    initial?: string;
    priority?: number;
    doc?: string;
    /** Variables a condition reads: `"number"`, `"boolean"`, `"choice(a, b)"`; written by `set`. */
    vars?: { [name: string]: string };
    states?: { [name: string]: BehaviorState };
    actions?: { [name: string]: BehaviorAction };
}
export declare function defineBehavior(behaviors: { [name: string]: Behavior }): Defined<"behavior">;

// ── an application's languages (mlibs.i18n) ──────────────────────────────

/** A catalog's messages (MessageFormat 2), by key; an object's keys are dotted (`inbox.count`). */
export interface Messages {
    [key: string]: string | Messages;
}
/** `export default defineMessages({ title: "Inbox", inbox: { count: "{$count :number} new" } })`, a file a language (`app.zh-Hans.messages.xdef.ts`). */
export declare function defineMessages(messages: Messages): Defined<"messages">;

// ── motion recipes ───────────────────────────────────────────────────────

export declare function defineMotion(motion: { [field: string]: unknown }): Defined<"motion">;
// ── what a world is made of (meng.matter) ─────────────────────────────

/** How a material is held together: what moves it, and what `phase == liquid` in a law compares. */
export type MatterPhase = "solid" | "soft" | "granular" | "liquid" | "gas";
/**
 * A material: a row of properties. What it does not say is the column's default.
 * A number is in the column's unit; what it becomes (`boiled`, `frozen`, `burnt` …) is another material's name.
 */
export interface MatterMaterial {
    phase?: MatterPhase;
    /** kg/m³: what sinks below what. */
    density?: number;
    friction?: number;
    restitution?: number;
    compliance?: number;
    shape_stiffness?: number;
    /** 0–8: how well it conducts heat (64ths of a difference a step, to each neighbour). */
    thermal?: number;
    /** K: it catches fire at this temperature, with fuel left and oxygen beside it. */
    ignition?: number;
    /** K */
    melting?: number;
    /** K */
    boiling?: number;
    /** K a step it gives off by itself. */
    warmth?: number;
    /** K: the temperature a new instance of it has (the surroundings' unless said). */
    starts_at?: number;
    /** K: the heat its boiling takes and its condensing gives back (water: 540). */
    latent?: number;
    /** The wetness it holds by its nature (water's own). */
    moist?: number;
    /** 0–8: how well wetness passes through it. */
    porous?: number;
    fuel?: number;
    burn_rate?: number;
    /** K a step its burning gives off. */
    heat?: number;
    /** K: as hot as its own burning makes it (1100 unless it says). */
    flame?: number;
    /** The pressure a step its burning releases (gunpowder: an explosion is a high burn rate, heat and this). */
    blast?: number;
    /** What it gives a fire beside it (air: 1). */
    oxygen?: number;
    /** 0–8: how well it conducts charge. */
    conduct?: number;
    frozen?: string;
    melted?: string;
    boiled?: string;
    condensed?: string;
    burnt?: string;
    tags?: string[];
    /** A column the definition adds. */
    [column: string]: number | string | string[] | undefined;
}
/** A property the definition adds to the standard ones. */
export interface MatterColumn {
    kind?: "number" | "material";
    unit?: string;
    doc?: string;
    least?: number;
    most?: number;
    default?: number;
    /** Bits after the point in the whole number a law reads (0: the number itself). */
    fraction?: number;
    /** How much there is of it (fuel), not what it is like: an instance holding more has more of it. */
    extensive?: boolean;
}
/** A state channel the definition adds: a whole number every instance carries. */
export interface MatterChannel {
    unit?: string;
    doc?: string;
    /** What a new instance has, in the channel's unit. */
    initial?: number;
    /** Bits after the point in the whole number stored (temperature: 8, so that a 256th of a kelvin flows). */
    fraction?: number;
    /** A property: a new instance has its material's value of it instead, where that is not 0. */
    from?: string;
    /** Back to its start when the instance becomes another material. */
    resets?: boolean;
    /** Events when it leaves 0 and when it returns to it. */
    rise?: string;
    fall?: string;
}
/** What changes and by how much: `{ temperature: "heat", burned: "burn_rate" }` — a sum as text, or a whole number. */
export type MatterAmounts = { [target: string]: string | number };
/**
 * A law reads properties and state, never a material by name — whatever has the properties takes part.
 * One kind each: a transfer (`transfer`, `by`), an adjustment of properties (`raise`, `lower`),
 * or a reaction (`add`, `take`, `set`, `flag`; with `become` the instance turns into what its own property names).
 */
export interface MatterLaw {
    name?: string;
    /** Comparisons joined by `&&`, in units: `temperature >= ignition && burned < fuel && near.oxygen > 0`, `temperature >= 373`. */
    when?: string;
    /** A channel that flows between neighbours, from more to less … */
    transfer?: string;
    /** … by the lesser of their two values of this property (0: not at all). */
    by?: string;
    /** A transfer's share of a difference: `by` × `multiply` / 2^`shift` (1 and 6 unless said). */
    multiply?: number;
    shift?: number;
    add?: MatterAmounts;
    take?: MatterAmounts;
    set?: MatterAmounts;
    raise?: MatterAmounts;
    lower?: MatterAmounts;
    /** A channel that is 1 while the law holds for an instance, 0 while it does not. */
    flag?: string;
    /** A property that names a material: `boiled`, `frozen`, `burnt` … */
    become?: string;
    /** What the conversion is called, for whoever listens. */
    event?: string;
    /** A special case that may name materials; counted, and said as such. */
    recipe?: boolean;
    /** A law of motion: what it says moves, each carrier moves in its own way (cells fly, bodies take a force).
     *  Along a channel's slope — `down` it or `up` it, from where the channel is at least `from`, `speed` m/s for
     *  each unit across a cell, `force` newtons a unit on a body's face, each times the thing's own property `by` —
     *  or the same everywhere: `toward` a direction of length 1, by `accel` m/s². No `when`, and no state changed. */
    move?: { down?: string; up?: string; by?: string; from?: number; speed?: number; force?: number; toward?: [number, number]; accel?: number };
}
export interface Matter {
    columns?: { [name: string]: MatterColumn };
    channels?: { [name: string]: MatterChannel };
    materials: { [name: string]: MatterMaterial };
    laws: MatterLaw[];
}
/** `export default defineMatter({ materials: { wood: { ignition: 570, fuel: 15, burnt: "ash" } }, laws: [{ transfer: "temperature", by: "thermal" }] })`. */
export declare function defineMatter(matter: Matter): Defined<"matter">;

// ── what a world looks like (meng.matter's appearance) ───────────────────

/** A base look: a colour (`"#rrggbb"`, `"#rrggbbaa"`), and how uneven it is, 0 … 1 — one place lighter, the next darker. */
export interface AppearanceBase {
    color?: string;
    grain?: number;
}
/**
 * A state's look: along a channel's range, the colour moves toward this one. Like a law, a state reads what
 * a thing carries and never which material it is — a new material is charred, wet and aglow like the rest.
 */
export interface AppearanceState {
    name?: string;
    /** The channel read: `temperature`, `wetness`, `burned`, `burning`, `charge`, `pressure` … */
    by: string;
    /** None of it here (in the channel's unit; 0 unless said) … */
    from?: number;
    /** … all of it here: a number, or a property of the thing itself (`"fuel"`: burned, against its own fuel). Below `from`: the less, the more. */
    to: number | string;
    color: string;
    /** How much of the colour at most, 0 … 1 (1 unless said). */
    mix?: number;
    /** Light of its own: whoever draws a glow draws it from this. */
    emits?: boolean;
    /** How rough a surface it moves toward, 0 (a mirror) … 1 (matt), by how far along the state it is (not by `mix`): wet is glossy, charred matt. */
    rough?: number;
    /** The phases it shows on (all unless said). */
    of?: MatterPhase[];
}
export interface Appearance {
    /** What a material the pack does not name looks like: by its phase. */
    phases?: { [phase in MatterPhase]?: AppearanceBase };
    materials?: { [name: string]: AppearanceBase };
    /** In order: each over what the ones before it left. */
    states?: AppearanceState[];
    /** What is no material at all (clear unless said). */
    nothing?: string;
}
/** `export default defineAppearance({ materials: { wood: { color: "#8a5a2b" } }, states: [{ by: "temperature", from: 800, to: 1500, color: "#ff4a0c", emits: true }] })`. */
export declare function defineAppearance(appearance: Appearance): Defined<"appearance">;

// ── key bindings (omui.ui.palette, keymap@1) ─────────────────────────

/** One key chord and what it runs. */
export interface KeyBinding {
    /** A chord as contracts write theirs: `"Mod+Shift+P"` (`Mod` is Ctrl, or Cmd where the platform has it), `"Alt+Down"`, `"F5"`. */
    keys: string;
    /** A palette command's id: an operation of a catalog (`"undo"`, `"palette.show"`). */
    command: string;
    /** The scope it holds in: a name the application says is active (a panel, a mode); empty: everywhere. */
    when?: string;
    doc?: string;
}
/** Key bindings as data. Two bindings of one chord in one scope are a conflict, which the keymap reports and does not settle. */
export interface Keymap {
    name?: string;
    bindings: KeyBinding[];
}
/** `export default defineKeymap({ name: "workbench", bindings: [{ keys: "Mod+Shift+P", command: "palette.show" }] })`. */
export declare function defineKeymap(keymap: Keymap): Defined<"keymap">;

)ts";
}

std::string_view foundation_define_types() {
    return R"ts(// mlibs/define — the foundation's data formats written as TypeScript data
// modules (D-139, D-209): an operation catalog (mlibs.ops), a project's
// identity (mlibs.project). A module's default export is one define call.

/** What a define call makes: the document of one kind, evaluated to JSON. */
export interface Defined<Kind extends string> {
    readonly kind: Kind;
}

// ── an operation catalog (`ops-gen`: CLI, MCP and the reference) ────

/** How much an operation changes (openas §2.4). */
export type Effect = "read" | "reversible" | "irreversible";
/** How long it takes: at once, within a frame, a bounded time, or long enough to show progress. */
export type Cost = "instant" | "frame" | "bounded" | "heavy";
export type ParamType = "bool" | "integer" | "number" | "seconds" | "string" | "json" | "path" | (string & {});

export interface Param {
    name: string;
    type: ParamType;
    doc?: string;
    optional?: boolean;
    /** A closed set: the words it takes (`["png", "svg"]`), none outside them; refused before the subject is asked. */
    values?: string[];
}
export interface Operation {
    /** Dotted: `fighter.bake`. */
    name: string;
    effect: Effect;
    summary: string;
    params?: Param[];
    /** What it answers: `json`, a type, or a description. */
    result?: string;
    cost?: Cost;
    /** How to take it back, for what changes. */
    undo?: string;
    // ── less often ──
    /** Only a person may run it. */
    person?: boolean;
    cancellable?: boolean;
    /** It runs another product's operation. */
    delegated?: boolean;
    /** The runtime's undo takes it back. */
    undoable?: boolean;
    /** It holds a terminal or a window while it runs: a person's command line runs it, an agent's entries do not. */
    terminal?: boolean;
    /** Its arguments as they are sent, the plainest first (`{}`: none): `describe` shows them as requests. */
    examples?: Record<string, unknown>[];
    /** Words an intent may use for it that the summary does not (`"fire"` for a heat): `find` reads them. */
    keywords?: string[];
    /** What to send next when it is done (the reading that shows what a change did): given with its result. */
    next?: { why: string; request: Step }[];
}
/** A request as it is sent: an operation of the catalog by its name, or another catalog's by its whole name
 *  (`omui/ui.capture`), and its arguments. */
export type Step = { op: string } & Record<string, unknown>;
/** A task: what it gets done, the requests that do it, in order, and the practice attached to them. */
export interface Task {
    /** Lowercase words joined by `-`. */
    name: string;
    summary: string;
    /** When to do it, what to watch, how to tell it worked. */
    doc?: string;
    steps: Step[];
}
/** What must hold of a kind of request, and why, with what holds it (D-322). */
export interface Rule {
    /** Lowercase words joined by `-`. */
    name: string;
    summary: string;
    why: string;
    /** The operations it applies to (another catalog's by its whole name). */
    applies: string[];
    /** What holds it: `lint <rule>`, or an operation that refuses what breaks it. */
    check: string;
    /** A request it refuses and one it takes, as they are sent, when an operation holds it. */
    bad?: Step;
    good?: Step;
}
/** A level an agent plays at (games): how it sees and how fast it may act. */
export interface Tier {
    name: string;
    doc?: string;
    view?: "drawn" | "full";
    reaction_ms?: number;
    actions_per_second?: number;
    /** The operations open at this tier. */
    operations?: string[];
}
export interface Catalog {
    product: string;
    doc: string;
    operations: Operation[];
    /** Where the listings go (`media/ops`). */
    generated?: string;
    /** A program's module and namespace, for the catalog's C++. */
    module?: string;
    namespace?: string;
    /** The partition holding it (`catalog` when absent): a module with two catalogs names the second. */
    partition?: string;
    tiers?: Tier[];
    /** The tasks an agent that knows nothing of the product begins with; each runs as written. */
    tasks?: Task[];
    rules?: Rule[];
}
export declare function defineOps(catalog: Catalog): Defined<"ops">;

// ── a project's identity (<project>.project.xdef.ts, D-208) ──────────────

/**
 * The tiers (D-231): the foundation (libraries, rendering, animation), the framework (omui, oweb), the engine
 * (meng, gongfu) and the products and works on them (Meng Studio, the showcases, the site). Dependencies point
 * down only, tests included: the lint holds it.
 */
export type ProjectTier = "foundation" | "framework" | "engine" | "product";
/** A part of a project that may depend on less than the whole (meng's simulation kernels, gongfu's core). */
export interface ProjectPart {
    /** Its directory, under the project's (`"kernel/matter"`); `exact`: that member alone, not what is under it. */
    path: string;
    /** The part's name among the projects (`"meng.sim"`). */
    name: string;
    exact?: boolean;
    /** Its tier, when not the project's (D-231). */
    tier?: ProjectTier;
    /** The projects it may depend on, its tests included (D-161). */
    dependsOn: string[];
    /** A project reached only through one member of the part (`{ omui: "game/ui" }`: the bridge, D-162). */
    through?: { [project: string]: string };
}
/**
 * Who a project is (D-208): the one place its names are written, read by the lint (the projects' and the
 * repositories' order), the rename command, the export and the tools. `name` is its file's (`<name>.project.xdef.ts`);
 * a code name (x…) is internal and renamed by one command. A project that is a repository of its own (the split,
 * design 2026-12-17) states its layer and its address, and its file lands at that repository's root.
 */
export interface Project {
    name: string;
    /** As people read it (`"mrender"`, `"omui"`). */
    display: string;
    /** What it is, in one sentence (its README's first line). */
    summary: string;
    /** An internal code name (D-208): it reaches no protocol and no persisted data. */
    codeName?: boolean;
    /** Its packages' prefix (`"mrender"` → `mrender.vector`). */
    packages: string;
    /** Its programs (`["mrender"]`). */
    programs?: string[];
    /** The directory its state lives in, in a user's project (`".omui"`). */
    stateDir?: string;
    /** The manifest's section of its own (`"package.metadata.openmui"`). */
    metadata?: string;
    /** Its tier (D-231): it depends on no project of a tier above. */
    tier: ProjectTier;
    /** Its repository's layer, 0 (mlibs, mpal) to 5 (products and works): it depends on no repository above it. */
    layer?: number;
    /** Its repository's address (`"https://github.com/meng-engine/omui"`). */
    repository?: string;
    /** The projects it may depend on, its tests included (D-161): only ones below it. */
    dependsOn: string[];
    parts?: ProjectPart[];
}
/** `export default defineProject({ name: "mrender", display: "mrender", summary: "…", packages: "mrender", tier: "foundation", dependsOn: ["mlibs"] })`. */
export declare function defineProject(project: Project): Defined<"project">;

// ── a structure declared once (mlibs.schema, schema@1; D-388) ─────────────

/** A field's type: scalars, float vectors, an entity's id, a choice among words. */
export type SchemaType = "bool" | "u8" | "i8" | "u16" | "i16" | "u32" | "i32" | "u64" | "i64" | "f32" | "f64" | "vec2" | "vec3" | "vec4" | "quat" | "id" | "choice";
export interface SchemaField {
    type: SchemaType;
    /** Its unit, as a person reads it (`"hp"`, `"m/s"`). */
    unit?: string;
    doc?: string;
    /** Its least and most, each lane's. */
    min?: number;
    max?: number;
    /** Its default: a number, a boolean, a vector's numbers, a choice's word. */
    default?: number | boolean | string | number[];
    /** A choice's words. */
    values?: string[];
}
export interface SchemaComponent {
    doc?: string;
    fields: { [name: string]: SchemaType | SchemaField };
}
export interface Schema {
    /** The C++ module the generated partition `<module>:schema` belongs to, and its namespace. */
    module: string;
    namespace: string;
    /** Where schema-gen writes the partition, beside the declaration (default `src`). */
    generated?: string;
    components: { [name: string]: SchemaComponent };
}
/** `export default defineSchema({ module: "game.parts", namespace: "game", components: { Health: { fields: { current: { type: "u16", unit: "hp", max: 999 } } } } })`. */
export declare function defineSchema(schema: Schema): Defined<"schema">;
)ts";
}

}  // namespace omui::lang::ts
