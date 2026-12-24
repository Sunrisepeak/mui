// meng.video.tool — films without a GUI for people, agents and CI: the subject `video`, its catalog's operations
// (video.ops.xdef.ts). Moved here from omui's command line (convergence plan RC3.3): a film is meng.video's;
// only a view's frames are omui's, given through Sources by a composition.
module meng.video.tool;

import std;
import mlibs.json;
import mlibs.names;
import meng.agent;
import mlibs.image;
import mlibs.xdef.tool;
import mlibs.ts;
import meng.audio;
import mcpplibs.os;
import openas;
import nlohmann.json;
import meng.video;
import meng.video.webm;
import meng.audio;

namespace meng::video::tool {

namespace {

namespace vid = meng::video;
using Json = nlohmann::json;

// A report built a field at a time (the records the operations write).
struct Record {
    Json json = Json::object();
    template <class T>
    Record& set(std::string_view key, T&& value) {
        json[std::string(key)] = std::forward<T>(value);
        return *this;
    }
};

std::string utf8(const std::filesystem::path& path) {
    const std::u8string u = path.generic_u8string();
    return {reinterpret_cast<const char*>(u.data()), u.size()};
}

// What a program of films offers a module by name where no workspace does: this subject's own, and the composition's.
std::vector<mlibs::ts::NamedModule> modules_of(const Sources& sources) {
    std::vector<mlibs::ts::NamedModule> out{{"meng/video", std::string(vid::typescript())}, {"meng/audio", std::string(meng::audio::typescript())}};
    out.insert(out.end(), sources.modules.begin(), sources.modules.end());
    return out;
}
// A file a description names, as its reader takes it.
vid::DataReader reader(const Sources& sources) {
    return [&sources](const std::filesystem::path& file) -> std::expected<std::string, std::string> {
        auto content = mlibs::xdef::content(mcpplibs::os::fs::utf8(file), modules_of(sources));
        if (!content) return std::unexpected(content.error());
        return content->text();
    };
}

// A number that is the whole word (`5x` and `abc` are none).
template <class Number>
bool whole(std::string_view word, Number& value) {
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    return error == std::errc{} && end == word.data() + word.size();
}

std::string hex(std::uint64_t h) { return std::format("{:016x}", h); }

Json problems_value(std::span<const mlibs::json::Problem> problems) {
    Json list = Json::array();
    for (const mlibs::json::Problem& p : problems) {
        Json v{{"file", p.file}, {"line", p.line}, {"column", p.column}, {"at", p.at}, {"message", p.message}};
        if (!p.hint.empty()) v["hint"] = p.hint;
        v["text"] = p.text();
        list.push_back(std::move(v));
    }
    return list;
}

int print(std::ostream& out, const Json& report, int code) {
    out << report.dump() << '\n';
    return code;
}

int print(std::ostream& out, const Record& report, int code) { return print(out, report.json, code); }

int failed(std::ostream& out, Json report, std::string message) {
    report["ok"] = false;
    report["error"] = std::move(message);
    return print(out, report, 1);
}
int failed(std::ostream& out, Record report, std::string message) { return failed(out, std::move(report.json), std::move(message)); }

// No pictures (a WAV alone): nothing drawn.
class NoFrames final : public vid::FrameSource {
public:
    std::expected<mlibs::image::View, std::string> frame(std::int64_t) override { return mlibs::image::View{pixel_.data(), 1, 1, 4, mlibs::image::Alpha::straight}; }

private:
    std::array<std::uint8_t, 4> pixel_{0, 0, 0, 255};
};

struct Loaded {
    vid::Description      d;
    std::filesystem::path file, base;
    std::string           name, text;  // the description's, where it is one: a problem's line in it
    std::map<std::string, Source::Extent, std::less<>> extents;  // of a cut's sources, by what names them (`source_of`)
};
std::string source_of(const vid::Description& shot) { return std::format("{}|{}|{}", shot.kind, shot.with, shot.source); }

// A shot of another shape than its film: whole, as large as fits, in the middle of black.
class Framed final : public vid::FrameSource {
public:
    Framed(std::unique_ptr<vid::FrameSource> shot, int width, int height) : shot_(std::move(shot)), width_(width), height_(height) {}
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        const auto drawn = shot_->frame(index);
        if (!drawn) return drawn;
        const std::size_t row = static_cast<std::size_t>(width_) * 4;
        pixels_.assign(row * static_cast<std::size_t>(height_), 0);
        for (std::size_t alpha = 3; alpha < pixels_.size(); alpha += 4) pixels_[alpha] = 255;
        const int left = (width_ - drawn->width) / 2, top = (height_ - drawn->height) / 2;
        for (int y = 0; y < drawn->height; ++y) {
            const std::uint8_t* const from = drawn->rgba + static_cast<std::ptrdiff_t>(y) * drawn->stride;
            std::uint8_t* const to = pixels_.data() + row * static_cast<std::size_t>(top + y) + static_cast<std::size_t>(left) * 4;
            for (std::size_t at = 0; at < static_cast<std::size_t>(drawn->width) * 4; ++at) to[at] = at % 4 == 3 ? std::uint8_t{255} : from[at];
        }
        return mlibs::image::View{pixels_.data(), width_, height_, width_ * 4, mlibs::image::Alpha::premultiplied};
    }
    void begin(std::int64_t index) override { shot_->begin(index); }
    [[nodiscard]] bool forward_only() const noexcept override { return shot_->forward_only(); }

private:
    std::unique_ptr<vid::FrameSource> shot_;
    int                               width_, height_;
    std::vector<std::uint8_t>         pixels_;
};

// The kinds of the sources a description draws, each once.
std::vector<std::string_view> kinds_of(const vid::Description& d) {
    std::vector<std::string_view> out;
    if (d.from == vid::FramesFrom::source) out.push_back(d.kind);
    if (d.from == vid::FramesFrom::cut)
        for (const vid::Shot& shot : d.cut)
            if (std::ranges::find(out, shot.kind) == out.end()) out.push_back(shot.kind);
    return out;
}

// What is wrong with a source of the film, at its place in the description: `key` under the shot's (none: under `from`).
mlibs::json::Problem placed(const Loaded& l, std::optional<std::size_t> shot, std::string_view key, std::string message, std::string hint) {
    const std::string at = shot ? std::format("/video/from/cut/{}/{}", *shot, key) : std::format("/video/from/{}", key);
    if (!l.text.empty())
        if (const auto document = mlibs::json::Document::parse(l.text, l.name))
            if (const mlibs::json::Node node = document->root().at(at)) return document->problem(node, std::move(message), std::move(hint));
    return {.file = l.name, .at = at, .message = std::move(message), .hint = std::move(hint)};
}

// Why no source draws a kind, and the way out.
mlibs::json::Problem unknown(const Loaded& l, std::optional<std::size_t> shot, std::string_view kind, const Sources& sources) {
    std::vector<std::string_view> there{"card", "png", "cut"};
    std::string named;
    for (const auto& [name, source] : sources.kinds) {
        there.push_back(name);
        named += std::format("{}`{}`", named.empty() ? "" : ", ", name);
    }
    if (kind == "view" || kind == "animation")
        return placed(l, shot, kind, std::format("no source draws `{}` here: its frames are {}'s — run this through meng (`meng video.render …`), or render the frames to PNG files and describe those", kind,
                                                 kind == "view" ? "omui" : "hanim"),
                      named.empty() ? std::string() : std::format("there are {}", named));
    return placed(l, shot, kind, std::format("no source draws `{}` here{}", kind, named.empty() ? std::string() : std::format(": there are {}", named)), mlibs::names::nearest(kind, there));
}

// Every source of a film read before anything is drawn: its kind drawn by one, its `with` read, and, where it says no
// length, as long as its source from where it starts. So what is wrong in the last shot is said at once.
std::expected<void, int> read_sources(Loaded& l, Record& report, std::ostream& out, const Sources& sources) {
    std::vector<mlibs::json::Problem> problems;
    std::string failure;  // a source's own: the film's text is not at fault
    const auto ask = [&](const vid::Description& alone, std::optional<std::size_t> which) -> std::optional<Source::Extent> {
        const auto found = sources.kinds.find(alone.kind);
        if (found == sources.kinds.end()) {
            problems.push_back(unknown(l, which, alone.kind, sources));
            return std::nullopt;
        }
        if (!found->second.extent) return Source::Extent{};
        const auto extent = found->second.extent(alone, l.base);
        if (extent) return *extent;
        const Source::Refused& refused = extent.error();
        if (refused.with) problems.push_back(placed(l, which, "with" + *refused.with, refused.message, refused.hint));
        else if (failure.empty()) failure = which ? std::format("shot {}: {}", *which + 1, refused.message) : refused.message;
        return std::nullopt;
    };
    if (l.d.from == vid::FramesFrom::source) {
        if (const auto extent = ask(l.d, std::nullopt)) {
            if (l.d.seconds <= 0 && l.d.frames <= 0) l.d.seconds = extent->seconds;
            if (l.text.empty() && extent->width > 0 && extent->height > 0) l.d.width = extent->width, l.d.height = extent->height;  // the document itself was given
            if (l.d.seconds <= 0 && l.d.frames <= 0)
                problems.push_back(placed(l, std::nullopt, l.d.kind, std::format("a video says how long: `seconds` or `frames` (`{}` has no length of its own)", l.d.kind), "seconds: 3"));
        }
    }
    for (std::size_t index = 0; index < l.d.cut.size(); ++index) {
        vid::Shot& shot = l.d.cut[index];
        vid::Description alone = l.d;
        alone.cut.clear(), alone.from = vid::FramesFrom::source, alone.kind = shot.kind, alone.source = shot.source, alone.with = shot.with;
        const auto extent = ask(alone, index);
        if (!extent) continue;
        l.extents.insert_or_assign(source_of(alone), *extent);
        if (shot.seconds > 0) {
            const auto found = sources.kinds.find(shot.kind);
            const double left = extent->seconds - shot.start, frame = 1 / l.d.fps.fps();
            if (found != sources.kinds.end() && found->second.ends && extent->seconds > 0 && shot.seconds > left + frame / 2)
                problems.push_back(placed(l, index, "seconds", std::format("{}: {:.3f} s of it asked from {:.3f}, and it is {:.3f} s long", vid::source_name(shot.kind, shot.source), shot.seconds, shot.start, extent->seconds),
                                          left > 0 ? std::format("seconds: {:.3f}", left) : std::string()));
            continue;
        }
        if (!(extent->seconds > 0)) {
            problems.push_back(placed(l, index, shot.kind, std::format("say the shot's `seconds`: the length of `{}` is not known here", shot.kind), "seconds: 4"));
            continue;
        }
        shot.seconds = extent->seconds - shot.start;
        if (!(shot.seconds > shot.dissolve))
            problems.push_back(placed(l, index, shot.kind, std::format("{}: {} seconds long, nothing of it left from {}", vid::source_name(shot.kind, shot.source), extent->seconds, shot.start), ""));
    }
    if (!problems.empty()) {
        report.set("ok", false).set("problems", problems_value(problems));
        return std::unexpected(failed(out, std::move(report), problems.front().message));
    }
    if (!failure.empty()) return std::unexpected(failed(out, report, failure));
    return {};
}

// A description, or a view document taken as one; the size, rate and length
// given on the command line over what the file says.
std::expected<Loaded, int> load(const meng::agent::Arguments& p, Record& report, std::ostream& out, std::ostream& err, const Sources& sources) {
    Loaded l;
    l.file = mcpplibs::os::fs::from_utf8(p.positional(0));
    l.base = l.file.parent_path();
    report.set("file", utf8(l.file));
    const std::string name = utf8(l.file.filename());
    std::expected<mlibs::xdef::Content, std::string> content;
    if (!name.ends_with(".view.xdef.json") && !name.ends_with(".animation.xdef.json")) {
        content = mlibs::xdef::content(utf8(l.file), modules_of(sources));
        if (!content) return std::unexpected(failed(out, report, std::format("cannot read the file: {}", content.error())));
        l.base = content->base;
    }
    l.name = name;
    if (name.ends_with(".view.xdef.json")) {
        l.d.from = vid::FramesFrom::source, l.d.kind = "view";
        l.d.source = name;
        l.d.seconds = 3;
    } else if (name.ends_with(".animation.xdef.json") || content->data.kind == "animation") {
        // An animation itself, not a film that shows one.
        l.d.from = vid::FramesFrom::source, l.d.kind = "animation";
        l.d.source = content->data.kind.empty() ? name : content->data.json;
        l.d.fps = {60, 1};
    } else {
        // A film made in code (`film({…})` of "meng/video"), or a description's JSON.
        l.text = content->text();
        auto d = vid::read_description(l.text, name);
        if (!d) {
            report.set("ok", false).set("problems", problems_value(d.error()));
            return std::unexpected(print(out, report, 1));
        }
        // Its sound a timeline's (a show's): written out, and as long as it when it says no length.
        auto written = vid::with_timeline(std::move(*d), l.base, reader(sources));
        if (!written) {
            report.set("ok", false).set("problems", problems_value(written.error()));
            return std::unexpected(print(out, report, 1));
        }
        l.d = std::move(*written);
    }
    if (const auto read = read_sources(l, report, out, sources); !read) return std::unexpected(read.error());
    if (auto s = p.value("size")) {
        int w = 0, h = 0;
        const auto x = s->find('x');
        const auto [pw, ew] = std::from_chars(s->data(), s->data() + (x == std::string::npos ? 0 : x), w);
        const auto [ph, eh] = x == std::string::npos ? std::from_chars_result{} : std::from_chars(s->data() + x + 1, s->data() + s->size(), h);
        if (x == std::string::npos || ew != std::errc{} || eh != std::errc{} || w < 2 || h < 2 || w > 16384 || h > 16384) {
            err << "video: --size is WIDTHxHEIGHT (1280x720)\n";
            return std::unexpected(2);
        }
        l.d.width = w, l.d.height = h;
    }
    if (auto f = p.value("fps")) {
        auto rate = vid::parse_rate(*f);
        if (!rate) {
            err << "video: --fps is a rate (30, 30000/1001, 29.97)\n";
            return std::unexpected(2);
        }
        l.d.fps = *rate;
    }
    if (auto s = p.value("seconds")) {
        double v = 0;
        const auto [q, e] = std::from_chars(s->data(), s->data() + s->size(), v);
        if (e != std::errc{} || q != s->data() + s->size() || !(v > 0)) {
            err << "video: --seconds is a length (2.5)\n";
            return std::unexpected(2);
        }
        l.d.seconds = v;
    }
    if (auto n = p.value("frames")) {
        std::int64_t v = 0;
        const auto [q, e] = std::from_chars(n->data(), n->data() + n->size(), v);
        if (e != std::errc{} || q != n->data() + n->size() || v <= 0) {
            err << "video: --frames is a count\n";
            return std::unexpected(2);
        }
        l.d.seconds = 0;
        l.d.frames = v;
    }
    if (l.d.seconds > 0) l.d.frames = vid::Timing{l.d.fps, l.d.rate}.frames_in(l.d.seconds);
    else if (l.d.frames <= 0 && l.d.from == vid::FramesFrom::cut) l.d.frames = vid::cut_frames(l.d);
    return l;
}

// The film's frames, asked for in order from `first`.
std::expected<std::unique_ptr<vid::FrameSource>, std::string> frames_of(const Loaded& l, const Sources& sources, std::string_view device, std::int64_t first = 0) {
    for (const std::string_view kind : kinds_of(l.d))
        if (const auto found = sources.kinds.find(kind); found != sources.kinds.end() && found->second.draw_on)
            if (auto chosen = found->second.draw_on(device); !chosen) return std::unexpected(chosen.error());
    // A source's frames for a film of it alone; read_sources has refused a kind none draws.
    const auto made = [&sources, base = l.base, extents = l.extents](const vid::Description& shot, std::int64_t from) -> std::expected<std::unique_ptr<vid::FrameSource>, std::string> {
        const auto found = sources.kinds.find(shot.kind);
        if (found == sources.kinds.end() || !found->second.frames) return std::unexpected(std::format("no source draws `{}` here", shot.kind));
        // In a cut, one of another shape is drawn as large as fits, black about it; a film of it alone is asked for its shape.
        vid::Description fitted = shot;
        if (const auto own = extents.find(source_of(shot)); own != extents.end() && own->second.width > 0 && own->second.height > 0) {
            const double wide = own->second.width, high = own->second.height, scale = std::min(shot.width / wide, shot.height / high);
            if (std::abs(shot.width * high - shot.height * wide) > wide)
                fitted.width = std::clamp(static_cast<int>(std::lround(wide * scale)), 1, shot.width), fitted.height = std::clamp(static_cast<int>(std::lround(high * scale)), 1, shot.height);
        }
        auto frames = found->second.frames(fitted, base, from);
        if (!frames) return std::unexpected(frames.error().message);
        if (fitted.width != shot.width || fitted.height != shot.height) return std::make_unique<Framed>(std::move(*frames), shot.width, shot.height);
        return std::move(*frames);
    };
    if (l.d.from == vid::FramesFrom::source) return made(l.d, first);
    if (l.d.from == vid::FramesFrom::cut)
        return vid::cut_source(l.d, made, [&sources](const vid::Description& shot) {
            const auto found = sources.kinds.find(shot.kind);
            return found != sources.kinds.end() && found->second.ahead;
        });
    auto f = vid::frame_source(l.d, l.base);
    if (!f) return std::unexpected(f.error().front().text());
    return std::move(*f);
}

// A film's frames for one who asks any moment, as a hand on a timeline does. What draws them draws in order, so the same
// frame asked again is the picture it gave, and one that is not the next is drawn by the film opened anew at it.
class AnyFrame final : public vid::FrameSource {
public:
    using Open = std::function<std::expected<std::unique_ptr<vid::FrameSource>, std::string>(std::int64_t first)>;
    AnyFrame(Open open, std::unique_ptr<vid::FrameSource> frames, std::int64_t first) : open_(std::move(open)), frames_(std::move(frames)), next_(first) {}
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        if (index == given_at_) return given_;  // (its pixels are borrowed until another frame is drawn)
        given_at_ = -1;
        if (!frames_ || index != next_) {
            frames_.reset();
            auto opened = open_(index);
            if (!opened) return std::unexpected(opened.error());
            frames_ = std::move(*opened);
        }
        auto view = frames_->frame(index);
        if (!view) {
            frames_.reset();
            return view;
        }
        given_ = *view;
        given_at_ = index;
        next_ = index + 1;
        return view;
    }

private:
    Open open_;
    std::unique_ptr<vid::FrameSource> frames_;
    std::int64_t next_, given_at_ = -1;
    mlibs::image::View given_{};
};

}  // namespace

std::expected<vid::Description, std::string> film_description(std::string_view text, std::string_view name, const std::filesystem::path& base, const Sources& sources) {
    Loaded l;
    l.file = base / mcpplibs::os::fs::from_utf8(name);
    l.base = base;
    l.name = std::string(name);
    l.text = std::string(text);
    auto d = vid::read_description(l.text, l.name);
    if (!d) return std::unexpected(d.error().front().text());
    auto written = vid::with_timeline(std::move(*d), l.base, reader(sources));
    if (!written) return std::unexpected(written.error().front().text());
    l.d = std::move(*written);
    Record report;
    std::ostringstream out;
    if (const auto read = read_sources(l, report, out, sources); !read) {
        const Json said = Json::parse(out.str(), nullptr, false);
        return std::unexpected(said.is_object() && said.contains("error") ? said["error"].get<std::string>() : out.str());
    }
    if (l.d.seconds > 0) l.d.frames = vid::Timing{l.d.fps, l.d.rate}.frames_in(l.d.seconds);
    else if (l.d.frames <= 0 && l.d.from == vid::FramesFrom::cut) l.d.frames = vid::cut_frames(l.d);
    return std::move(l.d);
}

std::expected<std::vector<float>, std::string> film_sound(const vid::Description& film, const std::filesystem::path& base, const Sources& sources) {
    auto track = vid::soundtrack(film, base, reader(sources), vid::read_sound);
    if (!track) return std::unexpected(track.error().front().text());
    return std::move(*track);
}

std::expected<std::unique_ptr<vid::FrameSource>, std::string> film_frames(const vid::Description& film, const std::filesystem::path& base, const Sources& sources, std::string_view device,
                                                                          std::int64_t first) {
    AnyFrame::Open open = [film, base, &sources, device = std::string(device)](std::int64_t from) -> std::expected<std::unique_ptr<vid::FrameSource>, std::string> {
        Loaded l;
        l.d = film;
        l.base = base;
        return frames_of(l, sources, device, from);
    };
    auto opened = open(first);
    if (!opened) return std::unexpected(opened.error());
    return std::make_unique<AnyFrame>(std::move(open), std::move(*opened), first);
}

namespace {

Record describe(const vid::Description& d) {
    const vid::Format f = d.format();
    Record v;
    v.set("width", d.width).set("height", d.height).set("fps", vid::rate_text(d.fps)).set("frames", d.frames).set("seconds", f.seconds());
    if (d.from == vid::FramesFrom::cut) {
        Json shots = Json::array();
        double begins = 0;
        for (const vid::Shot& shot : d.cut) {
            begins -= shot.dissolve;
            shots.push_back({{shot.kind, vid::source_name(shot.kind, shot.source)}, {"begins", begins}, {"seconds", shot.seconds}});
            begins += shot.seconds;
        }
        v.set("frames_from", Json{{"cut", std::move(shots)}});
    } else {
        const std::string key = d.from == vid::FramesFrom::card ? "card" : d.from == vid::FramesFrom::png ? "png" : d.kind;
        v.set("frames_from", Json{{key, vid::source_name(key, d.source)}});
    }
    if (d.audio) {
        std::int64_t lo = std::numeric_limits<std::int64_t>::max(), hi = 0;
        for (std::int64_t i = 0; i < std::min<std::int64_t>(d.frames, 100000); ++i) lo = std::min(lo, f.timing.samples_in(i)), hi = std::max(hi, f.timing.samples_in(i));
        v.set("rate", d.rate).set("samples", f.samples()).set("samples_per_frame", Json::array({lo, hi}));
    }
    return v;
}

// What drew the frames of the sources that say: the device where one drew any of them.
void say_what_drew(Record& report, const Loaded& l, const Sources& sources) {
    std::optional<Source::Drawn> said;
    for (const std::string_view kind : kinds_of(l.d))
        if (const auto found = sources.kinds.find(kind); found != sources.kinds.end() && found->second.drawn)
            if (Source::Drawn drawn = found->second.drawn(); !said || said->on == "cpu") said = std::move(drawn);
    if (!said) return;
    report.set("drawn_on", said->on);
    if (!said->no_device.empty()) report.set("no_device", said->no_device);
}

int render(const meng::agent::Arguments& p, std::ostream& out, std::ostream& err, const Sources& sources) {
    Record report;
    report.set("command", "render");
    auto l = load(p, report, out, err, sources);
    if (!l) return l.error();
    const auto out_value = p.value("out");
    if (!out_value) {
        err << "video render: --out names the file (x.y4m, x.wav, shots/{:05}.png, shots/)\n";
        return 2;
    }
    const std::string target = *out_value;
    std::string format = p.value("format").value_or("");
    if (format.empty()) {
        if (target.ends_with(".y4m")) format = "y4m";
        else if (target.ends_with(".wav")) format = "wav";
        else if (target.ends_with(".webm")) format = "webm";
        else if (target.ends_with(".weba")) format = "weba";
        else if (std::error_code ec; target.ends_with('/') || target.find('{') != std::string::npos || std::filesystem::is_directory(mcpplibs::os::fs::from_utf8(target), ec))
            format = "png";
    }
    if (format != "webm" && format != "weba" && format != "y4m" && format != "wav" && format != "png") {
        err << "video render: the format is webm, weba (the sound alone, Opus), y4m, png or wav (from --out's name, or --format)\n";
        return 2;
    }
    vid::WebmOptions webm;
    for (auto [name, field] : {std::pair{"quality", &webm.quality}, std::pair{"bitrate", &webm.bitrate}, std::pair{"speed", &webm.speed},
                               std::pair{"threads", &webm.threads}, std::pair{"audio-bitrate", &webm.audio_bitrate}})
        if (auto v = p.value(name)) {
            const auto [q, e] = std::from_chars(v->data(), v->data() + v->size(), *field);
            if (e != std::errc{} || q != v->data() + v->size()) {
                err << "video render: --" << name << " is a whole number\n";
                return 2;
            }
        }
    webm.realtime = p.flag("realtime");
    webm.lossless = p.flag("lossless");
    // Where the files go, and what writes them.
    const std::filesystem::path out_path = mcpplibs::os::fs::from_utf8(target);
    std::filesystem::path dir = out_path.parent_path();
    std::vector<std::unique_ptr<vid::Encoder>> encoders;
    if (format == "webm") {
        encoders.push_back(vid::webm_encoder(utf8(out_path.filename()), webm));
    } else if (format == "weba") {
        if (!l->d.audio) return failed(out, report, "the video has no sound track ([audio])");
        webm.sound_only = true;
        encoders.push_back(vid::webm_encoder(utf8(out_path.filename()), webm));
    } else if (format == "y4m") {
        encoders.push_back(vid::y4m_encoder(utf8(out_path.filename())));
        if (l->d.audio) encoders.push_back(vid::wav_encoder(utf8(out_path.stem()) + ".wav"));
    } else if (format == "wav") {
        if (!l->d.audio) return failed(out, report, "the video has no sound track ([audio])");
        encoders.push_back(vid::wav_encoder(utf8(out_path.filename())));
    } else {
        const bool pattern = target.find('{') != std::string::npos;
        if (!pattern) dir = out_path;
        encoders.push_back(vid::png_encoder(pattern ? utf8(out_path.filename()) : "frame-{:05}.png"));
        if (l->d.audio) encoders.push_back(vid::wav_encoder("audio.wav"));
    }
    const auto t0 = std::chrono::steady_clock::now();
    auto track = vid::soundtrack(l->d, l->base, reader(sources), vid::read_sound);
    if (!track) {
        report.set("ok", false).set("problems", problems_value(track.error()));
        return print(out, report, 1);
    }
    std::unique_ptr<vid::FrameSource> frames;
    if (format == "wav" || format == "weba") frames = std::make_unique<NoFrames>();
    else if (auto f = frames_of(*l, sources, p.value("device").value_or("auto")); f) frames = std::move(*f);
    else return failed(out, report, f.error());
    vid::DirectoryOutput output(dir.empty() ? std::filesystem::path(".") : dir);
    std::vector<vid::Encoder*> list;
    for (auto& e : encoders) list.push_back(e.get());
    const vid::Format f = l->d.format();
    auto done = vid::encode(f, *frames, *track, list, output);
    if (!done) return failed(out, report, done.error());
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    Json files = Json::array();
    for (const vid::Written& w : done->files) {
        Record v;
        v.set("name", utf8(output.directory() / mcpplibs::os::fs::from_utf8(w.name))).set("bytes", w.bytes).set("hash", hex(w.hash));
        files.push_back(std::move(v.json));
    }
    report.set("ok", true).set("format", format);
    report.json.update(describe(l->d).json);
    say_what_drew(report, *l, sources);
    report.set("files", std::move(files)).set("took_seconds", took).set("realtime", took > 0 ? f.seconds() / took : 0.0);
    return print(out, report, 0);
}

int still(const meng::agent::Arguments& p, std::ostream& out, std::ostream& err, const Sources& sources) {
    Record report;
    report.set("command", "still");
    auto l = load(p, report, out, err, sources);
    if (!l) return l.error();
    const auto target = p.value("out");
    std::int64_t index = -1;
    if (auto n = p.value("frame")) {
        if (!whole(*n, index)) index = -1;
    }
    else if (auto a = p.value("at")) {
        double t = -1;
        if (!whole(*a, t)) t = -1;
        if (t >= 0) index = vid::Timing{l->d.fps, l->d.rate}.frame_at(t);
    }
    if (!target || index < 0) {
        err << "video still: --frame N or --at SECONDS, and --out x.png\n";
        return 2;
    }
    if (index >= l->d.frames) return failed(out, report, std::format("frame {}: the video has {}", index, l->d.frames));
    auto frames = frames_of(*l, sources, p.value("device").value_or("auto"), index);
    if (!frames) return failed(out, report, frames.error());
    const auto pixels = (*frames)->frame(index);
    if (!pixels) return failed(out, report, pixels.error());
    auto png = mlibs::image::encode_png(*pixels);
    if (!png) return failed(out, report, png.error());
    if (auto w = mcpplibs::os::fs::write_atomic(mcpplibs::os::fs::from_utf8(*target), std::string_view(reinterpret_cast<const char*>(png->data()), png->size())); !w)
        return failed(out, report, std::format("cannot write {}: {}", *target, w.error().message()));
    const vid::Timing t{l->d.fps, l->d.rate};
    report.set("ok", true).set("frame", index).set("time", static_cast<double>(t.time_of(index, 1'000'000)) / 1e6);
    say_what_drew(report, *l, sources);
    report.set("out", *target).set("bytes", static_cast<std::int64_t>(png->size())).set("hash", hex(vid::hash(std::span<const std::uint8_t>(*png))));
    return print(out, report, 0);
}

int check_video(const meng::agent::Arguments& p, std::ostream& out, std::ostream& err, const Sources& sources) {
    Record report;
    report.set("command", "check");
    auto l = load(p, report, out, err, sources);
    if (!l) return l.error();
    // And its sound: the piece, the bank and the cues, as `render` takes them.
    if (const auto track = vid::soundtrack(l->d, l->base, reader(sources), vid::read_sound); !track) {
        report.set("ok", false).set("problems", problems_value(track.error()));
        return print(out, report, 1);
    }
    report.set("ok", true);
    report.json.update(describe(l->d).json);
    return print(out, report, 0);
}

int probe(const meng::agent::Arguments& p, std::ostream& out) {
    Record report;
    const std::filesystem::path file = mcpplibs::os::fs::from_utf8(p.positional(0));
    report.set("command", "probe").set("file", utf8(file));
    auto text = mcpplibs::os::fs::read(file);
    if (!text) return failed(out, report, std::format("cannot read the file: {}", text.error().message()));
    const auto bytes = std::as_bytes(std::span(text->data(), text->size()));
    report.set("bytes", static_cast<std::int64_t>(bytes.size())).set("hash", hex(vid::hash(bytes)));
    if (text->starts_with("YUV4MPEG2 ")) {
        auto y = vid::read_y4m(bytes);
        if (!y) return failed(out, report, y.error());
        const double seconds = static_cast<double>(y->frames.size()) * static_cast<double>(y->fps.den) / static_cast<double>(y->fps.num);
        report.set("ok", true).set("format", "y4m").set("width", y->width).set("height", y->height).set("fps", vid::rate_text(y->fps));
        report.set("frames", static_cast<std::int64_t>(y->frames.size())).set("seconds", seconds).set("colour", y->colour);
        return print(out, report, 0);
    }
    if (bytes.size() >= 4 && text->starts_with("\x1a\x45\xdf\xa3")) {
        auto w = vid::decode_webm(bytes);
        if (!w) return failed(out, report, w.error());
        report.set("ok", true).set("format", "webm").set("width", w->width).set("height", w->height).set("video", w->video_codec);
        report.set("frames", static_cast<std::int64_t>(w->frames.size())).set("seconds", static_cast<double>(w->duration_ns) / 1e9);
        report.set("bt709", w->bt709).set("limited_range", w->limited_range);
        if (!w->audio_codec.empty())
            report.set("audio", w->audio_codec).set("rate", w->rate).set("channels", w->channels)
                .set("samples", static_cast<std::int64_t>(w->samples.size() / static_cast<std::size_t>(std::max(1, w->channels))));
        return print(out, report, 0);
    }
    if (text->starts_with("RIFF")) {
        auto w = meng::audio::read_wav(bytes);
        if (!w) return failed(out, report, w.error());
        report.set("ok", true).set("format", "wav").set("rate", w->rate).set("samples", static_cast<std::int64_t>(w->samples.size()));
        report.set("seconds", static_cast<double>(w->samples.size()) / w->rate);
        return print(out, report, 0);
    }
    return failed(out, report, "neither WebM, Y4M nor WAV");
}

int timing(const meng::agent::Arguments& p, std::ostream& out, std::ostream& err) {
    const auto rate = vid::parse_rate(p.value("fps").value_or("30"));
    std::int32_t hz = 48000;
    if (auto r = p.value("rate"); r && !whole(*r, hz)) hz = 0;
    if (!rate || hz <= 0) {
        err << "video timing: --fps RATE (30, 30000/1001) [--rate HZ]\n";
        return 2;
    }
    const vid::Timing t{*rate, hz};
    std::int64_t n = (rate->num + rate->den - 1) / rate->den;
    if (auto f = p.value("frames"); f && !whole(*f, n)) {
        err << "video timing: --frames is a count\n";
        return 2;
    }
    n = std::clamp<std::int64_t>(n, 1, 100000);
    Json frames = Json::array();
    for (std::int64_t i = 0; i < n; ++i) {
        Record v;
        v.set("frame", i).set("first_sample", t.sample_of(i)).set("samples", t.samples_in(i)).set("start_ns", t.time_of(i, 1'000'000'000));
        frames.push_back(std::move(v.json));
    }
    Record report;
    report.set("command", "timing").set("ok", true).set("fps", vid::rate_text(*rate)).set("rate", hz).set("frames", n).set("samples", t.sample_of(n));
    report.set("each", std::move(frames));
    return print(out, report, 0);
}

}  // namespace

std::optional<Source::Refused> unread(std::string_view kind, std::string_view with, std::span<const std::string_view> read) {
    if (with.empty()) return std::nullopt;
    const Json object = Json::parse(with, nullptr, false);
    if (!object.is_object()) return Source::Refused{.message = "`with` is an object", .hint = {}, .with = ""};
    for (const auto& member : object.items()) {
        if (std::ranges::find(read, member.key()) != read.end()) continue;
        return Source::Refused{.message = std::format("`{}` reads no `{}`{}", kind, member.key(), read.empty() ? ": it takes no `with`" : ""),
                               .hint = read.empty() ? std::string() : mlibs::names::nearest(member.key(), read),
                               .with = "/" + mlibs::json::escape(member.key())};
    }
    return std::nullopt;
}

int run(std::string_view operation, const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err, const Sources& sources) {
    if (operation == "render") return render(arguments, out, err, sources);
    if (operation == "still") return still(arguments, out, err, sources);
    if (operation == "check") return check_video(arguments, out, err, sources);
    if (operation == "probe") return probe(arguments, out);
    if (operation == "timing") return timing(arguments, out, err);
    err << "video: no operation `" << operation << "` (render, still, check, probe, timing)\n";
    return 2;
}

meng::agent::control::Guide Video::guide() const noexcept {
    static constexpr std::array<std::string_view, 2> first{R"({"op":"video.timing","fps":"30000/1001","frames":3})", R"({"op":"video.check","file":"src/film.ts"})"};
    static constexpr std::array<meng::agent::control::Task, 1> tasks{{{"a-first-film", "How frames and samples line up, then a description checked before it is rendered", first}}};
    return {"Films on exact frame and sample counts: rendered to WebM, Y4M, PNG or WAV, a still, a description checked, a file probed.", tasks};
}

void Video::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    std::ostringstream out, err;
    const std::string_view last = operation.substr(operation.find('.') == std::string_view::npos ? 0 : operation.find('.') + 1);
    const int code = run(last, meng::agent::Arguments(request, last == "timing" ? "" : "file"), out, err, sources_);
    // Each record it wrote is a data record of the answer.
    std::istringstream lines(out.str());
    for (std::string line; std::getline(lines, line);)
        if (line.starts_with('{')) answer.data(line);
    if (code != 0) {
        std::string said = err.str();
        while (!said.empty() && said.back() == '\n') said.pop_back();
        if (said.empty()) {
            // A failed record says why (its "error", or its problems).
            const Json last_record = Json::parse(out.str().substr(0, out.str().find('\n')), nullptr, false);
            said = last_record.is_object() && last_record.contains("error") ? last_record["error"].get<std::string>() : std::format("video {} failed: its problems are listed", last);
        }
        answer.fail(code == 2 ? openas::error_code::invalid_argument : std::string_view("failed"), said);
    }
}

}  // namespace meng::video::tool
