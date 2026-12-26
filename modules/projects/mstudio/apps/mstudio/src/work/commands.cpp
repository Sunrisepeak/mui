// mstudio work list | cut | still | film (cli.cppm): a session's record, or a list of requests written by hand, played
// again in the workbench on a copy of its project (work.cppm) — its first cut written, a moment of a cut drawn, the
// whole made into a film. The project is read, never written; what did not happen as the record says is said with its
// place, and no film is written. And a film's shot of recorded work (`{ work: "making/bench.timeline.xdef.json" }`, meng.video's
// source `work`), drawn by the same `Film`.
module mstudio.cli;

import std;
import mlibs.quote;
import mcpplibs.os;
import mlibs.i18n;
import mlibs.signal;
import mlibs.json;
import mlibs.image;
import mlibs.xdef;
import meng.agent;
import meng.cli;
import meng.video;
import meng.video.tool;
import meng.video.webm;
import hanim.timeline;
import mrender.raster;
import mrender.film;
import mrender.rhi.sdl;
import mlibs.rhi;
import mstudio;
import mstudio.project;
import mstudio.project.designers;
import mlibs.xdef.tool;
import omui;
import omui.lang.ts;
import :work;

namespace mstudio::cli {

namespace {

namespace agent = meng::agent;
namespace fs = std::filesystem;
namespace os = mcpplibs::os;
namespace vid = meng::video;

std::string utf8(const fs::path& path) { return os::fs::utf8(path); }
fs::path path_of(std::string_view text) { return os::fs::from_utf8(text); }

// What draws the project's animations in the window (`--device`): opened when the first is drawn, kept while the process
// goes on.
struct Drawing {
    std::string                              asked = "auto";
    std::optional<mlibs::rhi::Drawer> drawer;
    std::string                              wrong;  // why there is none, where one was asked for
    mlibs::rhi::Device* device() {
        if (!drawer && wrong.empty()) {
            auto opened = mrender::rhi::sdl::drawer(asked, mrender::film::Film::shader_formats());
            if (opened) drawer.emplace(std::move(*opened));
            else wrong = opened.error();
        }
        return drawer ? drawer->device.get() : nullptr;
    }
    [[nodiscard]] std::string_view on() const { return drawer ? std::string_view(drawer->name) : std::string_view("cpu"); }
};

// What a command is given, read: the work, its first run, the cut, how it is shown. Exit code 2 where what was asked is
// not one, 1 where the work cannot be played.
struct Given {
    work::Work                work;
    work::Look                look;
    work::Seen                seen;            // of the whole first run
    std::shared_ptr<work::Seeing> seeing;      // else the one that goes on as the film does (a stretch looked at)
    std::string               seen_of;         // what the first run was made from: the same, and it comes to the same
    work::Opens               opens;
    hanim::timeline::Timeline cut;
    fs::path                  file, cut_file;  // as named; the cut's ("": made here)
    std::shared_ptr<std::vector<std::string>> told = std::make_shared<std::vector<std::string>>();  // what opening the project had to say
    std::shared_ptr<Drawing>  drawing;

    [[nodiscard]] const work::Seen& acts() const { return seeing ? seeing->seen() : seen; }
    // What a film of it is made from.
    [[nodiscard]] std::string shown_by() const {
        std::string out = std::format("{}|{}|{}|{}|{}|{}|{}|{}|{}", seen_of, hanim::timeline::write_timeline(cut), look.scale, look.theme, look.language, look.shown, look.pace, drawing->asked, look.acts.json());
        for (const auto& [name, table] : look.tables) out += std::format("|{}={}", name, table.json());
        return out;
    }
};

// What was played last, kept by a program that answers many questions of it (`mstudio serve`, for a workbench's preview):
// the first run while the work and its project are the same, the film while its cut and its look are; a moment past the
// last is gone on to, one before it played anew.
struct Played {
    Given                       of;
    std::string                 shown_by;
    std::unique_ptr<work::Film> film;      // of `of`
    std::size_t                 next = 0;  // the frame it draws next
};
struct Wrong {
    std::string what;
    int         code = 1;
};

template <class Number>
std::expected<void, Wrong> number(const agent::Arguments& arguments, std::string_view key, Number& out, Number low, Number high) {
    const auto given = arguments.value(key);
    if (!given) return {};
    const auto [end, error] = std::from_chars(given->data(), given->data() + given->size(), out);
    if (error != std::errc{} || end != given->data() + given->size() || !(out >= low && out <= high))
        return std::unexpected(Wrong{std::format("`--{} {}` is a number from {} to {}", key, *given, low, high), 2});
    return {};
}

std::expected<work::Look, Wrong> look_of(const agent::Arguments& arguments) {
    work::Look look;
    if (const auto size = arguments.value("size")) {
        int width = 0, height = 0;
        const auto by = size->find('x');
        if (by == std::string::npos || std::from_chars(size->data(), size->data() + by, width).ec != std::errc{} ||
            std::from_chars(size->data() + by + 1, size->data() + size->size(), height).ec != std::errc{} || width < 320 || height < 200)
            return std::unexpected(Wrong{std::format("`--size {}` is WxH, at least 320x200", *size), 2});
        look.window = {static_cast<float>(width), static_cast<float>(height)};
    }
    if (const auto read = number(arguments, "scale", look.scale, 0.5, 4.0); !read) return std::unexpected(read.error());
    if (const auto read = number(arguments, "pace", look.pace, 0.25, 4.0); !read) return std::unexpected(read.error());
    if (const auto shown = arguments.value("shown")) {
        if (!omui::parse_acts_level(*shown)) return std::unexpected(Wrong{std::format("`--shown {}` is full, pointer, marks or off", *shown), 2});
        look.shown = *shown;
    }
    if (const auto theme = arguments.value("theme")) {
        if (*theme != "light" && *theme != "dark") return std::unexpected(Wrong{std::format("`--theme {}` is light or dark", *theme), 2});
        look.theme = *theme;
    }
    if (const auto language = arguments.value("language")) {
        if (!mlibs::i18n::Locale::parse(*language)) return std::unexpected(Wrong{std::format("`--language {}` is a language's tag (en, zh-Hans)", *language), 2});
        look.language = *language;
    }
    return look;
}

// The project a file of requests is of: a record's, whose `.mstudio/work` it lies in, else `--dir`, else here.
fs::path project_of(const agent::Arguments& arguments, const fs::path& file) {
    if (const auto dir = arguments.value("dir")) return fs::absolute(path_of(*dir));
    const fs::path kept = file.parent_path();
    if (kept.filename() == "work" && kept.parent_path().filename() == ".mstudio") return kept.parent_path().parent_path();
    return fs::current_path();
}

work::Opens opens_here(std::shared_ptr<std::vector<std::string>> told, std::shared_ptr<Drawing> drawing) {
    return [told = std::move(told), drawing = std::move(drawing)](const fs::path& copy) {
        Opening opening{.directory = copy, .domains = domains([drawing] { return drawing->device(); }), .plugins = {}, .installed = installed_plugins(copy), .agreements = user_agreements(), .carried = {}, .document = "", .follows = {}, .person = {},
                        // (A film opens the project more than once: each thing is said once.)
                        .told = [told, said = std::make_shared<std::set<std::string, std::less<>>>()](std::string_view what) {
                            if (said->emplace(what).second) told->emplace_back(what);
                        }};
        if (auto carried = designers(os::dirs::cache().value_or(fs::temp_directory_path()) / "mstudio")) opening.carried = std::move(*carried);
        return opening;
    };
}

std::expected<hanim::timeline::Direction, Wrong> rules_of(const agent::Arguments& arguments) {
    const auto rules = arguments.value("rules");
    if (!rules) return hanim::timeline::Direction{};
    const auto snapshot = declared_snapshot(fs::absolute(path_of(*rules)), "direction", omui::lang::ts::data_options());
    if (!snapshot) return std::unexpected(Wrong{to_text(snapshot.error()), 2});
    const auto read = hanim::timeline::read_direction(*snapshot, *rules);
    if (!read) return std::unexpected(Wrong{std::format("{}: {}", *rules, to_text(read.error())), 2});
    return *read;
}

// A table of the motions acts are shown with (`acts@1`), as omui's put_acts takes it.
std::expected<omui::Value, Wrong> acts_of(const fs::path& file, std::string_view named) {
    const auto snapshot = declared_snapshot(file, "acts", omui::lang::ts::data_options());
    if (!snapshot) return std::unexpected(Wrong{to_text(snapshot.error()), 2});
    const auto table = omui::parse_json(*snapshot);
    if (!table || !table->get("acts")) return std::unexpected(Wrong{std::format("{}: no table of acts (`acts@1`)", named), 2});
    return *table->get("acts");
}

// The work a file names, read: a record or a list of requests, or a cut, whose track `work` names one and whose track
// `acts` the tables of motions shown while its clips last, each by its path from the cut's base (`mlibs::xdef::base_of`). `named`: the file as it was named, for what is said.
struct Named {
    work::Work                                      work;
    std::optional<hanim::timeline::Timeline>        cut;
    fs::path                                        file, cut_file;  // of the requests; the cut's ("": none)
    std::map<std::string, omui::Value, std::less<>> tables;
};
std::expected<Named, Wrong> read_named(const fs::path& file, std::string_view named, const std::function<fs::path(const fs::path&)>& project_for) {
    Named out;
    out.file = file;
    if (named.contains(".timeline.xdef.")) {
        const auto snapshot = declared_snapshot(out.file, "timeline", omui::lang::ts::data_options());
        if (!snapshot) return std::unexpected(Wrong{to_text(snapshot.error()), 2});
        auto read = hanim::timeline::read_timeline(*snapshot, named);
        if (!read) return std::unexpected(Wrong{std::format("{}: {}", named, to_text(read.error())), 2});
        out.cut = std::move(*read);
        const auto track = std::ranges::find(out.cut->tracks, "work", &hanim::timeline::Track::name);
        if (track == out.cut->tracks.end() || track->clips.empty() || track->clips.front().source.empty())
            return std::unexpected(Wrong{std::format("{}: its track `work` names no record: a clip's `source` is one, by its path from the cut (of a cut in `data/`, from the project)", named), 2});
        out.cut_file = out.file, out.file = (mlibs::xdef::base_of(out.file) / path_of(track->clips.front().source)).lexically_normal();
        if (const auto rewritten = std::ranges::find(out.cut->tracks, "acts", &hanim::timeline::Track::name); rewritten != out.cut->tracks.end())
            for (const hanim::timeline::Clip& clip : rewritten->clips) {
                if (out.tables.contains(clip.source)) continue;
                auto table = acts_of(mlibs::xdef::base_of(out.cut_file) / path_of(clip.source), clip.source);
                if (!table) return std::unexpected(table.error());
                out.tables.emplace(clip.source, std::move(*table));
            }
    }
    auto read = work::read(out.file, project_for(out.file));
    if (!read) return std::unexpected(Wrong{read.error(), 2});
    out.work = std::move(*read);
    if (std::error_code error; !fs::is_directory(os::fs::extended(out.work.project), error)) return std::unexpected(Wrong{std::format("`{}` is no directory: name a project's (`--dir`)", utf8(out.work.project)), 2});
    return out;
}

std::map<std::string, std::shared_ptr<Drawing>>& drawings() {
    static std::map<std::string, std::shared_ptr<Drawing>> all;
    return all;
}

// What draws for `--device`, one for the process: a program that answers many questions opens the graphics card once.
std::expected<std::shared_ptr<Drawing>, std::string> drawing_on(const std::string& device) {
    if (device != "auto" && device != "gpu" && device != "cpu") return std::unexpected(std::format("`--device {}` is auto, gpu or cpu", device));
    auto& drawing = drawings()[device];
    if (!drawing) drawing = std::make_shared<Drawing>(Drawing{.asked = device, .drawer = {}, .wrong = {}});
    if (device == "gpu" && !drawing->device()) return std::unexpected(drawing->wrong);  // asked for: said before anything is played
    return drawing;
}

// What a first run was made from: the same, and it comes to the same.
std::string made_from(const work::Work& work, const fs::path& file, const work::Look& look) {
    std::error_code gone;
    return std::format("{}|{}|{}|{}x{}|{}", utf8(file), fs::file_size(os::fs::extended(file), gone), fs::last_write_time(os::fs::extended(file), gone).time_since_epoch().count(), look.window.width, look.window.height, work::state_of(work.project));
}

// The work a command names, played a first time: a record, a list, or a cut, whose track `work` names one beside it.
// `whole`: with no cut of its own, all of it at its own pace; else its first cut. `before`: what was played before it.
// `stretch`: a moment of a cut with no camera is drawn — what it shows is run no further than it is looked at.
std::expected<Given, Wrong> given(const agent::Arguments& arguments, bool whole, const Played* before = nullptr, bool stretch = false) {
    Given out;
    const auto named = arguments.value("work");
    if (!named) return std::unexpected(Wrong{"name a record (.mstudio/work/<when>.requests.jsonl), a list (<name>.requests.xdef.ts) or a cut of one (<name>.timeline.xdef.json)", 2});
    auto look = look_of(arguments);
    if (!look) return std::unexpected(look.error());
    out.look = std::move(*look);
    auto read = read_named(fs::absolute(path_of(*named)), *named, [&](const fs::path& requests) { return project_of(arguments, requests); });
    if (!read) return std::unexpected(read.error());
    out.work = std::move(read->work), out.file = std::move(read->file), out.cut_file = std::move(read->cut_file), out.look.tables = std::move(read->tables);
    std::optional<hanim::timeline::Timeline> cut = std::move(read->cut);
    if (cut && !arguments.value("size")) out.look.window = {static_cast<float>(cut->width), static_cast<float>(cut->height)};
    if (const auto acts = arguments.value("acts")) {
        auto table = acts_of(fs::absolute(path_of(*acts)), *acts);
        if (!table) return std::unexpected(table.error());
        out.look.acts = std::move(*table);
    }
    auto drawing = drawing_on(arguments.value("device").value_or("auto"));
    if (!drawing) return std::unexpected(Wrong{drawing.error(), arguments.value("device") == "gpu" ? 1 : 2});
    out.drawing = *drawing;
    out.opens = opens_here(out.told, *drawing);
    // A stretch of the record is history: what is written after it changes nothing of what it shows.
    const hanim::timeline::Track* shown = nullptr;
    if (stretch && cut && work::follows_camera(*cut))
        if (const auto track = std::ranges::find(cut->tracks, "work", &hanim::timeline::Track::name); track != cut->tracks.end() && !track->clips.empty()) shown = &*track;
    out.seen_of = shown ? std::format("{}|from {}|{}x{}", utf8(out.file), shown->clips.front().in, out.look.window.width, out.look.window.height) : made_from(out.work, out.file, out.look);
    if (before && before->of.seen_of == out.seen_of) {
        out.seen = before->of.seen, out.seeing = before->of.seeing;
    } else if (shown) {
        auto run = work::seeing(out.work, out.look, out.opens, mlibs::time::to_seconds(shown->clips.front().in));
        if (!run) return std::unexpected(Wrong{run.error()});
        out.seeing = std::move(*run);
    } else {
        auto seen = work::seen(out.work, out.look, out.opens);
        if (!seen) return std::unexpected(Wrong{seen.error()});
        out.seen = std::move(*seen);
    }
    const auto rules = rules_of(arguments);
    if (!rules) return std::unexpected(rules.error());
    if (cut) {
        out.cut = std::move(*cut);
    } else if (whole) {
        double seconds = out.seen.length + 1.5;
        if (const auto length = number(arguments, "seconds", seconds, 0.1, 36000.0); !length) return std::unexpected(length.error());
        if (seconds <= out.seen.length) return std::unexpected(Wrong{std::format("`--seconds {}` is the film's length, past the last request ({} s)", seconds, out.seen.length), 2});
        out.cut = work::whole(out.seen, out.look, seconds - out.seen.length);
    } else {
        out.cut = work::first(out.seen, omui::Theme::light(), out.look, *rules);
    }
    return out;
}

int failed(std::ostream& err, std::string_view command, const Wrong& wrong) {
    err << std::format("mstudio work {}: {}\n", command, wrong.what);
    return wrong.code;
}

// The answer's `left_out`: what of the work its runs did not do (none: no member).
std::string left_out_of(const work::Work& work) {
    std::string said;
    for (const std::string& one : *work.left_out) said += std::format("{}{}", said.empty() ? "" : ",", mlibs::quote::json(one));
    return said.empty() ? said : std::format(R"(,"left_out":[{}])", said);
}

// What opening the project had to say, once.
void tell(const Given& of, std::ostream& err, std::string_view command) {
    for (const std::string& what : std::exchange(*of.told, {})) err << std::format("mstudio work {}: {}\n", command, what);
}

mlibs::image::View view_of(const mrender::raster::Surface& surface) {
    return {reinterpret_cast<const std::uint8_t*>(surface.pixels().data()), surface.width(), surface.height(), surface.width() * 4, mlibs::image::Alpha::premultiplied};
}

// Where what is made of a work goes: of a record, or of a cut or list the project declares (in it or its `data/`), a cut
// into its `data/` and a picture or a film into its `out/` (D-453); of one in a directory of its own, beside it
// (`boards/shown.webp` of `boards/shown.requests.xdef.ts`).
fs::path place_for(const Given& of, std::string_view ending) {
    const fs::path from = of.cut_file.empty() ? of.file : of.cut_file, in = from.parent_path();
    std::string stem = utf8(from.filename());
    if (const auto at = stem.find('.'); at != std::string::npos) stem.resize(at);
    const std::string name = stem + std::string(ending);
    std::error_code error;
    const bool record = of.cut_file.empty() && from.extension() == ".jsonl", project = fs::is_regular_file(os::fs::extended(of.work.project / "mcpp.toml"), error);
    const bool declared = project && (fs::equivalent(os::fs::extended(in), os::fs::extended(of.work.project), error) || fs::equivalent(os::fs::extended(in), os::fs::extended(of.work.project / "data"), error));
    if (!record && !declared) return in / path_of(name);
    if (!project) return of.work.project / path_of(name);
    return of.work.project / (ending.starts_with(".timeline.") ? "data" : "out") / path_of(name);
}

// ── a film's file ──

// What one animated WebP holds at most: pixels in all its frames.
constexpr std::int64_t pixels_a_file = 64'000'000;

// The film's `part`th file: <name>.1.webp, <name>.2.webp (no name of a cut has a `.`: another's film is never one).
fs::path part_of(const fs::path& file, int part) {
    fs::path out = file.parent_path() / file.stem();
    out += std::format(".{}", part);
    out += file.extension();
    return out;
}

// As an animated WebP, or several one after another where one would hold too much. The files, or why not: written once
// the last frame is drawn, so what stops the film leaves none.
std::expected<std::vector<fs::path>, std::string> as_webp(work::Film& film, const fs::path& file, int fps, int quality) {
    std::vector<std::vector<std::uint8_t>> parts;
    std::vector<mrender::raster::Surface> held;
    std::size_t most = 1;
    const auto close = [&]() -> std::expected<void, std::string> {
        std::vector<mlibs::image::View> views;
        for (const mrender::raster::Surface& one : held) views.push_back(view_of(one));
        auto coded = mlibs::image::encode_animated_webp(views, {.delay_num = 1, .delay_den = static_cast<std::uint16_t>(fps), .loops = 0, .quality = static_cast<float>(quality)});
        if (!coded) return std::unexpected(coded.error());
        parts.push_back(std::move(*coded)), held.clear();
        return {};
    };
    for (std::size_t index = 0; index < film.count(); ++index) {
        const auto picture = film.frame(index);
        if (!picture) return std::unexpected(picture.error());
        if (index == 0) {
            const std::int64_t pixels = std::int64_t{(*picture)->width()} * (*picture)->height();
            if (pixels > pixels_a_file) return std::unexpected(std::format("a frame of {} pixels is more than one file holds ({})", pixels, pixels_a_file));
            most = static_cast<std::size_t>(pixels_a_file / pixels);
        }
        held.push_back(**picture);
        if (held.size() == most)
            if (const auto closed = close(); !closed) return std::unexpected(closed.error());
    }
    if (!held.empty())
        if (const auto closed = close(); !closed) return std::unexpected(closed.error());
    std::error_code error;
    fs::create_directories(os::fs::extended(file.parent_path()), error);
    std::vector<fs::path> out;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        out.push_back(parts.size() == 1 ? file : part_of(file, static_cast<int>(index) + 1));
        if (const auto written = os::fs::write_atomic(out.back(), std::string_view(reinterpret_cast<const char*>(parts[index].data()), parts[index].size())); !written)
            return std::unexpected(std::format("`{}` is not written: {}", utf8(out.back()), written.error().message()));
    }
    // What an earlier run of the same film left beside them.
    if (parts.size() > 1) fs::remove(os::fs::extended(file), error);
    for (int part = parts.size() > 1 ? static_cast<int>(parts.size()) + 1 : 1; fs::remove(os::fs::extended(part_of(file, part)), error); ++part) {}
    return out;
}

// The film's frames as an encoder asks for them.
class Frames final : public vid::FrameSource {
public:
    explicit Frames(work::Film& film) : film_(film) {}
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        return film_.frame(static_cast<std::size_t>(index)).transform([](const mrender::raster::Surface* picture) { return view_of(*picture); });
    }

private:
    work::Film& film_;
};

// What a film of work is heard with (`--sound`): what the cut states, that and what the acts sound like, or nothing.
enum class Sound { cut, acts, none };

// What was made of a film's sound, for its record.
struct Heard {
    std::vector<work::ActSound> acts;
    double                      loudness = -std::numeric_limits<double>::infinity();  // LUFS, integrated
    float                       peak = 0;                                             // the true peak, 1 full scale
    bool                        any = false;                                          // a sound track
};

// The sound of the film: its cut's audio tracks and `sound:` clips, and the acts' (their bank, which the cut's clips may cue
// from too). No louder than −16 LUFS and under −1.5 dBTP as it is heard: the mix is held a little under both, for what a
// lossy code adds.
std::expected<std::vector<float>, std::string> sound_of(const Given& of, Sound sound, vid::Description& description, Heard& heard) {
    const bool stated = !of.cut_file.empty() && std::ranges::any_of(of.cut.tracks, [](const hanim::timeline::Track& one) {
        return !one.muted && (one.kind == hanim::timeline::Kind::audio ? !one.clips.empty() : std::ranges::any_of(one.clips, [](const hanim::timeline::Clip& clip) { return clip.source.starts_with("sound:"); }));
    });
    if (sound == Sound::none || (sound == Sound::cut && !stated)) return std::vector<float>{};
    if (sound == Sound::acts) {
        omui::Theme theme = of.look.theme == "dark" ? omui::Theme::dark_theme() : omui::Theme::light();
        if (!of.look.acts.is_null())
            if (const auto over = omui::put_acts(theme, of.look.acts); !over) return std::unexpected(std::format("the motions of acts: {}: {}", over.error().front().pointer, over.error().front().message));
        if (const auto put = work::put_cut_acts(theme, of.cut, of.look, of.seen); !put) return std::unexpected(put.error());
        heard.acts = work::act_sounds(of.seen, theme, of.cut);
    }
    description.audio = heard.any = true;
    constexpr std::string_view bank = "mstudio.acts.json";  // the acts' bank, handed to the reader below
    description.sounds = bank;
    for (const work::ActSound& one : heard.acts) description.cues.push_back({.sound = one.sound, .at = one.at, .gain = one.gain, .pan = one.pan});
    if (stated) description.timeline = utf8(of.cut_file.lexically_relative(mlibs::xdef::base_of(of.cut_file)));
    auto track = vid::soundtrack(description, stated ? mlibs::xdef::base_of(of.cut_file) : of.work.project, [&](const fs::path& data) -> std::expected<std::string, std::string> {
        if (data.filename() == bank) return std::string(work::act_bank());
        auto text = os::fs::read(data);
        if (!text) return std::unexpected(text.error().message());
        return std::string(*text);
    }, vid::read_sound);
    if (!track) return std::unexpected(std::format("its sound: {}", to_text(track.error())));
    const auto measured = [&] { return mlibs::signal::Audio{.samples = *track, .rate = static_cast<double>(description.rate), .channels = 2}; };
    constexpr double loudest = -16.2;
    constexpr float ceiling = 0.84f;
    float gain = 1;
    if (const double loudness = mlibs::signal::integrated_loudness(measured()); std::isfinite(loudness) && loudness > loudest)
        gain = static_cast<float>(std::pow(10.0, (loudest - loudness) / 20));
    if (const float peak = mlibs::signal::true_peak(measured()); peak * gain > ceiling) gain = ceiling / peak;
    for (float& sample : *track) sample *= gain;
    heard.loudness = mlibs::signal::integrated_loudness(measured()), heard.peak = mlibs::signal::true_peak(measured());
    return std::move(*track);
}

// As a WebM, with its sound (sound_of), if any.
std::expected<std::vector<fs::path>, std::string> as_webm(work::Film& film, const Given& of, const fs::path& file, int fps, int quality, Sound sound, Heard& heard) {
    const auto first = film.frame(0);
    if (!first) return std::unexpected(first.error());
    vid::Description description;
    description.width = (*first)->width(), description.height = (*first)->height(), description.fps = {fps, 1}, description.frames = static_cast<std::int64_t>(film.count());
    const auto track = sound_of(of, sound, description, heard);
    if (!track) return std::unexpected(track.error());
    vid::Format format = description.format();
    if (!description.audio) format.channels = 0;
    std::error_code error;
    fs::create_directories(os::fs::extended(file.parent_path()), error);
    const auto encoder = vid::webm_encoder(utf8(file.filename()), {.quality = quality});
    std::array<vid::Encoder*, 1> encoders{encoder.get()};
    vid::DirectoryOutput output(file.parent_path());
    Frames frames(film);
    if (const auto done = vid::encode(format, frames, *track, encoders, output); !done) return std::unexpected(done.error());
    return std::vector{file};
}

// ── a film's shot of recorded work ──

constexpr std::array<std::string_view, 6> look_words{"size", "theme", "language", "shown", "pace", "scale"};

// What a shot's `with` says of the look; its size and scale apart, since they make its pictures the film's size.
struct Said {
    work::Look                look;
    std::optional<omui::Size> size;
    std::optional<double>     scale;
};
std::expected<Said, vid::tool::Source::Refused> said_by(std::string_view with) {
    using Refused = vid::tool::Source::Refused;
    Said out;
    if (with.empty()) return out;
    if (auto unknown = vid::tool::unread("work", with, look_words)) return std::unexpected(std::move(*unknown));
    const auto document = mlibs::json::Document::parse(with, "with");
    if (!document) return std::unexpected(Refused{.message = "`with` is an object", .hint = {}, .with = ""});
    const auto root = document->root();
    const auto refused = [](std::string_view member, std::string message, std::string hint) {
        return std::unexpected(Refused{.message = std::move(message), .hint = std::move(hint), .with = std::format("/{}", member)});
    };
    if (const auto size = root["size"]) {
        const auto width = size[0uz].integer(), height = size[1uz].integer();
        if (!size.is_array() || size.size() != 2 || !width || !height || *width < 320 || *height < 200 || *width > 8192 || *height > 8192)
            return refused("size", "`size` is the window's, [width, height], at least [320, 200]", "size: [1152, 648]");
        out.size = omui::Size{static_cast<float>(*width), static_cast<float>(*height)};
    }
    if (const auto scale = root["scale"]) {
        const auto value = scale.number();
        if (!value || !(*value >= 0.5 && *value <= 4)) return refused("scale", "`scale` is pixels a point, from 0.5 to 4", "scale: 2");
        out.scale = *value;
    }
    if (const auto pace = root["pace"]) {
        const auto value = pace.number();
        if (!value || !(*value >= 0.25 && *value <= 4)) return refused("pace", "`pace` is how fast their motions are, from 0.25 to 4", "pace: 1.5");
        out.look.pace = *value;
    }
    if (const auto theme = root["theme"]) {
        const auto value = theme.text();
        if (!value || (*value != "light" && *value != "dark")) return refused("theme", "`theme` is light or dark", "theme: \"dark\"");
        out.look.theme = *value;
    }
    if (const auto language = root["language"]) {
        const auto value = language.text();
        if (!value || !mlibs::i18n::Locale::parse(*value)) return refused("language", "`language` is a language's tag", "language: \"zh-Hans\"");
        out.look.language = *value;
    }
    if (const auto shown = root["shown"]) {
        const auto value = shown.text();
        if (!value || !omui::parse_acts_level(*value)) return refused("shown", "`shown` is full, pointer, marks or off", "shown: \"pointer\"");
        out.look.shown = *value;
    }
    return out;
}

// The window and the scale that make pictures of the film's size: as `with` says; else a cut's own window, or the
// command's width in the film's shape; drawn at the film's pixels, not enlarged.
std::expected<void, std::string> fit(work::Look& look, const Said& said, const std::optional<hanim::timeline::Timeline>& cut, int width, int height) {
    const auto across = static_cast<float>(width), down = static_cast<float>(height);
    if (said.size) look.window = *said.size;
    else if (said.scale) look.window = {across / static_cast<float>(*said.scale), down / static_cast<float>(*said.scale)};
    else if (cut) look.window = {static_cast<float>(cut->width), static_cast<float>(cut->height)};
    else look.window = {look.window.width, look.window.width * down / across};
    look.scale = said.scale ? *said.scale : static_cast<double>(across / look.window.width);
    const auto scale = static_cast<float>(look.scale);
    // (As the window without a screen rounds its pixels.)
    if (std::lround(look.window.width * scale) == width && std::lround(look.window.height * scale) == height) return {};
    return std::unexpected(std::format("a window of {}x{} at {} is not the film's {}x{}: give the film the window's shape, or the window the film's (`size`, or `scale` alone)", look.window.width,
                                       look.window.height, look.scale, width, height));
}

// The project a film's work is of: a record's, whose `.mstudio/work` it lies in; else the film's own directory (a module's:
// its project), where the work lies under it; else the package the work's file is in.
fs::path project_for(const fs::path& requests, const fs::path& base) {
    const fs::path kept = requests.parent_path();
    if (kept.filename() == "work" && kept.parent_path().filename() == ".mstudio") return kept.parent_path().parent_path();
    if (const fs::path below = requests.lexically_relative(base); !below.empty() && *below.begin() != "..") return base;
    const fs::path package = mlibs::xdef::project_of(requests);
    std::error_code error;
    return fs::is_regular_file(os::fs::extended(package / "mcpp.toml"), error) ? package : base;
}

// What a shot names, read, and what its `with` says: refused at its place before anything is played.
struct Asked {
    Said  said;
    Named named;
};
std::expected<Asked, vid::tool::Source::Refused> asked_of(const vid::Description& shot, const fs::path& base) {
    using Refused = vid::tool::Source::Refused;
    auto said = said_by(shot.with);
    if (!said) return std::unexpected(std::move(said.error()));
    // (A window said makes the film's pictures or does not, whatever the work is.)
    if (said->size) {
        work::Look look;
        if (const auto fits = fit(look, *said, {}, shot.width, shot.height); !fits) return std::unexpected(Refused{.message = fits.error(), .hint = {}, .with = "/size"});
    }
    if (vid::is_content(shot.source))
        return std::unexpected(Refused{.message = "a work is a file: a record (`.requests.jsonl`), a list (`<name>.requests.xdef.ts`) or a cut of one (`<name>.timeline.xdef.json`)", .hint = {}, .with = {}});
    const fs::path home = fs::absolute(base.empty() ? fs::path(".") : base).lexically_normal();
    const fs::path file = (home / path_of(shot.source)).lexically_normal();
    if (std::error_code error; !fs::is_regular_file(os::fs::extended(file), error)) return std::unexpected(Refused{.message = std::format("there is no work `{}`", utf8(file)), .hint = {}, .with = {}});
    auto named = read_named(file, shot.source, [&](const fs::path& requests) { return project_for(requests, home); });
    if (!named) return std::unexpected(Refused{.message = std::move(named.error().what), .hint = {}, .with = {}});
    return Asked{std::move(*said), std::move(*named)};
}

// The shot's frames: the work film's, onwards.
class Shown final : public vid::FrameSource {
public:
    work::Work                        work;
    work::Look                        look;
    work::Opens                       opens;
    std::shared_ptr<const work::Seen> seen;
    std::unique_ptr<work::Film>       film;  // of the four above

    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        return film->frame(static_cast<std::size_t>(index)).transform([](const mrender::raster::Surface* picture) { return view_of(*picture); });
    }
    [[nodiscard]] bool forward_only() const noexcept override { return true; }
};

}  // namespace

namespace work {
void close_devices() {
    for (auto& [device, drawing] : drawings()) drawing->drawer.reset();
    drawings().clear();
}
}  // namespace work

vid::tool::Source work_source() {
    using Source = vid::tool::Source;
    struct Kept {
        std::shared_ptr<Drawing>                                             drawing;  // what the film's tool chose
        std::map<std::string, std::shared_ptr<const work::Seen>, std::less<>> seen;    // first runs, by what each was made from
    };
    const auto kept = std::make_shared<Kept>();
    Source source;
    source.ends = true;
    source.extent = [](const vid::Description& shot, const fs::path& base) -> std::expected<Source::Extent, Source::Refused> {
        const auto asked = asked_of(shot, base);
        if (!asked) return std::unexpected(asked.error());
        // A cut's length; else the work whole: a second and a half past the last request.
        const auto& requests = asked->named.work.record.requests;
        const double seconds = asked->named.cut ? mlibs::time::to_seconds(asked->named.cut->duration()) : (requests.empty() ? 0.0 : requests.back().at) + 1.5;
        return Source::Extent{.width = 0, .height = 0, .seconds = seconds};
    };
    source.frames = [kept](const vid::Description& shot, const fs::path& base, std::int64_t) -> std::expected<std::unique_ptr<vid::FrameSource>, Source::Refused> {
        const auto refused = [](std::string why) { return std::unexpected(Source::Refused{.message = std::move(why), .hint = {}, .with = {}}); };
        auto asked = asked_of(shot, base);
        if (!asked) return std::unexpected(std::move(asked.error()));
        auto out = std::make_unique<Shown>();
        out->look = asked->said.look;
        out->look.tables = std::move(asked->named.tables);
        if (const auto fits = fit(out->look, asked->said, asked->named.cut, shot.width, shot.height); !fits) return refused(fits.error());
        if (!kept->drawing) {
            auto drawing = drawing_on("auto");
            if (!drawing) return refused(drawing.error());
            kept->drawing = std::move(*drawing);
        }
        const auto told = std::make_shared<std::vector<std::string>>();
        out->opens = opens_here(told, kept->drawing);
        out->work = std::move(asked->named.work);
        const std::string from = std::format("{}|{}|{}", made_from(out->work, asked->named.file, out->look), out->look.theme, out->look.language);
        auto& first = kept->seen[from];
        if (!first) {
            auto run = work::seen(out->work, out->look, out->opens);
            if (!run) return refused(std::move(run.error()));
            first = std::make_shared<const work::Seen>(std::move(*run));
        }
        out->seen = first;
        auto film = work::film(out->work, *out->seen, asked->named.cut ? std::move(*asked->named.cut) : work::whole(*out->seen, out->look), out->look, shot.fps, out->opens);
        if (!film) return refused(std::move(film.error()));
        out->film = std::move(*film);
        return out;
    };
    source.draw_on = [kept](std::string_view device) -> std::expected<void, std::string> {
        auto drawing = drawing_on(std::string(device));
        if (!drawing) return std::unexpected(std::move(drawing.error()));
        kept->drawing = std::move(*drawing);
        return {};
    };
    source.drawn = [kept] {
        return kept->drawing ? Source::Drawn{.on = std::string(kept->drawing->on()), .no_device = kept->drawing->wrong} : Source::Drawn{};
    };
    return source;
}

vid::tool::Sources film_sources() {
    vid::tool::Sources sources = meng::cli::video_sources();
    sources.kinds.emplace("work", work_source());
    return sources;
}

int work_list(const agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const fs::path project = fs::absolute(path_of(arguments.value("dir").value_or("."))), kept = project / ".mstudio" / "work";
    std::vector<fs::path> files;
    std::error_code error;
    for (auto entries = fs::directory_iterator(os::fs::extended(kept), error); !error && entries != fs::directory_iterator(); entries.increment(error))
        if (utf8(entries->path().filename()).ends_with(".requests.jsonl")) files.push_back(kept / entries->path().filename());
    std::ranges::sort(files, std::greater{});
    std::string said;
    for (const fs::path& file : files) {
        const auto read = work::read(file, project);
        if (!read) {
            err << std::format("mstudio work list: {}\n", read.error());
            continue;
        }
        const std::vector<agent::Requested>& requests = read->record.requests;
        if (read->record.recorded && requests.empty()) continue;  // a session in which nothing was done
        std::map<std::string, std::size_t> by;
        for (const agent::Requested& one : requests) ++by[one.by_others() ? std::string("another program") : openas::format(one.by)];
        std::string who;
        for (const auto& [actor, count] : by) who += std::format("{}{}:{}", who.empty() ? "" : ",", mlibs::quote::json(actor), count);
        said += std::format(R"({}{{"work":{},"began":{},"seconds":{:.1f},"requests":{},"by":{{{}}}}})", said.empty() ? "" : ",", mlibs::quote::json(utf8(file)), mlibs::quote::json(read->record.began),
                            requests.empty() ? 0.0 : requests.back().at, requests.size(), who);
    }
    out << std::format(R"({{"works":[{}]}})", said) << '\n';
    return 0;
}

int work_cut(const agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    auto of = given(arguments, false);
    if (!of) return failed(err, "cut", of.error());
    tell(*of, err, "cut");
    const fs::path file = arguments.value("out") ? fs::absolute(path_of(*arguments.value("out"))) : place_for(*of, ".timeline.xdef.json");
    if (std::error_code error; fs::exists(os::fs::extended(file), error) && !arguments.flag("force"))
        return failed(err, "cut", {std::format("`{}` is there already, and may have been worked on: name another (`--out`), or `--force`", utf8(file)), 2});
    // Each stretch names the record it is of, from the cut's base (whole, on another drive).
    const auto track = std::ranges::find(of->cut.tracks, "work", &hanim::timeline::Track::name);
    fs::path source = fs::absolute(of->file).lexically_normal().lexically_relative(fs::absolute(mlibs::xdef::base_of(file)).lexically_normal());
    if (source.empty()) source = of->file;
    if (track != of->cut.tracks.end())
        for (hanim::timeline::Clip& clip : track->clips) clip.source = utf8(source);
    std::error_code error;
    fs::create_directories(os::fs::extended(file.parent_path()), error);
    if (const auto written = os::fs::write_atomic(file, hanim::timeline::write_timeline(of->cut)); !written) return failed(err, "cut", {std::format("`{}` is not written: {}", utf8(file), written.error().message())});
    out << std::format(R"({{"cut":{},"seconds":{:.2f},"of":{:.2f},"acts":{},"clips":{}{}}})", mlibs::quote::json(utf8(file)), mlibs::time::to_seconds(of->cut.duration()), of->seen.length, of->seen.acts.size(),
                       track == of->cut.tracks.end() ? 0 : track->clips.size(), left_out_of(of->work))
        << '\n';
    return 0;
}

int work_still(const agent::Arguments& arguments, std::ostream& out, std::ostream& err, std::shared_ptr<void>& kept) {
    auto played = std::static_pointer_cast<Played>(kept);
    auto of = given(arguments, true, played.get(), true);
    if (!of) return failed(err, "still", of.error());
    double at = 0;
    if (const auto read = number(arguments, "at", at, 0.0, mlibs::time::to_seconds(of->cut.duration())); !read) return failed(err, "still", read.error());
    // Drawn as a film of sixty frames a second comes to it: what was on its way is.
    constexpr int fps = 60;
    const auto frame_at = static_cast<std::size_t>(std::llround(at * fps));
    if (const std::string shown_by = of->shown_by(); !played || !played->film || played->shown_by != shown_by || played->next > frame_at + 1) {
        kept = played = std::make_shared<Played>(Played{.of = std::move(*of), .shown_by = shown_by, .film = nullptr, .next = 0});
        auto film = work::film(played->of.work, played->of.acts(), played->of.cut, played->of.look, {fps, 1}, played->of.opens, played->of.seeing.get());
        if (!film) return failed(err, "still", {film.error()});
        played->film = std::move(*film);
    }
    const std::size_t last = std::min(played->film->count() - 1, frame_at);
    // (Those between are stepped and not drawn: a moment sought is the one a film shows there.)
    const auto picture = played->film->frame(last);
    if (!picture) return kept.reset(), failed(err, "still", {picture.error()});
    played->next = last + 1;
    tell(played->of, err, "still");
    const fs::path file = arguments.value("out") ? fs::absolute(path_of(*arguments.value("out"))) : place_for(played->of, ".png");
    std::error_code error;
    fs::create_directories(os::fs::extended(file.parent_path()), error);
    if (const auto saved = mlibs::image::save_png(file, view_of(**picture)); !saved) return failed(err, "still", {saved.error()});
    out << std::format(R"({{"out":{},"at":{:.3f},"size":[{},{}],"drawn_on":{}{}}})", mlibs::quote::json(utf8(file)), static_cast<double>(last) / fps, (*picture)->width(), (*picture)->height(),
                       mlibs::quote::json(played->of.drawing->on()), left_out_of(played->of.work))
        << '\n';
    return 0;
}

int work_film(const agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    auto of = given(arguments, true);
    if (!of) return failed(err, "film", of.error());
    const fs::path file = arguments.value("out") ? fs::absolute(path_of(*arguments.value("out"))) : place_for(*of, ".webp");
    const bool webm = file.extension() == ".webm";
    int fps = webm ? 60 : 10, quality = webm ? 24 : 80;
    if (const auto read = number(arguments, "fps", fps, 1, 60); !read) return failed(err, "film", read.error());
    if (const auto read = number(arguments, "quality", quality, 0, webm ? 63 : 100); !read) return failed(err, "film", read.error());
    const std::string named = arguments.value("sound").value_or("cut");
    if (!webm && arguments.value("sound") && named != "none") return failed(err, "film", {std::format("a WebP carries no sound: `--sound {}` needs `--out <name>.webm`", named), 2});
    const Sound sound = named == "acts" ? Sound::acts : named == "none" ? Sound::none : Sound::cut;
    Heard heard;
    auto film = work::film(of->work, of->seen, of->cut, of->look, {fps, 1}, of->opens);
    if (!film) return failed(err, "film", {film.error()});
    const auto files = webm ? as_webm(**film, *of, file, fps, quality, sound, heard) : as_webp(**film, file, fps, quality);
    tell(*of, err, "film");
    if (!files) return failed(err, "film", {files.error()});
    std::string said;
    std::uintmax_t bytes = 0;
    std::error_code error;
    for (const fs::path& one : *files) {
        const std::uintmax_t size = fs::file_size(os::fs::extended(one), error);
        said += std::format(R"({}{{"out":{},"bytes":{}}})", said.empty() ? "" : ",", mlibs::quote::json(utf8(one)), size);
        bytes += size;
    }
    // The sound, where there is one: how loud, how near full, and what the acts are heard to do, each at its sample.
    std::string sounded = "null";
    if (heard.any) {
        std::string acts;
        for (const work::ActSound& one : heard.acts) acts += std::format(R"({}{{"sample":{},"sound":{}}})", acts.empty() ? "" : ",", std::llround(one.at * 48000), mlibs::quote::json(one.sound));
        sounded = std::format(R"({{"lufs":{},"peak":{:.3f},"acts":[{}]}})", std::isfinite(heard.loudness) ? std::format("{:.1f}", heard.loudness) : std::string("null"), heard.peak, acts);
    }
    out << std::format(R"({{"files":[{}],"bytes":{},"frames":{},"fps":{},"seconds":{:.2f},"size":[{},{}],"scale":{},"shown":"{}","acts":{},"requests":{},"drawn_on":{},"sound":{}{}}})", said, bytes, (*film)->count(), fps,
                       mlibs::time::to_seconds(of->cut.duration()), of->look.window.width, of->look.window.height, of->look.scale, of->look.shown, of->seen.acts.size(), of->work.record.requests.size(),
                       mlibs::quote::json(of->drawing->on()), sounded, left_out_of(of->work))
        << '\n';
    return 0;
}

}  // namespace mstudio::cli
