// mstudio work list | cut | still | film (cli.cppm): a session's record, or a list of requests written by hand, played
// again in the workbench on a copy of its project (work.cppm) — its first cut written, a moment of a cut drawn, the
// whole made into a film. The project is read, never written; what did not happen as the record says is said with its
// place, and no film is written.
module mstudio.cli;

import std;
import mlibs.quote;
import mcpplibs.os;
import mlibs.i18n;
import mlibs.json;
import mlibs.image;
import mlibs.xdef;
import meng.agent;
import meng.video;
import meng.video.webm;
import hanim.timeline;
import mrender.raster;
import mrender.film;
import mrender.rhi.sdl;
import mlibs.rhi;
import mstudio;
import mstudio.project;
import mstudio.project.designers;
import omui;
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
    std::optional<mrender::rhi::sdl::Drawer> drawer;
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
    work::Seen                seen;
    std::string               seen_of;         // what the first run was made from: the same, and it comes to the same
    work::Opens               opens;
    hanim::timeline::Timeline cut;
    fs::path                  file, cut_file;  // as named; the cut's ("": made here)
    std::shared_ptr<std::vector<std::string>> told = std::make_shared<std::vector<std::string>>();  // what opening the project had to say
    std::shared_ptr<Drawing>  drawing;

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
        Opening opening{.directory = copy, .domains = domains([drawing] { return drawing->device(); }), .plugins = {}, .installed = installed_plugins(copy), .carried = {}, .document = "", .follows = {}, .person = {},
                        .told = [told](std::string_view what) { told->emplace_back(what); }};
        if (auto carried = designers(os::dirs::cache().value_or(fs::temp_directory_path()) / "mstudio")) opening.carried = std::move(*carried);
        return opening;
    };
}

std::expected<hanim::timeline::Direction, Wrong> rules_of(const agent::Arguments& arguments) {
    const auto rules = arguments.value("rules");
    if (!rules) return hanim::timeline::Direction{};
    const auto snapshot = declared_snapshot(fs::absolute(path_of(*rules)), "direction");
    if (!snapshot) return std::unexpected(Wrong{to_text(snapshot.error()), 2});
    const auto read = hanim::timeline::read_direction(*snapshot, *rules);
    if (!read) return std::unexpected(Wrong{std::format("{}: {}", *rules, to_text(read.error())), 2});
    return *read;
}

// A table of the motions acts are shown with (`acts@1`), as omui's put_acts takes it.
std::expected<omui::Value, Wrong> acts_of(const fs::path& file, std::string_view named) {
    const auto snapshot = declared_snapshot(file, "acts");
    if (!snapshot) return std::unexpected(Wrong{to_text(snapshot.error()), 2});
    const auto table = omui::parse_json(*snapshot);
    if (!table || !table->get("acts")) return std::unexpected(Wrong{std::format("{}: no table of acts (`acts@1`)", named), 2});
    return *table->get("acts");
}

// The work a command names, played a first time: a record, a list, or a cut, whose track `work` names one beside it.
// `whole`: with no cut of its own, all of it at its own pace; else its first cut. `before`: what was played before it.
std::expected<Given, Wrong> given(const agent::Arguments& arguments, bool whole, const Played* before = nullptr) {
    Given out;
    const auto named = arguments.value("work");
    if (!named) return std::unexpected(Wrong{"name a record (.mstudio/work/<when>.requests.jsonl), a list (<name>.requests.xdef.ts) or a cut of one (<name>.timeline.xdef.json)", 2});
    out.file = fs::absolute(path_of(*named));
    auto look = look_of(arguments);
    if (!look) return std::unexpected(look.error());
    out.look = std::move(*look);
    std::optional<hanim::timeline::Timeline> cut;
    if (named->contains(".timeline.xdef.")) {
        const auto snapshot = declared_snapshot(out.file, "timeline");
        if (!snapshot) return std::unexpected(Wrong{to_text(snapshot.error()), 2});
        auto read = hanim::timeline::read_timeline(*snapshot, *named);
        if (!read) return std::unexpected(Wrong{std::format("{}: {}", *named, to_text(read.error())), 2});
        cut = std::move(*read);
        const auto track = std::ranges::find(cut->tracks, "work", &hanim::timeline::Track::name);
        if (track == cut->tracks.end() || track->clips.empty() || track->clips.front().source.empty())
            return std::unexpected(Wrong{std::format("{}: its track `work` names no record: a clip's `source` is one, beside the cut", *named), 2});
        out.cut_file = out.file, out.file = out.file.parent_path() / path_of(track->clips.front().source);
        if (!arguments.value("size")) out.look.window = {static_cast<float>(cut->width), static_cast<float>(cut->height)};
        if (const auto rewritten = std::ranges::find(cut->tracks, "acts", &hanim::timeline::Track::name); rewritten != cut->tracks.end())
            for (const hanim::timeline::Clip& clip : rewritten->clips) {
                if (out.look.tables.contains(clip.source)) continue;
                auto table = acts_of(out.cut_file.parent_path() / path_of(clip.source), clip.source);
                if (!table) return std::unexpected(table.error());
                out.look.tables.emplace(clip.source, std::move(*table));
            }
    }
    auto read = work::read(out.file, project_of(arguments, out.file));
    if (!read) return std::unexpected(Wrong{read.error(), 2});
    out.work = std::move(*read);
    if (std::error_code error; !fs::is_directory(out.work.project, error)) return std::unexpected(Wrong{std::format("`{}` is no directory: name a project's (`--dir`)", utf8(out.work.project)), 2});
    if (const auto acts = arguments.value("acts")) {
        auto table = acts_of(fs::absolute(path_of(*acts)), *acts);
        if (!table) return std::unexpected(table.error());
        out.look.acts = std::move(*table);
    }
    // One for the process: a program that answers many questions opens the graphics card once.
    static std::map<std::string, std::shared_ptr<Drawing>> drawings;
    const std::string device = arguments.value("device").value_or("auto");
    if (device != "auto" && device != "gpu" && device != "cpu") return std::unexpected(Wrong{std::format("`--device {}` is auto, gpu or cpu", device), 2});
    auto& drawing = drawings[device];
    if (!drawing) drawing = std::make_shared<Drawing>(Drawing{.asked = device, .drawer = {}, .wrong = {}});
    if (device == "gpu" && !drawing->device()) return std::unexpected(Wrong{drawing->wrong});  // asked for: said before anything is played
    out.drawing = drawing;
    out.opens = opens_here(out.told, drawing);
    std::error_code gone;
    out.seen_of = std::format("{}|{}|{}|{}x{}|{}", utf8(out.file), fs::file_size(out.file, gone), fs::last_write_time(out.file, gone).time_since_epoch().count(), out.look.window.width, out.look.window.height,
                              work::state_of(out.work.project));
    if (before && before->of.seen_of == out.seen_of) {
        out.seen = before->of.seen;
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

// What opening the project had to say, once.
void tell(const Given& of, std::ostream& err, std::string_view command) {
    for (const std::string& what : std::exchange(*of.told, {})) err << std::format("mstudio work {}: {}\n", command, what);
}

mlibs::image::View view_of(const mrender::raster::Surface& surface) {
    return {reinterpret_cast<const std::uint8_t*>(surface.pixels().data()), surface.width(), surface.height(), surface.width() * 4, mlibs::image::Alpha::premultiplied};
}

// A file's name beside the work's: `boards/shown.webp` of `boards/shown.requests.xdef.ts`; of a record, in the project's
// boards.
fs::path beside(const Given& of, std::string_view ending) {
    const fs::path from = of.cut_file.empty() ? of.file : of.cut_file;
    std::string stem = utf8(from.filename());
    if (const auto at = stem.find('.'); at != std::string::npos) stem.resize(at);
    const bool record = of.cut_file.empty() && from.extension() == ".jsonl";
    return (record ? of.work.project / "boards" : from.parent_path()) / path_of(stem + std::string(ending));
}

// ── a film's file ──

// What one animated WebP holds at most: pixels in all its frames.
constexpr std::int64_t pixels_a_file = 64'000'000;

// The film's file, or its `part`th: <name>-1.webp, <name>-2.webp.
fs::path part_of(const fs::path& file, int part) {
    fs::path out = file.parent_path() / file.stem();
    out += std::format("-{}", part);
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
    fs::create_directories(file.parent_path(), error);
    std::vector<fs::path> out;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        out.push_back(parts.size() == 1 ? file : part_of(file, static_cast<int>(index) + 1));
        if (const auto written = os::fs::write_atomic(out.back(), std::string_view(reinterpret_cast<const char*>(parts[index].data()), parts[index].size())); !written)
            return std::unexpected(std::format("`{}` is not written: {}", utf8(out.back()), written.error().message()));
    }
    // What an earlier run of the same film left beside them.
    if (parts.size() > 1) fs::remove(file, error);
    for (int part = parts.size() > 1 ? static_cast<int>(parts.size()) + 1 : 1; fs::remove(part_of(file, part), error); ++part) {}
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

// As a WebM, with the sound its cut states (its music, its cues), if any.
std::expected<std::vector<fs::path>, std::string> as_webm(work::Film& film, const Given& of, const fs::path& file, int fps, int quality) {
    const auto first = film.frame(0);
    if (!first) return std::unexpected(first.error());
    vid::Description description;
    description.width = (*first)->width(), description.height = (*first)->height(), description.fps = {fps, 1}, description.frames = static_cast<std::int64_t>(film.count());
    std::vector<float> track;
    if (std::ranges::any_of(of.cut.tracks, [](const hanim::timeline::Track& one) { return one.kind == hanim::timeline::Kind::audio && !one.clips.empty(); }) && !of.cut_file.empty()) {
        description.audio = true, description.timeline = utf8(of.cut_file.filename());
        auto sound = vid::soundtrack(description, of.cut_file.parent_path(), [](const fs::path& data) -> std::expected<std::string, std::string> {
            auto text = os::fs::read(data);
            if (!text) return std::unexpected(text.error().message());
            return std::string(*text);
        });
        if (!sound) return std::unexpected(std::format("its sound: {}", to_text(sound.error())));
        track = std::move(*sound);
    }
    vid::Format format = description.format();
    if (!description.audio) format.channels = 0;
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    const auto encoder = vid::webm_encoder(utf8(file.filename()), {.quality = quality});
    std::array<vid::Encoder*, 1> encoders{encoder.get()};
    vid::DirectoryOutput output(file.parent_path());
    Frames frames(film);
    if (const auto done = vid::encode(format, frames, track, encoders, output); !done) return std::unexpected(done.error());
    return std::vector{file};
}

}  // namespace

int work_list(const agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const fs::path project = fs::absolute(path_of(arguments.value("dir").value_or("."))), kept = project / ".mstudio" / "work";
    std::vector<fs::path> files;
    std::error_code error;
    for (auto entries = fs::directory_iterator(kept, error); !error && entries != fs::directory_iterator(); entries.increment(error))
        if (utf8(entries->path().filename()).ends_with(".requests.jsonl")) files.push_back(entries->path());
    std::ranges::sort(files, std::greater{});
    std::string said;
    for (const fs::path& file : files) {
        const auto read = work::read(file, project);
        if (!read) {
            err << std::format("mstudio work list: {}\n", read.error());
            continue;
        }
        const std::vector<agent::Requested>& requests = read->record.requests;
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
    const fs::path file = arguments.value("out") ? fs::absolute(path_of(*arguments.value("out"))) : beside(*of, ".timeline.xdef.json");
    if (std::error_code error; fs::exists(file, error) && !arguments.flag("force"))
        return failed(err, "cut", {std::format("`{}` is there already, and may have been worked on: name another (`--out`), or `--force`", utf8(file)), 2});
    // Each stretch names the record it is of, beside the cut (whole, on another drive).
    const auto track = std::ranges::find(of->cut.tracks, "work", &hanim::timeline::Track::name);
    fs::path source = of->file.lexically_relative(file.parent_path());
    if (source.empty()) source = of->file;
    if (track != of->cut.tracks.end())
        for (hanim::timeline::Clip& clip : track->clips) clip.source = utf8(source);
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    if (const auto written = os::fs::write_atomic(file, hanim::timeline::write_timeline(of->cut)); !written) return failed(err, "cut", {std::format("`{}` is not written: {}", utf8(file), written.error().message())});
    out << std::format(R"({{"cut":{},"seconds":{:.2f},"of":{:.2f},"acts":{},"clips":{}}})", mlibs::quote::json(utf8(file)), mlibs::time::to_seconds(of->cut.duration()), of->seen.length, of->seen.acts.size(),
                       track == of->cut.tracks.end() ? 0 : track->clips.size())
        << '\n';
    return 0;
}

int work_still(const agent::Arguments& arguments, std::ostream& out, std::ostream& err, std::shared_ptr<void>& kept) {
    auto played = std::static_pointer_cast<Played>(kept);
    auto of = given(arguments, true, played.get());
    if (!of) return failed(err, "still", of.error());
    double at = 0;
    if (const auto read = number(arguments, "at", at, 0.0, mlibs::time::to_seconds(of->cut.duration())); !read) return failed(err, "still", read.error());
    // Drawn as a film of sixty frames a second comes to it: what was on its way is.
    constexpr int fps = 60;
    const auto frame_at = static_cast<std::size_t>(std::llround(at * fps));
    if (const std::string shown_by = of->shown_by(); !played || !played->film || played->shown_by != shown_by || played->next > frame_at + 1) {
        kept = played = std::make_shared<Played>(Played{.of = std::move(*of), .shown_by = shown_by, .film = nullptr, .next = 0});
        auto film = work::film(played->of.work, played->of.seen, played->of.cut, played->of.look, fps, played->of.opens);
        if (!film) return failed(err, "still", {film.error()});
        played->film = std::move(*film);
    }
    const std::size_t last = std::min(played->film->count() - 1, frame_at);
    std::expected<const mrender::raster::Surface*, std::string> picture = std::unexpected(std::string("the film is empty"));
    for (std::size_t index = std::min(last, played->next); index <= last; ++index) {
        if (picture = played->film->frame(index); !picture) return kept.reset(), failed(err, "still", {picture.error()});
        played->next = index + 1;
    }
    tell(played->of, err, "still");
    const fs::path file = arguments.value("out") ? fs::absolute(path_of(*arguments.value("out"))) : beside(played->of, ".png");
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    if (const auto saved = mlibs::image::save_png(file, view_of(**picture)); !saved) return failed(err, "still", {saved.error()});
    out << std::format(R"({{"out":{},"at":{:.3f},"size":[{},{}],"drawn_on":{}}})", mlibs::quote::json(utf8(file)), static_cast<double>(last) / fps, (*picture)->width(), (*picture)->height(),
                       mlibs::quote::json(played->of.drawing->on()))
        << '\n';
    return 0;
}

int work_film(const agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    auto of = given(arguments, true);
    if (!of) return failed(err, "film", of.error());
    const fs::path file = arguments.value("out") ? fs::absolute(path_of(*arguments.value("out"))) : beside(*of, ".webp");
    const bool webm = file.extension() == ".webm";
    int fps = webm ? 60 : 10, quality = webm ? 24 : 80;
    if (const auto read = number(arguments, "fps", fps, 1, 60); !read) return failed(err, "film", read.error());
    if (const auto read = number(arguments, "quality", quality, 0, webm ? 63 : 100); !read) return failed(err, "film", read.error());
    auto film = work::film(of->work, of->seen, of->cut, of->look, fps, of->opens);
    if (!film) return failed(err, "film", {film.error()});
    const auto files = webm ? as_webm(**film, *of, file, fps, quality) : as_webp(**film, file, fps, quality);
    tell(*of, err, "film");
    if (!files) return failed(err, "film", {files.error()});
    std::string said;
    std::uintmax_t bytes = 0;
    std::error_code error;
    for (const fs::path& one : *files) {
        const std::uintmax_t size = fs::file_size(one, error);
        said += std::format(R"({}{{"out":{},"bytes":{}}})", said.empty() ? "" : ",", mlibs::quote::json(utf8(one)), size);
        bytes += size;
    }
    out << std::format(R"({{"files":[{}],"bytes":{},"frames":{},"fps":{},"seconds":{:.2f},"size":[{},{}],"scale":{},"shown":"{}","acts":{},"requests":{},"drawn_on":{}}})", said, bytes, (*film)->count(), fps,
                       mlibs::time::to_seconds(of->cut.duration()), of->look.window.width, of->look.window.height, of->look.scale, of->look.shown, of->seen.acts.size(), of->work.record.requests.size(),
                       mlibs::quote::json(of->drawing->on()))
        << '\n';
    return 0;
}

}  // namespace mstudio::cli
