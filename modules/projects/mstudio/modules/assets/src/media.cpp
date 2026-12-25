// mstudio.assets (assets.cppm): sound imported (the plan 2026-12-21's AS4). A sound is a WAV file (read by
// mlibs.signal: 8-, 16-, 24-bit PCM or 32-bit float), kept as it came, so the same file is the same block; what it
// says of time is found by mlibs.signal and kept in its facts: the tempo, the beats and the onsets, in seconds to the
// millisecond. The asset's time (the design facet `time`) carries them as markers, so a timeline shows them and a step
// aligns to them.
module mstudio.assets;

import std;
import meng.agent;
import mlibs.json;
import mlibs.signal;

namespace mstudio::assets {

namespace {

using meng::agent::json_text;

std::span<const std::byte> bytes_of(std::string_view text) { return {reinterpret_cast<const std::byte*>(text.data()), text.size()}; }

// Seconds to the millisecond, as a fact keeps them: the same file, the same text.
std::string seconds(double value) { return std::format("{:.3f}", std::round(value * 1000.0) / 1000.0); }

std::string events(const std::vector<mlibs::signal::Event>& found) {
    std::string out = "[";
    for (std::size_t index = 0; index < found.size(); ++index) out += std::format("{}{}", index ? "," : "", seconds(found[index].seconds));
    return out + "]";
}

// What the sound says of time: its tempo, beats and onsets.
std::string timing(std::span<const float> samples, double rate, int channels) {
    const mlibs::signal::Analysis analysis = mlibs::signal::analyze({.samples = samples, .rate = static_cast<double>(rate), .channels = channels});
    return std::format(R"("tempo":{{"bpm":{},"confidence":{}}},"beats":{},"onsets":{})", seconds(analysis.tempo.bpm), seconds(analysis.tempo.confidence),
                       events(analysis.beats), events(analysis.onsets));
}

bool is_wav(std::string_view bytes) { return bytes.size() > 12 && bytes.starts_with("RIFF") && bytes.substr(8, 4) == "WAVE"; }

}  // namespace

std::optional<std::expected<Imported, std::string>> import_media(std::string_view bytes) {
    if (!is_wav(bytes)) return std::nullopt;
    auto sound = mlibs::signal::read_wav(bytes_of(bytes));
    if (!sound) return std::unexpected(std::format("the WAV file does not read: {}", sound.error()));
    const mlibs::signal::Audio audio = sound->audio();
    return Imported{.kind = "sound", .format = "audio/wav", .bytes = std::string(bytes),
                    .facts = std::format(R"({{"duration":{},"rate":{},"channels":{},{}}})", seconds(audio.seconds()), sound->rate, sound->channels,
                                         timing(sound->samples, sound->rate, sound->channels)),
                    .importer = "mstudio.sound@1"};
}

std::expected<meng::agent::DesignTime, std::string> media_time(const Description& description) {
    // A still (an image, a font, a drawing): no length and no markers.
    if (description.kind != "sound" && description.kind != "video") return meng::agent::DesignTime{.duration = 0, .rate = 60, .markers = {}, .spans = {}};
    auto parsed = mlibs::json::Document::parse(description.facts, "facts");
    if (!parsed) return std::unexpected(std::format("`{}`'s facts do not read", description.id));
    const auto facts = parsed->root();
    meng::agent::DesignTime time{.duration = facts["duration"].number().value_or(0), .rate = facts["frame_rate"].number().value_or(0), .markers = {}, .spans = {}};
    if (time.rate <= 0) time.rate = 60;
    std::size_t count = 0;
    for (const auto& beat : facts["beats"].items()) time.markers.push_back({.name = std::format("beat {}", ++count), .time = beat.number().value_or(0)});
    count = 0;
    for (const auto& onset : facts["onsets"].items()) time.markers.push_back({.name = std::format("onset {}", ++count), .time = onset.number().value_or(0)});
    std::ranges::stable_sort(time.markers, {}, &meng::agent::TimeMarker::time);
    return time;
}

}  // namespace mstudio::assets
