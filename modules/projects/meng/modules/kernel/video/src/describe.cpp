// Reading and writing video descriptions: the JSON a film made in code
// evaluates to (D-139), every problem at its JSON pointer and its line and
// column.
module meng.video;

import std;
import mlibs.quote;
import mlibs.xdef;
import mlibs.json.reader;
import mlibs.names;
import meng.audio;

namespace meng::video {

namespace {

using mlibs::json::Node;

constexpr std::array<std::string_view, 8> video_keys{"doc", "width", "height", "fps", "seconds", "frames", "from", "audio"};
constexpr std::array<std::string_view, 4> shot_words{"seconds", "start", "dissolve", "with"};  // a shot's own; the rest is its source
constexpr std::array<std::string_view, 11> audio_keys{"rate", "music", "intensity", "sounds", "effects", "recordings", "laid", "cues", "beeps", "timeline", "doc"};
constexpr std::array<std::string_view, 6> cue_keys{"sound", "at", "frame", "gain", "pan", "pitch"};
constexpr std::array<std::string_view, 1> cards{"sync"};

struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    // A text that names something: not empty.
    std::optional<std::string> name(const Node& n, std::string_view what, std::string_view example) {
        auto s = text(n, what, example);
        if (s && s->empty()) say(n, std::format("{} is a name", what), std::string(example)), s.reset();
        return s;
    }
    // A file's name, or the content itself.
    std::optional<std::string> source(const Node& n, std::string_view what, std::string_view example) {
        if (n && n.is_object()) return n.dump();
        return name(n, what, example);
    }
};

// A number as its shortest text that reads back as itself.
std::string num(double v) { return std::format("{}", v); }
std::string num(float v) { return std::format("{}", v); }

}  // namespace

std::expected<Description, std::vector<mlibs::json::Problem>> read_description(std::string_view text, std::string_view file) {
    auto doc = mlibs::json::Document::parse(text, std::string(file));
    if (!doc) return std::unexpected(std::vector<mlibs::json::Problem>{doc.error()});
    Reading r(*doc);
    constexpr std::string_view shape = "{ \"$format\": \"video@1\", \"video\": { width, height, fps, seconds, from: { card: \"sync\" }, audio: { … } } }, as film({ … }) evaluates";
    const auto found = mlibs::xdef::body(r, doc->root(), "video", 1, {.file = "a video description", .otherwise = "a video description is an object", .shape = shape});
    if (!found) return std::unexpected(std::move(r.problems));
    const Node v = *found;
    Description d;
    r.object(v, video_keys, "a video description");
    if (auto s = r.text(v["doc"], "`doc`")) d.doc = *s;
    if (auto w = r.whole(v["width"], "`width`", {2, 16384})) d.width = static_cast<std::int32_t>(*w);
    if (auto h = r.whole(v["height"], "`height`", {2, 16384})) d.height = static_cast<std::int32_t>(*h);
    if (const Node f = v["fps"]) {
        std::optional<mlibs::time::Rate> rate;
        if (auto i = f.integer(); i && *i > 0 && *i <= 1000) rate = mlibs::time::Rate{*i, 1};
        else if (auto s = f.text()) rate = parse_rate(*s);
        if (rate && rate->num > 0 && rate->den > 0 && rate->num <= 1000 * rate->den) d.fps = *rate;
        else r.say(f, "`fps` is a whole number of frames a second or a fraction", "fps: 30, or fps: \"30000/1001\"");
    }
    const Node secs = v["seconds"], frames = v["frames"];
    if (secs && frames) r.say(frames, "a video has `seconds` or `frames`, not both");
    else if (secs) {
        if (auto s = r.number(secs, "`seconds`", {0.001, 24 * 3600})) d.seconds = *s;
    } else if (frames) {
        if (auto n = r.whole(frames, "`frames`", {1, 24 * 3600 * 240})) d.frames = *n;
    }
    if (d.seconds > 0) d.frames = Timing{d.fps, d.rate}.frames_in(d.seconds);

    // A source's own `with`: an object, kept as written.
    const auto own = [&r](const Node& n) -> std::string {
        if (!n) return {};
        if (!n.is_object()) {
            r.say(n, "`with` is an object its source reads", "with: { theme: \"dark\" }");
            return {};
        }
        return n.dump();
    };

    constexpr std::string_view origins = "the frames come from one of `card`, `png`, `cut` and a source by its name (`animation`, `view`)";
    if (const Node f = v["from"]; f && !f.is_object()) r.say(f, std::string(origins), "from: { card: \"sync\" }");
    else if (f) {
        std::string named;
        for (const auto& [key, n] : f.members()) {
            if (key == "with") continue;
            if (!named.empty()) {
                r.say(n, std::format("the frames come from one thing: `{}` and `{}` are two", named, key), std::string(origins));
                continue;
            }
            named = key;
            if (key == "card" || key == "png") {
                d.from = key == "card" ? FramesFrom::card : FramesFrom::png;
                auto s = r.name(n, std::format("`{}`", key), key == "card" ? "card: \"sync\"" : "png: \"shots/{:05}.png\"");
                if (!s) continue;
                d.source = *s;
                if (key == "card" && std::ranges::find(cards, *s) == cards.end()) r.say(n, std::format("no card `{}`", *s), mlibs::names::nearest(*s, cards));
                if (key == "png" && !frame_name(*s, 0)) r.say(n, "`png` is a pattern with the frame's number in it", "png: \"shots/{:05}.png\"");
            } else if (key == "cut") {
                d.from = FramesFrom::cut, d.source.clear();
                if (!n.is_array() || n.items().empty()) r.say(n, "a cut is a list of shots", "cut: [{ animation: \"01.animation.xdef.json\", seconds: 4 }]");
                else
                    for (const Node& one : n.items()) {
                        if (!one.is_object()) {
                            r.say(one, "a shot is { <source>: <file>, seconds, start, dissolve, with }");
                            continue;
                        }
                        Shot shot;
                        for (const auto& [word, value] : one.members()) {
                            if (std::ranges::find(shot_words, word) != shot_words.end()) continue;
                            if (!shot.kind.empty()) {
                                // One of the two is a word of the shot's own, misspelt, more often than not.
                                const std::string other(mlibs::names::nearest(word, shot_words).starts_with("did you mean") ? std::string_view(word) : std::string_view(shot.kind));
                                r.say(value, std::format("a shot draws one thing: `{}` and `{}` are two", shot.kind, word),
                                      std::format("its own words are seconds, start, dissolve and with: {}", mlibs::names::nearest(other, shot_words)));
                                continue;
                            }
                            shot.kind = word;
                            if (auto s = r.source(value, std::format("a shot's `{}`", word), std::format("{}: \"01.{}.xdef.json\"", word, word))) shot.source = *s;
                        }
                        if (shot.kind.empty()) r.say(one, "a shot draws something: a source by its name", "{ animation: \"01.animation.xdef.json\", seconds: 4 }");
                        shot.with = own(one["with"]);
                        if (auto s = r.number(one["seconds"], "a shot's `seconds`", {0.001, 24 * 3600})) shot.seconds = *s;
                        if (auto s = r.number(one["start"], "a shot's `start`", {0, 24 * 3600})) shot.start = *s;
                        if (auto s = r.number(one["dissolve"], "a shot's `dissolve`", {0, 60})) shot.dissolve = *s;
                        if (shot.dissolve > 0 && d.cut.empty()) r.say(one["dissolve"], "the first shot has none before it to come from");
                        if (shot.dissolve > 0 && shot.seconds > 0 && shot.dissolve > shot.seconds) r.say(one["dissolve"], "a dissolve is no longer than its shot");
                        d.cut.push_back(std::move(shot));
                    }
            } else {
                d.from = FramesFrom::source, d.kind = key;
                if (auto s = r.source(n, std::format("`{}`", key), std::format("{}: \"intro.{}.xdef.json\"", key, key))) d.source = *s;
            }
        }
        if (named.empty()) r.say(f, std::string(origins), "from: { card: \"sync\" }");
        if (const Node w = f["with"]) {
            if (d.from == FramesFrom::source) d.with = own(w);
            else r.say(w, d.from == FramesFrom::cut ? std::string("a cut's shots each have their own `with`") : std::format("`{}` reads no `with`", named));
        }
    }
    // The card and PNG files have no length of their own: said, or a sound's timeline's.
    if (!secs && !frames && !(v["audio"].is_object() && v["audio"]["timeline"]) && (d.from == FramesFrom::card || d.from == FramesFrom::png))
        r.say(v, "a video says how long: `seconds` or `frames` (or its sound's timeline does, or what it is of)", "seconds: 3");

    if (const Node a = v["audio"]; r.object(a, audio_keys, "`audio`")) {
        d.audio = true;
        if (auto rate = r.whole(a["rate"], "`rate`", {8000, 192000})) d.rate = static_cast<std::int32_t>(*rate);
        if (auto m = r.source(a["music"], "`music`", "music: \"src/theme.ts\"")) d.music = *m;
        if (auto s = r.source(a["sounds"], "`sounds`", "sounds: \"src/sounds.ts\"")) d.sounds = *s;
        if (auto t = r.name(a["timeline"], "`timeline`", "timeline: \"main.show.timeline.xdef.json\"")) d.timeline = *t;
        if (!d.timeline.empty() && (!d.music.empty() || a["cues"])) r.say(a["timeline"], "a sound is a timeline's or its own music and cues, not both");
        if (auto x = r.boolean(a["beeps"], "`beeps`")) d.beeps = *x;
        if (const Node i = a["intensity"]) {
            if (i.is_array()) {
                for (const Node& t : i.items()) {
                    if (!t.is_object()) {
                        r.say(t, "an intensity is { at: <seconds>, value: <0–1> }");
                        continue;
                    }
                    r.object(t, {"at", "value"}, "an intensity");
                    Intensity c;
                    if (auto at = r.number(t["at"], "an intensity's `at`", {0, 24 * 3600})) c.at = *at;
                    if (auto x = r.number(t["value"], "an intensity's `value`", {0, 1})) c.value = static_cast<float>(*x);
                    else if (!t["value"]) r.say(t, "an intensity has a `value`");
                    d.intensity.push_back(c);
                }
            } else if (auto x = r.number(i, "`intensity`", {0, 1})) d.intensity.push_back({0, static_cast<float>(*x)});
        }
        if (const Node rec = a["recordings"]; rec && !rec.is_object()) r.say(rec, "`recordings` is an object");
        for (const auto& [name, f] : a["recordings"].members_by_key())
            if (auto s = r.name(f, std::format("recording `{}`", name), "voice: \"voice.wav\"")) d.recordings[name] = *s;
        for (const Node& one : r.list(a["laid"], "`laid`", "laid: [{ file: \"theme.wav\", at: 0, from: 4.6, to: 35, fade_out: 0.5 }]")) {
            if (!one.is_object()) {
                r.say(one, "a recording laid is { file, at, from, to, gain, fade_in, fade_out }");
                continue;
            }
            r.object(one, {"file", "at", "from", "to", "gain", "fade_in", "fade_out"}, "a recording laid");
            Laid made;
            if (auto s = r.name(one["file"], "its `file`", "file: \"theme.wav\"")) made.file = *s;
            else if (!one["file"]) r.say(one, "a recording laid has a `file`");
            for (const auto [name, into] : {std::pair{"at", &made.at}, std::pair{"from", &made.from}, std::pair{"to", &made.to}, std::pair{"fade_in", &made.fade_in}, std::pair{"fade_out", &made.fade_out}})
                if (auto s = r.number(one[name], std::format("its `{}`", name), {0, 24 * 3600})) *into = *s;
            if (auto g = r.number(one["gain"], "its `gain`", {0, 16})) made.gain = static_cast<float>(*g);
            if (made.to > 0 && made.to <= made.from) r.say(one["to"], "`to` is after `from` in the recording");
            d.laid.push_back(std::move(made));
        }
        d.effects = audio::read_effects(*doc, a["effects"], r.problems);
        for (const Node& t : r.list(a["cues"], "`cues`", "cues: [{ sound: \"click\", frame: 30 }]")) {
            if (!t.is_object()) {
                r.say(t, "a cue is { sound: <name>, frame: <n> } or { sound: <name>, at: <seconds> }");
                continue;
            }
            r.object(t, cue_keys, "a cue");
            SoundCue cue;
            if (auto s = r.name(t["sound"], "a cue's `sound`", "sound: \"click\"")) cue.sound = *s;
            else if (!t["sound"]) r.say(t, "a cue has a `sound`");
            if (t["at"] && t["frame"]) r.say(t["frame"], "a cue has `at` or `frame`, not both");
            else if (auto at = r.number(t["at"], "a cue's `at`", {0, 24 * 3600})) cue.at = *at;
            else if (auto fr = r.whole(t["frame"], "a cue's `frame`", {0, 24 * 3600 * 240})) cue.frame = *fr;
            if (auto g = r.number(t["gain"], "a cue's `gain`", {0, 8})) cue.gain = static_cast<float>(*g);
            if (auto p = r.number(t["pan"], "a cue's `pan`", {-1, 1})) cue.pan = static_cast<float>(*p);
            if (auto p = r.number(t["pitch"], "a cue's `pitch`", {0.125, 8})) cue.pitch = static_cast<float>(*p);
            d.cues.push_back(std::move(cue));
        }
    }
    if (!r.problems.empty()) return std::unexpected(std::move(r.problems));
    return d;
}

std::string content_snapshot(std::string_view kind, std::string_view content) { return std::format("{{\"$format\":\"{0}@1\",\"{0}\":{1}}}", kind, content); }
std::string source_name(std::string_view kind, std::string_view source) { return is_content(source) ? std::format("the film's {}", kind) : std::string(source); }

std::string write_description(const Description& d) {
    const auto said = [](std::string_view source) { return is_content(source) ? std::string(source) : mlibs::quote::json(source); };
    std::string s = "{\"$format\": \"video@1\", \"video\": {\n";
    if (!d.doc.empty()) s += std::format("  \"doc\": {},\n", mlibs::quote::json(d.doc));
    s += std::format("  \"width\": {}, \"height\": {}, \"fps\": {}, ", d.width, d.height,
                     d.fps.den == 1 ? std::format("{}", d.fps.num) : mlibs::quote::json(rate_text(d.fps)));
    if (d.seconds > 0 || d.frames > 0) s += d.seconds > 0 ? std::format("\"seconds\": {}", num(d.seconds)) : std::format("\"frames\": {}", d.frames);
    else s.resize(s.size() - 2);  // as long as its sound's timeline, or its animation
    if (d.from == FramesFrom::cut) {
        s += ",\n  \"from\": {\"cut\": [";
        for (std::size_t i = 0; i < d.cut.size(); ++i) {
            const Shot& shot = d.cut[i];
            s += std::format("{}\n    {{{}: {}", i ? "," : "", mlibs::quote::json(shot.kind), said(shot.source));
            for (const auto [name, value] : {std::pair{"seconds", shot.seconds}, std::pair{"start", shot.start}, std::pair{"dissolve", shot.dissolve}})
                if (value > 0) s += std::format(", \"{}\": {}", name, num(value));
            if (!shot.with.empty()) s += std::format(", \"with\": {}", shot.with);
            s += "}";
        }
        s += "\n  ]}";
    } else {
        const std::string_view key = d.from == FramesFrom::card ? "card" : d.from == FramesFrom::png ? "png" : std::string_view(d.kind);
        s += std::format(",\n  \"from\": {{{}: {}{}}}", mlibs::quote::json(key), d.from == FramesFrom::source ? said(d.source) : mlibs::quote::json(d.source),
                         d.with.empty() ? std::string() : std::format(", \"with\": {}", d.with));
    }
    if (d.audio) {
        std::vector<std::string> fields;
        if (d.rate != 48000) fields.push_back(std::format("\"rate\": {}", d.rate));
        if (!d.music.empty()) fields.push_back(std::format("\"music\": {}", said(d.music)));
        if (d.intensity.size() == 1 && d.intensity[0].at == 0) fields.push_back(std::format("\"intensity\": {}", num(d.intensity[0].value)));
        else if (!d.intensity.empty()) {
            std::string list = "\"intensity\": [";
            for (std::size_t i = 0; i < d.intensity.size(); ++i)
                list += std::format("{}{{\"at\": {}, \"value\": {}}}", i ? ", " : "", num(d.intensity[i].at), num(d.intensity[i].value));
            fields.push_back(list + "]");
        }
        if (!d.sounds.empty()) fields.push_back(std::format("\"sounds\": {}", said(d.sounds)));
        if (!d.timeline.empty()) fields.push_back(std::format("\"timeline\": {}", mlibs::quote::json(d.timeline)));
        if (!d.recordings.empty()) {
            std::string map = "\"recordings\": {";
            bool first = true;
            for (const auto& [k, f] : d.recordings) map += std::format("{}{}: {}", std::exchange(first, false) ? "" : ", ", mlibs::quote::json(k), mlibs::quote::json(f));
            fields.push_back(map + "}");
        }
        if (!d.laid.empty()) {
            std::string list = "\"laid\": [";
            for (std::size_t i = 0; i < d.laid.size(); ++i) {
                const Laid& one = d.laid[i];
                list += std::format("{}\n    {{\"file\": {}", i ? "," : "", mlibs::quote::json(one.file));
                for (const auto [name, value] : {std::pair{"at", one.at}, std::pair{"from", one.from}, std::pair{"to", one.to}, std::pair{"fade_in", one.fade_in}, std::pair{"fade_out", one.fade_out}})
                    if (value > 0) list += std::format(", \"{}\": {}", name, num(value));
                if (one.gain != 1) list += std::format(", \"gain\": {}", num(one.gain));
                list += "}";
            }
            fields.push_back(list + "\n  ]");
        }
        if (!d.cues.empty()) {
            std::string list = "\"cues\": [";
            for (std::size_t i = 0; i < d.cues.size(); ++i) {
                const SoundCue& c = d.cues[i];
                list += std::format("{}\n    {{\"sound\": {}, ", i ? "," : "", mlibs::quote::json(c.sound));
                list += c.frame >= 0 ? std::format("\"frame\": {}", c.frame) : std::format("\"at\": {}", num(c.at));
                if (c.gain != 1) list += std::format(", \"gain\": {}", num(c.gain));
                if (c.pan != 0) list += std::format(", \"pan\": {}", num(c.pan));
                if (c.pitch != 1) list += std::format(", \"pitch\": {}", num(c.pitch));
                list += "}";
            }
            fields.push_back(list + "\n  ]");
        }
        if (!d.effects.empty()) {
            std::string list = "\"effects\": [";
            for (std::size_t i = 0; i < d.effects.size(); ++i) list += (i ? ", " : "") + audio::write_effect(d.effects[i]);
            fields.push_back(list + "]");
        }
        if (d.beeps) fields.push_back("\"beeps\": true");
        s += ",\n  \"audio\": {";
        for (std::size_t i = 0; i < fields.size(); ++i) s += (i ? ", " : "") + fields[i];
        s += "}";
    }
    return s + "\n}}\n";
}

}  // namespace meng::video
