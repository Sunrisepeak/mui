// Reading and writing sounds: the JSON `sounds({…})` gives
// (D-139), every problem at its JSON pointer and its line and column.
module meng.audio;

import std;
import mlibs.xdef;
import mlibs.json.reader;
import mlibs.names;
import :detail;

namespace meng::audio {

std::size_t detail::distance(std::string_view a, std::string_view b) { return mlibs::names::distance(a, b); }

std::string detail::nearest(std::string_view name, std::span<const std::string_view> options) { return mlibs::names::nearest(name, options); }

namespace {

constexpr std::array<std::string_view, 4> sound_keys{"gain", "bus", "layers", "doc"};
constexpr std::array<std::string_view, 14> layer_keys{"wave", "at", "length", "pitch", "envelope", "filter", "gain", "pan", "drive", "seed", "recording", "speed", "doc", "name"};
constexpr std::array<std::string_view, 5> envelope_keys{"attack", "hold", "decay", "sustain", "release"};
constexpr std::array<std::string_view, 3> filter_keys{"kind", "cutoff", "q"};
using detail::filters;
using detail::nearest;
using detail::layer_waves;

using mlibs::json::Node;

struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    // A number, or [from, to].
    std::optional<std::array<float, 2>> glide(const Node& n, std::string_view what, mlibs::json::Range range) {
        if (!n) return std::nullopt;
        if (n.is_array()) {
            if (n.size() != 2) {
                say(n, std::format("{} is a number, or [from, to]", what), "pitch: [180, 60]");
                return std::nullopt;
            }
            auto x = number(n[0], what, range), y = number(n[1], what, range);
            if (!x || !y) return std::nullopt;
            return std::array<float, 2>{static_cast<float>(*x), static_cast<float>(*y)};
        }
        auto x = number(n, what, range);
        if (!x) return std::nullopt;
        return std::array<float, 2>{static_cast<float>(*x), static_cast<float>(*x)};
    }
    Layer layer(const Node& t, std::string_view where) {
        object(t, layer_keys, std::format("{}'s layer", where));
        Layer l;
        if (auto k = choice(t["wave"], layer_waves, "a wave")) l.wave = static_cast<Wave>(*k);
        if (auto v = number(t["at"], "a layer's `at` (seconds)", {0, 60})) l.at = static_cast<float>(*v);
        if (l.wave == Wave::recording) {  // a recording plays to its end unless cut short, held at its level
            l.length = 0;
            l.envelope.sustain = 1;
            if (const Node rn = t["recording"]) {
                if (auto name = rn.text(); name && !name->empty()) l.recording = *name;
                else say(rn, "a layer's `recording` is a recording's name", "recording: \"fight\"");
            } else {
                say(t, "a recording's layer names its recording", "wave: \"recording\", recording: \"fight\"");
            }
            if (auto v = glide(t["speed"], "a layer's `speed` (1: as recorded)", {0.05, 8})) l.speed = *v;
        } else {
            for (std::string_view k : {"recording", "speed"})
                if (const Node n = t[k]) say(n, std::format("`{}` is a recording's layer's", k), "wave: \"recording\"");
        }
        if (auto v = number(t["length"], "a layer's `length` (seconds)", {0.001, 60})) l.length = static_cast<float>(*v);
        if (auto v = glide(t["pitch"], "a layer's `pitch` (Hz)", {1, 20000})) l.pitch = *v;
        if (const Node e = t["envelope"]; object(e, envelope_keys, "an envelope", "envelope: { attack: 0.002, decay: 0.1, sustain: 0, release: 0.02 }")) {
                if (auto v = number(e["attack"], "an envelope's `attack`", {0, 60})) l.envelope.attack = static_cast<float>(*v);
                if (auto v = number(e["hold"], "an envelope's `hold`", {0, 60})) l.envelope.hold = static_cast<float>(*v);
                if (auto v = number(e["decay"], "an envelope's `decay`", {0, 60})) l.envelope.decay = static_cast<float>(*v);
                if (auto v = number(e["sustain"], "an envelope's `sustain` (0–1)", {0, 1})) l.envelope.sustain = static_cast<float>(*v);
                if (auto v = number(e["release"], "an envelope's `release`", {0, 60})) l.envelope.release = static_cast<float>(*v);
        }
        if (const Node f = t["filter"]; object(f, filter_keys, "a filter", "filter: { kind: \"lowpass\", cutoff: [3000, 600], q: 0.7 }")) {
                if (auto k = choice(f["kind"], filters, "a filter")) l.filter = static_cast<FilterKind>(*k);
                if (auto v = glide(f["cutoff"], "a filter's `cutoff` (Hz)", {10, 24000})) l.cutoff = *v;
                if (auto v = number(f["q"], "a filter's `q`", {0.05, 40})) l.q = static_cast<float>(*v);
        }
        if (auto v = number(t["gain"], "a layer's `gain`", {0, 8})) l.gain = static_cast<float>(*v);
        if (auto v = number(t["pan"], "a layer's `pan` (−1–1)", {-1, 1})) l.pan = static_cast<float>(*v);
        if (auto v = number(t["drive"], "a layer's `drive` (0–1)", {0, 1})) l.drive = static_cast<float>(*v);
        if (auto v = number(t["seed"], "a layer's `seed`", {1, 4294967295.0})) l.seed = static_cast<std::uint32_t>(*v);
        return l;
    }
};

// A number as JSON writes it: a float's shortest digits ("0.1", not "0.10000000149011612").
std::string num(float v) { return std::format("{}", v); }

std::string json_text(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default: out += c;
        }
    }
    return out + "\"";
}

}  // namespace

std::expected<std::vector<Sound>, std::vector<mlibs::json::Problem>> read_sounds(std::string_view text, std::string_view file) {
    auto doc = mlibs::json::Document::parse(text, std::string(file));
    if (!doc) return std::unexpected(std::vector<mlibs::json::Problem>{doc.error()});
    Reading r(*doc);
    const Node root = doc->root();
    constexpr std::string_view shape = "{ \"$format\": \"sound@1\", \"sound\": { <name>: { layers: [ … ] } } }, as sounds({ … }) evaluates";
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "sound", 1)) {
        r.say(root["$format"] ? root["$format"] : root, *wrong, std::string(shape));
        return std::unexpected(std::move(r.problems));
    }
    for (const auto& [key, value] : root.members())
        if (key != "sound" && key != "$format") r.say(value, std::format("a sound file has no key `{}`", key), std::string(shape));
    const Node all = root["sound"];
    if (!all.is_object()) {
        r.say(all, "a sound file is an object of named sounds", std::string(shape));
        return std::unexpected(std::move(r.problems));
    }
    std::vector<Sound> sounds;
    // In name order, as they have always been numbered: a file's order changes no sound's id.
    for (const auto& [name, t] : all.members_by_key()) {
        if (!t.is_object()) {
            r.say(t, std::format("sound `{}` is an object", name));
            continue;
        }
        r.object(t, sound_keys, std::format("sound `{}`", name));
        Sound s;
        s.name = name;
        if (auto g = r.number(t["gain"], "a sound's `gain`", {0, 8})) s.gain = static_cast<float>(*g);
        if (auto bus = r.text(t["bus"], "a sound's `bus`", "bus: \"sfx\"")) s.bus = *bus;
        for (const Node& l : r.list(t["layers"], "a sound's `layers`", "layers: [{ wave: \"sine\", pitch: 220, length: 0.2 }]"))
            if (l.is_object()) s.layers.push_back(r.layer(l, std::format("sound `{}`", s.name)));
            else r.say(l, "a layer is an object", "{ wave: \"sine\", pitch: 220, length: 0.2 }");
        if (s.layers.empty()) r.say(t, std::format("sound `{}` has no layer", s.name), "layers: [{ wave: \"sine\", pitch: 220, length: 0.2 }]");
        sounds.push_back(std::move(s));
    }
    if (!r.problems.empty()) return std::unexpected(std::move(r.problems));
    return sounds;
}

std::string write_sounds(std::span<const Sound> sounds) {
    std::string s = "{\"$format\": \"sound@1\", \"sound\": {";
    for (std::size_t index = 0; index < sounds.size(); ++index) {
        const Sound& sound = sounds[index];
        s += std::format("{}\n  {}: {{", index ? "," : "", json_text(sound.name));
        if (sound.gain != 1) s += std::format("\"gain\": {}, ", num(sound.gain));
        if (sound.bus != "sfx") s += std::format("\"bus\": {}, ", json_text(sound.bus));
        s += "\"layers\": [";
        for (std::size_t k = 0; k < sound.layers.size(); ++k) {
            const Layer& l = sound.layers[k];
            s += std::format("{}\n    {{\"wave\": \"{}\"", k ? "," : "", layer_waves[static_cast<std::size_t>(l.wave)]);
            if (l.wave == Wave::recording) {
                s += std::format(", \"recording\": {}", json_text(l.recording));
                if (l.speed != std::array<float, 2>{1, 1}) s += std::format(", \"speed\": [{}, {}]", num(l.speed[0]), num(l.speed[1]));
            }
            if (l.at != 0) s += std::format(", \"at\": {}", num(l.at));
            if (l.wave != Wave::recording || l.length > 0) s += std::format(", \"length\": {}", num(l.length));
            if (l.wave != Wave::recording) s += std::format(", \"pitch\": [{}, {}]", num(l.pitch[0]), num(l.pitch[1]));
            const Envelope& e = l.envelope;
            s += std::format(", \"envelope\": {{\"attack\": {}, \"hold\": {}, \"decay\": {}, \"sustain\": {}, \"release\": {}}}", num(e.attack), num(e.hold),
                             num(e.decay), num(e.sustain), num(e.release));
            if (l.filter != FilterKind::none)
                s += std::format(", \"filter\": {{\"kind\": \"{}\", \"cutoff\": [{}, {}], \"q\": {}}}", filters[static_cast<std::size_t>(l.filter)],
                                 num(l.cutoff[0]), num(l.cutoff[1]), num(l.q));
            if (l.gain != 1) s += std::format(", \"gain\": {}", num(l.gain));
            if (l.pan != 0) s += std::format(", \"pan\": {}", num(l.pan));
            if (l.drive != 0) s += std::format(", \"drive\": {}", num(l.drive));
            if (l.seed != 1) s += std::format(", \"seed\": {}", l.seed);
            s += "}";
        }
        s += "\n  ]}";
    }
    return s + "\n}}\n";
}

}  // namespace meng::audio
