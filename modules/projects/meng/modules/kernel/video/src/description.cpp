// A description's sound track and frames.
module meng.video;

import std;
import mlibs.json;
import mcpplibs.os;
import mlibs.image;
import meng.audio;
import mlibs.math;
import mlibs.signal;
import mlibs.trace;
import hanim.timeline;

namespace meng::video {

namespace {

mlibs::json::Problem problem(std::string_view file, std::string message, std::string hint = {}) { return {.file = std::string(file), .message = std::move(message), .hint = std::move(hint)}; }

// PNG files, one a frame.
class PngFrames final : public FrameSource {
public:
    PngFrames(std::filesystem::path base, std::string pattern, std::int32_t width, std::int32_t height)
        : base_(std::move(base)), pattern_(std::move(pattern)), width_(width), height_(height) {}
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        const std::string name = *frame_name(pattern_, index);
        auto img = mlibs::image::load(base_ / mcpplibs::os::fs::from_utf8(name));
        if (!img) return std::unexpected(std::format("{}: {}", name, img.error()));
        if (img->width != width_ || img->height != height_)
            return std::unexpected(std::format("{} is {} × {}, the video {} × {}", name, img->width, img->height, width_, height_));
        image_ = std::move(*img);
        return mlibs::image::view(image_);
    }

private:
    std::filesystem::path base_;
    std::string           pattern_;
    std::int32_t          width_, height_;
    mlibs::image::Image        image_;
};

// Where each shot of a cut stands in the film's frames: `whole`, from here on it is seen alone.
struct Placing {
    std::int64_t first = 0, last = 0, whole = 0, skipped = 0;
};
std::vector<Placing> placings(const Description& film) {
    std::vector<Placing> out;
    const Timing timing = film.format().timing;
    double end = 0;
    for (const Shot& shot : film.cut) {
        const double begin = end - shot.dissolve;
        end = begin + shot.seconds;
        out.push_back({.first = timing.frames_in(begin), .last = timing.frames_in(end), .whole = timing.frames_in(begin + shot.dissolve), .skipped = timing.frames_in(shot.start)});
    }
    return out;
}
// How much of a shot coming in through a dissolve is laid over the one before, at a frame before it is alone.
float share_of(const Placing& shot, std::int64_t index) { return static_cast<float>(index - shot.first + 1) / static_cast<float>(shot.whole - shot.first + 1); }

// Shots one after another, those of a dissolve over one another.
class CutFrames final : public FrameSource {
public:
    CutFrames(const Description& description, ShotOpener open, std::function<bool(const Description&)> ahead)
        : film_(description), open_(std::move(open)), ahead_(std::move(ahead)) {
        for (const Placing& shot : placings(film_)) static_cast<Placing&>(placed_.emplace_back()) = shot;
    }
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        std::optional<mlibs::image::View> shown;
        for (std::size_t which = 0; which < placed_.size(); ++which) {
            Placed& shot = placed_[which];
            if (index >= shot.last || index < shot.first) {
                if (index >= shot.last) shot.frames.reset();
                continue;
            }
            const std::int64_t own = shot.skipped + index - shot.first;
            if (shot.frames && own < shot.asked && shot.frames->forward_only()) shot.frames.reset();
            if (!shot.frames) {
                auto opened = shot.coming.valid() ? shot.coming.get() : opened_at(which, own);
                if (!opened) return std::unexpected(std::format("{}: {}", name_of(which), opened.error()));
                shot.frames = std::move(*opened);
            }
            // The next shot is opened, and its first frames drawn, while the last of this one are asked for (in a page, which has no threads, when it is come to).
            if (which + 1 < placed_.size() && index >= shot.last - lead)
                if (Placed& next = placed_[which + 1]; !next.frames && !next.coming.valid() && (!ahead_ || ahead_(alone(which + 1))))
                    next.coming = std::async(mcpplibs::os::is_emscripten ? std::launch::deferred : std::launch::async, [this, which, first = next.skipped] {
                        auto opened = opened_at(which + 1, first);
                        if (opened) (*opened)->begin(first);
                        return opened;
                    });
            const auto drawn = shot.frames->frame(own);
            if (!drawn) return std::unexpected(std::format("{}: {}", name_of(which), drawn.error()));
            shot.asked = own;
            if (!shown || index >= shot.whole) {
                shown = *drawn;
                continue;
            }
            both_.resize(static_cast<std::size_t>(film_.width) * static_cast<std::size_t>(film_.height) * 4);
            dissolved(*shown, *drawn, share_of(shot, index), both_);
            shown = mlibs::image::View{both_.data(), film_.width, film_.height, film_.width * 4, mlibs::image::Alpha::premultiplied};
        }
        if (!shown) return std::unexpected(std::format("no shot has frame {}", index));
        return *shown;
    }

private:
    using Opened = std::expected<std::unique_ptr<FrameSource>, std::string>;
    static constexpr std::int64_t lead = 24;  // frames
    struct Placed : Placing {
        std::int64_t                 asked = 0;  // of its own frames, the last asked
        std::unique_ptr<FrameSource> frames;
        std::future<Opened>          coming;
    };
    [[nodiscard]] std::string name_of(std::size_t which) const { return std::format("shot {}, {}", which + 1, source_name(film_.cut[which].kind, film_.cut[which].source)); }
    // A film of one shot alone.
    [[nodiscard]] Description alone(std::size_t which) const {
        const Placed& shot = placed_[which];
        const Shot& one = film_.cut[which];
        Description made = film_;
        made.cut.clear(), made.from = FramesFrom::source, made.kind = one.kind, made.source = one.source, made.with = one.with;
        made.seconds = 0, made.frames = shot.skipped + shot.last - shot.first;
        return made;
    }
    // A shot's own frames.
    [[nodiscard]] Opened opened_at(std::size_t which, std::int64_t first) const { return open_(alone(which), first); }
    Description               film_;
    ShotOpener                open_;
    std::function<bool(const Description&)> ahead_;
    std::vector<Placed>       placed_;
    std::vector<std::uint8_t> both_;
};

// The whole held under `ceiling`, between its samples too: a gain that comes down over the hundredth of a second before a
// peak and goes back over a fifth after it.
void held_under(std::vector<float>& samples, std::int32_t rate, float ceiling) {
    const std::size_t count = samples.size() / 2;
    std::vector<float> gain = mlibs::signal::peaks({.samples = samples, .rate = static_cast<double>(rate), .channels = 2});
    for (float& one : gain) one = one > ceiling ? ceiling / one : 1;
    const float down = 1 / (0.01f * static_cast<float>(rate)), up = 1 / (0.2f * static_cast<float>(rate));
    for (std::size_t at = count; at-- > 1;) gain[at - 1] = std::min(gain[at - 1], gain[at] + down);
    for (std::size_t at = 1; at < count; ++at) gain[at] = std::min(gain[at], gain[at - 1] + up);
    for (std::size_t at = 0; at < count; ++at) samples[2 * at] *= gain[at], samples[2 * at + 1] *= gain[at];
}

std::expected<Heard, std::string> read_recording(const std::filesystem::path& file, const SoundReader& sound) {
    if (sound) return sound(file);
    const auto text = mcpplibs::os::fs::read(file);
    if (!text) return std::unexpected(std::string("cannot be read"));
    auto read = mlibs::signal::read_wav(std::as_bytes(std::span(text->data(), text->size())));
    if (!read) return std::unexpected(read.error());
    return Heard{static_cast<std::int32_t>(read->rate), read->channels, std::move(read->samples)};
}

}  // namespace

Format Description::format() const {
    Format out{.width = width, .height = height, .timing = {fps, rate}, .frames = frames, .channels = audio ? 2 : 0};
    double end = 0;
    for (const Shot& shot : cut) {
        const std::int64_t begins = out.timing.frames_in(end - shot.dissolve);
        if (shot.dissolve <= 0 && begins > 0 && begins < frames) out.cuts.push_back(begins);
        end += shot.seconds - shot.dissolve;
    }
    return out;
}

std::int64_t cut_frames(const Description& description) {
    double end = 0;
    for (const Shot& shot : description.cut) end += shot.seconds - shot.dissolve;
    return description.format().timing.frames_in(end);
}

std::vector<SeenShot> shots_at(const Description& description, std::int64_t frame) {
    std::vector<SeenShot> out;
    const std::vector<Placing> shots = placings(description);
    for (std::size_t which = 0; which < shots.size(); ++which) {
        const Placing& shot = shots[which];
        if (frame < shot.first || frame >= shot.last) continue;
        if (frame >= shot.whole) out.clear();
        out.push_back({.shot = which, .frame = shot.skipped + frame - shot.first, .share = out.empty() ? 1 : share_of(shot, frame)});
    }
    return out;
}

void dissolved(const mlibs::image::View& before, const mlibs::image::View& after, float share, std::span<std::uint8_t> into) {
    // The light of a value, and the value of a light.
    struct Light {
        std::array<float, 256> of{};
        std::array<std::uint8_t, 4096> shown{};
    };
    static const Light light = [] {
        Light made;
        for (std::size_t value = 0; value < made.of.size(); ++value) made.of[value] = static_cast<float>(mlibs::math::det::pow(static_cast<double>(value) / 255, 2.2));
        for (std::size_t level = 0; level < made.shown.size(); ++level)
            made.shown[level] = static_cast<std::uint8_t>(std::lround(255 * mlibs::math::det::pow(static_cast<double>(level) / static_cast<double>(made.shown.size() - 1), 1 / 2.2)));
        return made;
    }();
    const auto top = static_cast<float>(light.shown.size() - 1);
    for (std::int32_t y = 0; y < before.height; ++y) {
        const std::uint8_t *one = before.rgba + static_cast<std::ptrdiff_t>(y) * before.stride, *other = after.rgba + static_cast<std::ptrdiff_t>(y) * after.stride;
        std::uint8_t* row = into.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(before.width) * 4;
        for (std::int32_t at = 0; at < before.width * 4; ++at)
            row[at] = at % 4 == 3 ? 255 : light.shown[static_cast<std::size_t>(std::lround((light.of[one[at]] * (1 - share) + light.of[other[at]] * share) * top))];
    }
}

std::unique_ptr<FrameSource> cut_source(const Description& description, ShotOpener open, std::function<bool(const Description&)> ahead) {
    return std::make_unique<CutFrames>(description, std::move(open), std::move(ahead));
}

std::optional<std::string> frame_name(std::string_view pattern, std::int64_t index) {
    const auto open = pattern.find('{');
    if (open == std::string_view::npos) return std::nullopt;
    const auto close = pattern.find('}', open);
    if (close == std::string_view::npos || pattern.find('{', open + 1) != std::string_view::npos || pattern.find('}', close + 1) != std::string_view::npos)
        return std::nullopt;
    std::string_view spec = pattern.substr(open + 1, close - open - 1);
    std::size_t width = 0;
    bool zero = false;
    if (!spec.empty()) {
        if (spec[0] != ':') return std::nullopt;
        spec.remove_prefix(1);
        if (spec.starts_with('0')) zero = true, spec.remove_prefix(1);
        if (!spec.empty()) {
            const auto [p, e] = std::from_chars(spec.data(), spec.data() + spec.size(), width);
            if (e != std::errc{} || p != spec.data() + spec.size() || width > 12) return std::nullopt;
        }
    }
    std::string digits = std::to_string(index);
    if (digits.size() < width) digits.insert(0, width - digits.size(), zero ? '0' : ' ');
    return std::string(pattern.substr(0, open)) + digits + std::string(pattern.substr(close + 1));
}

std::expected<std::unique_ptr<FrameSource>, std::vector<mlibs::json::Problem>> frame_source(const Description& d, const std::filesystem::path& base) {
    switch (d.from) {
        case FramesFrom::card: return std::make_unique<Card>(d.format());
        case FramesFrom::png:
            if (!frame_name(d.source, 0)) return std::unexpected(std::vector{problem(d.source, "not a frame pattern", "png = \"shots/{:05}.png\"")});
            return std::make_unique<PngFrames>(base, d.source, d.width, d.height);
        case FramesFrom::source:
        case FramesFrom::cut: break;
    }
    return std::unexpected(std::vector{problem(d.source, "a source's frames are drawn by a composition", "meng video render (omui's views and hanim's documents composed in)")});
}

namespace {

// A module's address (`src/theme.ts`, `src/theme.ts#chorus`): evaluated by a tool, not by this package.
bool is_module(std::string_view name) { return name.substr(0, name.find('#')).ends_with(".ts"); }
constexpr std::string_view evaluated_elsewhere = "code: the video command evaluates it (`meng video`), or name its JSON (`xdef snapshot`)";

// Whether a piece laid is a score — declared data, played here — and not a recording.
bool is_score(std::string_view name) { return is_content(name) || is_module(name) || name.ends_with(".json"); }

// A score heard alone: its samples from `begin` to `until`, its intensity cued at the film's moments (`offset`: the film's
// sample its own first falls on). What is before `begin` is played and let go: a score is not sought.
std::expected<Heard, std::vector<mlibs::json::Problem>> score_alone(std::string_view text, std::string_view named, std::int32_t rate, std::int64_t begin, std::int64_t until,
                                                                    std::int64_t offset, std::span<const Intensity> intensity) {
    audio::Mixer mixer({.rate = rate, .queue = 1024});
    const auto music = audio::read_music(text, named);
    if (!music) return std::unexpected(music.error());
    auto sequencer = audio::Sequencer::attach(*music, mixer);
    if (!sequencer) return std::unexpected(std::move(sequencer.error()));
    (*sequencer)->start(0);
    Heard heard{.rate = rate, .channels = 2, .samples = std::vector<float>(static_cast<std::size_t>(2 * std::max<std::int64_t>(0, until - begin)), 0.0f)};
    std::vector<float> before;
    std::size_t next = 0;
    const auto cued = [&](std::size_t which) { return std::llround(intensity[which].at * rate) - offset; };
    for (std::int64_t done = 0; done < until;) {
        while (next < intensity.size() && cued(next) <= done) (*sequencer)->set_intensity(intensity[next++].value);
        std::int64_t upto = std::min(until, done + 4096);
        if (next < intensity.size()) upto = std::clamp<std::int64_t>(cued(next), done + 1, upto);
        if (done < begin) {
            upto = std::min(upto, begin);
            before.assign(static_cast<std::size_t>(2 * (upto - done)), 0.0f);
            mixer.render(before);
        } else {
            mixer.render(std::span(heard.samples).subspan(static_cast<std::size_t>(2 * (done - begin)), static_cast<std::size_t>(2 * (upto - done))));
        }
        done = upto;
    }
    return heard;
}

}  // namespace

std::expected<Description, std::vector<mlibs::json::Problem>> with_timeline(Description d, const std::filesystem::path& base, const DataReader& read) {
    if (d.timeline.empty()) return d;
    const std::string name = d.timeline;
    const auto file = base / mcpplibs::os::fs::from_utf8(name);
    std::expected<std::string, std::string> text = read ? read(file) : std::expected<std::string, std::string>(std::unexpected(std::string()));
    if (!read) {
        if (is_module(name)) text = std::unexpected(std::string(evaluated_elsewhere));
        else if (auto plain = mcpplibs::os::fs::read(file))
            text = std::move(*plain);
        else text = std::unexpected(std::string("cannot be read"));
    }
    if (!text) return std::unexpected(std::vector{problem(name, std::format("the sound's timeline: {}", text.error()))});
    auto timeline = hanim::timeline::read_timeline(*text, name);
    if (!timeline) return std::unexpected(std::move(timeline.error()));
    // Its files are named from where it is: written from the description's directory.
    const std::filesystem::path beside = mcpplibs::os::fs::from_utf8(name).parent_path();
    const auto from_here = [&](std::string_view source) {
        return mcpplibs::os::fs::generic_utf8(
            beside / mcpplibs::os::fs::from_utf8(source));  // UTF-8 whatever the code page
    };
    const auto whole = timeline->duration();
    for (std::size_t of = 0; of < timeline->tracks.size(); ++of) {
        const hanim::timeline::Track& track = timeline->tracks[of];
        if (track.muted || (track.kind != hanim::timeline::Kind::audio && track.kind != hanim::timeline::Kind::events)) continue;
        for (std::size_t which = 0; which < track.clips.size(); ++which) {
            const hanim::timeline::Clip& clip = track.clips[which];
            const bool cue = clip.source.starts_with("sound:");
            if (track.kind == hanim::timeline::Kind::events || cue) {
                if (cue) d.cues.push_back({.sound = clip.source.substr(6), .at = mlibs::time::to_seconds(clip.at), .gain = clip.level});
                continue;
            }
            const auto refused = [&](std::string_view member, std::string message, std::string hint) {
                mlibs::json::Problem out = problem(name, std::move(message), std::move(hint));
                out.at = std::format("/timeline/tracks/{}/clips/{}/{}", of, which, member);
                return std::unexpected(std::vector{std::move(out)});
            };
            if (clip.speed != 1)
                return refused("speed", std::format("a sound is heard at its own speed here, not at {}", clip.speed), "leave `speed` out, and record the piece at the speed it is heard at");
            if (clip.fade.ease != hanim::ease::linear) return refused("fade/ease", "a sound fades in a straight line here", "leave the fade's `ease` out");
            // A score under the whole of it is the film's music, played on and its intensity cued; any other piece is laid.
            if (d.music.empty() && is_score(clip.source) && clip.at == 0 && clip.in == 0 && clip.level == 1 && clip.fade.in == 0 && clip.fade.out == 0 && clip.end() >= whole) {
                d.music = from_here(clip.source);
                continue;
            }
            d.laid.push_back({.file = from_here(clip.source),
                              .at = mlibs::time::to_seconds(clip.at),
                              .from = mlibs::time::to_seconds(clip.in),
                              .to = mlibs::time::to_seconds(clip.in + clip.length),
                              .fade_in = mlibs::time::to_seconds(clip.fade.in),
                              .fade_out = mlibs::time::to_seconds(clip.fade.out),
                              .gain = clip.level});
        }
    }
    if (!d.cues.empty() && d.sounds.empty())
        return std::unexpected(std::vector{problem(name, "its clips cue sounds and the description names no bank", "sounds: \"sounds.ts\"")});
    if (d.frames <= 0 && d.seconds <= 0) d.frames = Timing{d.fps, d.rate}.frames_in(mlibs::time::to_seconds(timeline->duration()));
    d.timeline.clear();
    return d;
}

std::expected<std::vector<float>, std::vector<mlibs::json::Problem>> soundtrack(const Description& described, const std::filesystem::path& base, const DataReader& read, const SoundReader& sound) {
    auto written = with_timeline(described, base, read);
    if (!written) return std::unexpected(std::move(written.error()));
    const Description& d = *written;
    // Music and sounds as their JSON: a module through `read`.
    const auto data = [&](std::string_view kind, std::string_view name) -> std::expected<std::string, std::string> {
        if (is_content(name)) return content_snapshot(kind, name);
        const auto file = base / mcpplibs::os::fs::from_utf8(name);
        if (read) return read(file);
        if (is_module(name)) return std::unexpected(std::string(evaluated_elsewhere));
        auto text = mcpplibs::os::fs::read(file);
        if (!text) return std::unexpected(std::string("cannot be read"));
        return std::move(*text);
    };
    if (!d.audio) return std::vector<float>{};
    mlibs::trace::Span span("video.soundtrack", "video");
    const Format f = d.format();
    std::vector<mlibs::json::Problem> problems;
    audio::Mixer mixer({.rate = d.rate, .queue = 1024});
    for (const auto& [name, file] : d.recordings) {
        const auto text = mcpplibs::os::fs::read(base / mcpplibs::os::fs::from_utf8(file));
        if (!text) {
            problems.push_back(problem(file, "cannot read the recording"));
            continue;
        }
        auto r = audio::read_wav(std::as_bytes(std::span(text->data(), text->size())));
        if (!r) problems.push_back(problem(file, r.error()));
        else mixer.add_recording(name, r->samples, r->rate);
    }
    if (!d.sounds.empty()) {
        const auto text = data("sound", d.sounds);
        const std::string named = source_name("sound", d.sounds);
        if (!text) problems.push_back(problem(named, std::format("the sounds: {}", text.error())));
        else if (auto sounds = audio::read_sounds(*text, named); !sounds) problems.insert(problems.end(), sounds.error().begin(), sounds.error().end());
        else
            for (const audio::Sound& s : *sounds) mixer.add(s);
    }
    for (const audio::EffectSpec& one : d.effects) mixer.add_effect("sfx", audio::effect(one, d.rate));
    std::shared_ptr<audio::Sequencer> sequencer;
    if (!d.music.empty()) {
        const auto text = data("music", d.music);
        const std::string named = source_name("music", d.music);
        if (!text) problems.push_back(problem(named, std::format("the music: {}", text.error())));
        else if (auto music = audio::read_music(*text, named); !music) problems.insert(problems.end(), music.error().begin(), music.error().end());
        else if (auto s = audio::Sequencer::attach(*music, mixer); !s) problems.insert(problems.end(), s.error().begin(), s.error().end());
        else sequencer = std::move(*s);
    }
    std::vector<Intensity> intensity = d.intensity;
    std::ranges::stable_sort(intensity, {}, &Intensity::at);
    // What of each is heard: its samples from `first` (past its own start and the film's) to `last` (no further than the
    // film goes), of a piece that ends at `end`, where its fade out ends; `heard` begins with its sample `held_from`.
    struct Part {
        Heard        heard;
        std::int64_t first = 0, last = 0, end = 0, held_from = 0;
    };
    std::vector<Part> laid;
    for (const Laid& one : d.laid) {
        const std::int64_t from = std::llround(one.from * d.rate), at = std::llround(one.at * d.rate), to = one.to > 0 ? std::llround(one.to * d.rate) : 0;
        const std::int64_t first = std::max({from, std::int64_t{0}, from - at}), film_ends = from + f.samples() - at;
        if (is_score(one.file)) {
            const std::string named = source_name("music", one.file);
            const auto text = data("music", one.file);
            if (!text) {
                problems.push_back(problem(named, std::format("the music laid: {}", text.error())));
                continue;
            }
            const std::int64_t end = one.to > 0 ? to : film_ends, last = std::max(first, std::min(end, film_ends));
            auto heard = score_alone(*text, named, d.rate, first, last, at - from, intensity);
            if (!heard) problems.insert(problems.end(), heard.error().begin(), heard.error().end());
            else laid.push_back({std::move(*heard), first, last, end, first});
            continue;
        }
        auto heard = read_recording(base / mcpplibs::os::fs::from_utf8(one.file), sound);
        if (heard && heard->rate != d.rate) heard = std::unexpected(std::format("{} samples a second, the film's sound {}: write it at that rate, or say `rate: {}`", heard->rate, d.rate, heard->rate));
        if (heard && heard->channels != 1 && heard->channels != 2) heard = std::unexpected(std::format("{} channels: one or two", heard->channels));
        if (!heard) problems.push_back(problem(one.file, std::format("the recording laid: {}", heard.error())));
        else {
            const auto held = static_cast<std::int64_t>(heard->samples.size()) / heard->channels;
            const std::int64_t end = one.to > 0 ? std::min(held, to) : held;
            laid.push_back({std::move(*heard), first, std::min(end, film_ends), end, 0});
        }
    }
    // Every cue on its sample.
    struct Play {
        std::int64_t   at;
        std::int32_t   sound;
        const SoundCue* cue;
    };
    std::vector<Play> plays;
    for (const SoundCue& c : d.cues) {
        const std::int32_t id = mixer.find(c.sound);
        if (id < 0) {
            problems.push_back(problem(d.sounds.empty() ? std::string("audio") : source_name("sound", d.sounds), std::format("no sound `{}` to cue", c.sound),
                                       d.sounds.empty() ? "sounds: \"src/sounds.ts\"" : ""));
            continue;
        }
        plays.push_back({c.frame >= 0 ? f.timing.sample_of(c.frame) : std::llround(c.at * d.rate), id, &c});
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    std::ranges::stable_sort(plays, {}, &Play::at);

    const std::int64_t total = f.samples();
    std::vector<float> out(static_cast<std::size_t>(2 * total), 0.0f);
    if (sequencer) sequencer->start(0);
    std::size_t next_play = 0, next_level = 0;
    constexpr std::int64_t chunk = 4096;
    for (std::int64_t done = 0; done < total;) {
        while (next_level < intensity.size() && std::llround(intensity[next_level].at * d.rate) <= done) {
            if (sequencer) sequencer->set_intensity(intensity[next_level].value);
            ++next_level;
        }
        std::int64_t until = std::min(total, done + chunk);
        if (next_level < intensity.size()) until = std::clamp<std::int64_t>(std::llround(intensity[next_level].at * d.rate), done + 1, until);
        // The plays that begin in this stretch: the mixer starts each on its sample.
        while (next_play < plays.size() && plays[next_play].at < until) {
            const Play& p = plays[next_play++];
            mixer.play(p.sound, p.at, p.cue->gain, p.cue->pan, p.cue->pitch);
        }
        mixer.render(std::span(out).subspan(static_cast<std::size_t>(2 * done), static_cast<std::size_t>(2 * (until - done))));
        done = until;
    }
    // What is laid under it, each part on its sample; the sum held under 1.5 dB below the most there is, so that with the half
    // a decibel a lossy code adds it stays a decibel below: as much quieter as its loudest moment asks, the moments about it
    // too, so that nothing is cut off.
    for (std::size_t which = 0; which < laid.size(); ++which) {
        const Laid& one = d.laid[which];
        const Part& part = laid[which];
        const auto channels = static_cast<std::int64_t>(part.heard.channels);
        const std::int64_t from = std::llround(one.from * d.rate), at = std::llround(one.at * d.rate);
        for (std::int64_t sample = part.first; sample < part.last; ++sample) {
            const std::int64_t into = at + sample - from;
            const auto faded = [&](std::int64_t gone, double seconds) { return seconds > 0 ? static_cast<float>(std::min(1.0, static_cast<double>(gone) / (seconds * d.rate))) : 1.0f; };
            const float level = one.gain * faded(sample - from, one.fade_in) * faded(part.end - 1 - sample, one.fade_out);
            for (std::int64_t side = 0; side < 2; ++side) out[static_cast<std::size_t>(2 * into + side)] += level * part.heard.samples[static_cast<std::size_t>((sample - part.held_from) * channels + std::min(side, channels - 1))];
        }
    }
    if (!laid.empty()) held_under(out, d.rate, 0.84f);
    if (d.beeps) {
        const std::vector<float> beeps = card_track({.width = d.width, .height = d.height, .timing = f.timing, .frames = f.frames, .channels = 2});
        for (std::size_t i = 0; i < out.size(); ++i) out[i] += beeps[i];
    }
    return out;
}

}  // namespace meng::video
