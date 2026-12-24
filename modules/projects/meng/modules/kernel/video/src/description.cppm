// meng.video:description — a film as data: its size, rate and length, where its frames come from and what its sound
// track is. Made in code by `film({…})` of "meng/video" (D-421) or written as JSON; read with every problem at its JSON
// pointer, line and column, written back as itself.
//
//     // src/film.ts
//     import { film } from "meng/video";
//     import { fall, wake } from "./shots";                 // animation({…}) of "hanim"
//     import { theme, ui } from "./sound";                   // music({…}), sounds({…}) of "meng/audio"
//     export default film({
//       size: [1280, 720],
//       fps: 30,                                             // or "30000/1001"
//       cut: [{ animation: fall, seconds: 4 }, { animation: wake, dissolve: 0.5 }],
//                                                            // or from: { card: "sync" }, { png: "shots/{:05}.png" }, { view: "intro.view.xdef.json" }
//       audio: {                                             // none: no sound track
//         music: theme,
//         intensity: [{ at: 0, value: 0.3 }, { at: 2, value: 1 }],   // or one number
//         sounds: ui,
//         recordings: { voice: "assets/voice.wav" },         // for the sounds' recording layers
//         cues: [{ sound: "click", frame: 30 }, { sound: "whoosh", at: 1.25, gain: 0.8, pan: -0.5 }],
//         effects: [{ kind: "reverb", size: 0.9, wet: 0.3 }],        // what the sounds are heard through
//       },
//     });
//
// The film holds what those modules made. Where it names files, they are found from its project's directory (from its
// own, written as JSON); a module among them is evaluated by the caller's DataReader. This package draws the card and reads
// PNGs; every other source is a kind by its name, its frames a composition's (`meng video`: views and animations), and a
// film of one is as long as it where the film says no length. A shot or `from` may carry `with`, an object its source
// alone reads.
export module meng.video:description;

import std;
export import mlibs.json;  // the problems a reader answers with
import hanim.core;
import meng.audio;
import :timing;
import :encode;

export namespace meng::video {

// Where a source's content, a piece or a bank is said to come from: a file's name, relative to the description — or the content
// itself, its JSON, as a film made in code holds what other modules made (D-421). Content begins with `{`.
[[nodiscard]] constexpr bool is_content(std::string_view source) noexcept { return source.starts_with('{'); }
// The content as its snapshot (`{"$format":"animation@1","animation":{…}}`), what its reader takes.
[[nodiscard]] std::string content_snapshot(std::string_view kind, std::string_view content);
// How a source is named in a message: a file by its name, content by its kind.
[[nodiscard]] std::string source_name(std::string_view kind, std::string_view source);

// A sound played at a time of the video: `frame`'s first sample when it is
// given (≥ 0), else `at` seconds.
struct SoundCue {
    std::string  sound;
    double       at = 0;
    std::int64_t frame = -1;
    float        gain = 1, pan = 0, pitch = 1;
    bool operator==(const SoundCue&) const = default;
};

// The music's intensity from a time on (seconds).
struct Intensity {
    double at = 0;
    float  value = 1;
    bool operator==(const Intensity&) const = default;
};

// One shot of a film cut from several: what a source draws — a kind by its name: an animation document, a view, what a
// program adds (`work`) — from `start`, `seconds` long (0: to its end), come to from the shot before through `dissolve`
// seconds in which both are seen (0: a cut). `with` is the source's own: kept as written and read by it alone.
struct Shot {
    std::string kind;
    std::string source;  // a file, or content
    std::string with;    // a JSON object (empty: none)
    double      start = 0, seconds = 0, dissolve = 0;
    bool operator==(const Shot&) const = default;
};
// A piece laid under the film, a recording or a score: from `from` in it (`to`: until there, 0 its end), heard from `at`
// on, its ends faded.
struct Laid {
    std::string file;
    double      at = 0, from = 0, to = 0, fade_in = 0, fade_out = 0;
    float       gain = 1;
    bool operator==(const Laid&) const = default;
};

// The sync card, PNG files by pattern, one source of a kind, or a cut of several.
enum class FramesFrom : std::uint8_t { card, png, source, cut };

struct Description {
    std::string      doc;
    std::int32_t     width = 1280, height = 720;
    mlibs::time::Rate fps{30, 1};
    double           seconds = 0;   // as written (0: `frames` was)
    std::int64_t     frames = 0;    // how many (from `seconds` when it was written)

    FramesFrom  from = FramesFrom::card;
    std::string kind;               // FramesFrom::source's: the source's name ("animation", "view", `work`)
    std::string source = "sync";    // the card's name, the PNGs' pattern, the kind's file (or its content)
    std::string with;               // the kind's own, as written (a JSON object; empty: none)
    std::vector<Shot> cut;          // the shots, in order

    bool                               audio = false;  // an `audio` object: a sound track
    std::int32_t                       rate = 48000;
    std::string                        music;   // a file, or content; so `sounds`
    std::vector<Intensity>             intensity;
    std::string                        sounds;
    std::vector<audio::EffectSpec>     effects;   // what the sounds are heard through, in order: a room, an echo
    std::map<std::string, std::string> recordings;
    std::vector<SoundCue>              cues;
    std::vector<Laid>                  laid;
    bool                               beeps = false;
    // The sound a timeline states (hanim.timeline, relative to the description): its audio tracks' pieces, each of its
    // `sound:<name>` clips a cue of `sounds` at the clip's start — a show's, as its director wrote it. Taken out into
    // `music`, `laid` and `cues` by with_timeline; the video as long as the timeline when it says no length.
    std::string                        timeline;

    [[nodiscard]] Format format() const;
    bool operator==(const Description&) const = default;
};

[[nodiscard]] std::expected<Description, std::vector<mlibs::json::Problem>> read_description(std::string_view text, std::string_view file);
// Written so that it reads back as the same description (the one way it is written).
[[nodiscard]] std::string write_description(const Description& description);

// How a data file named in a description is read as its JSON: a
// `*.xdef.ts` module evaluated (the caller's: this package evaluates no
// TypeScript), anything else as it is. Empty: files as they are, a module
// refused with the way to its snapshot.
using DataReader = std::function<std::expected<std::string, std::string>(const std::filesystem::path&)>;

// The description with its timeline's sound written out (`timeline`: its music, what it lays and its cues, the file read
// through `read` relative to `base`), and as long as the timeline when it gave no length. A clip of an audio track is a
// cue (`sound:<name>`), or a piece: a score under the whole timeline is the music; any other — begun later, from a point
// in the piece, at a level, faded — is laid, a score or a recording. Another speed than 1 is refused at its clip.
[[nodiscard]] std::expected<Description, std::vector<mlibs::json::Problem>> with_timeline(Description description, const std::filesystem::path& base,
                                                                            const DataReader& read = {});

// The sound track, offline (the same bits everywhere): the music (its
// intensity cued), each cue's sound on its exact sample, the recordings the
// sounds play, through meng.audio's mixer and its limiter; then the
// card's beeps. Stereo, format().samples() long; empty without `audio`.
// Files are read relative to `base`; a timeline's sound written out first (with_timeline).
// What is laid under it goes over the mix, held under the same ceiling; a WAV is read here, a score (declared data) played,
// another recording read by `sound`.
struct Heard {
    std::int32_t       rate = 0, channels = 0;
    std::vector<float> samples;  // interleaved
};
using SoundReader = std::function<std::expected<Heard, std::string>(const std::filesystem::path&)>;
[[nodiscard]] std::expected<std::vector<float>, std::vector<mlibs::json::Problem>> soundtrack(const Description& description, const std::filesystem::path& base,
                                                                                const DataReader& read = {}, const SoundReader& sound = {});

// The shots one after another as one source: each opened (`open`: a film of that shot alone, `first` the first of its
// frames that will be asked for) when it is come to and let go after its last; through a dissolve both are drawn, their
// light mixed. A source that only goes forward is opened again when an earlier frame of its shot is asked for. A shot's
// source is opened on another thread while the last frames of the one before are drawn where `ahead` says it may be (none:
// always). Its shots' lengths are said (`seconds`); the film is `cut_frames` long.
using ShotOpener = std::function<std::expected<std::unique_ptr<FrameSource>, std::string>(const Description& shot, std::int64_t first)>;
[[nodiscard]] std::unique_ptr<FrameSource> cut_source(const Description& description, ShotOpener open, std::function<bool(const Description& shot)> ahead = {});
[[nodiscard]] std::int64_t                 cut_frames(const Description& description);
// One of a cut's shots seen at a frame of the film: which, at which of its own frames, and how much of it is laid over
// those before it in the list (1: alone). Two in a dissolve, none past the end.
struct SeenShot {
    std::size_t  shot = 0;
    std::int64_t frame = 0;
    float        share = 1;
};
[[nodiscard]] std::vector<SeenShot> shots_at(const Description& description, std::int64_t frame);
// `after` laid over `before` by `share` (both `width` × `height` of `before`), the light of the two together as a film's
// double exposure has it, into `into`: rgba8, opaque, a row after another.
void dissolved(const mlibs::image::View& before, const mlibs::image::View& after, float share, std::span<std::uint8_t> into);

// The card, or the PNG files (each the video's size; relative to `base`).
// A kind's frames are a composition's: a problem here.
[[nodiscard]] std::expected<std::unique_ptr<FrameSource>, std::vector<mlibs::json::Problem>> frame_source(const Description& description,
                                                                                            const std::filesystem::path& base);

// A file's name from a frame pattern ("shots/{:05}.png" and 7 → "shots/00007.png"):
// one {} with an optional zero-padded width; nothing when the pattern is not one.
[[nodiscard]] std::optional<std::string> frame_name(std::string_view pattern, std::int64_t index);

}  // namespace meng::video
