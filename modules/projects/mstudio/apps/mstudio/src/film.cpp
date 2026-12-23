// mstudio workbench film (cli.cppm): the workbench on a copy of a project, in a window without a screen on a virtual
// clock, asked the requests of a list at their seconds — each by its own actor on a session of their own, decided and
// recorded as in a window — and recorded frame by frame into an animated WebP (several, one after another, where one
// would hold more than 64 million pixels). An act that is refused ends the run with its place and the reason and writes
// no film: a film never shows what did not happen.
//
//     // boards/workbench.requests.xdef.ts
//     export default defineRequests([
//       { at: 0, as: "person:ana", request: { op: "workbench.area.switch", area: "preview", editor: "preview", of: "…" } },
//       { at: 2, as: "agent:ada", request: { op: "point", subject: "document", at: "…" } },
//     ]);
//
// The project is read, not changed: a copy in a scratch directory is opened and edited. The picture is a spectator's:
// the person at the window is marked as the others are.
module mstudio.cli;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import mlibs.xdef;
import meng.agent;
import mstudio;
import mstudio.editors;
import mstudio.project;
import mstudio.project.designers;  // the workbench's own, which `open` carries
import omui;
import mlibs.quote;

namespace mstudio::cli {

namespace {

namespace agent = meng::agent;
namespace fs = std::filesystem;

// One request of the list: when, by whom, and the request as its JSON line.
struct Act {
    double at = 0;
    openas::Actor by;
    std::string op, request;
};

// The list of a `<name>.requests.xdef.ts` (or its snapshot), each entry at or after the one before it. Error: what is
// wrong, at its pointer.
std::expected<std::vector<Act>, std::string> acts_of(const fs::path& file) {
    const std::string name = mcpplibs::os::fs::utf8(file);
    const auto snapshot = declared_snapshot(file, "requests");
    if (!snapshot) return std::unexpected(to_text(snapshot.error()));
    const auto parsed = mlibs::json::Document::parse(*snapshot, name);
    if (!parsed) return std::unexpected(std::format("{}: its snapshot does not read", name));
    const auto root = parsed->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "requests", 1)) return std::unexpected(std::format("{}: {}", name, *wrong));
    if (!root["requests"].is_array() || root["requests"].size() == 0)
        return std::unexpected(std::format("{}: /requests: a list of {{ at, as, request }}, at least one", name));
    std::vector<Act> out;
    std::optional<openas::Actor> person;
    for (const auto& entry : root["requests"].items()) {
        const auto wrong = [&](std::string_view what) { return std::unexpected(std::format("{}: /requests/{}: {}", name, out.size(), what)); };
        const auto at = entry["at"].number();
        const auto who = entry["as"].text();
        const auto op = entry["request"]["op"].text();
        if (!at || *at < 0 || !who || !op || entry.size() != 3)
            return wrong("{ at: seconds from the film's start, as: \"person:…\" or \"agent:…\", request: { op, … } }");
        if (!out.empty() && *at < out.back().at) return wrong("`at` is before the entry before it: the list is in the order of the film");
        const auto actor = openas::parse(*who);
        if (!actor || (actor->kind != openas::Kind::person && actor->kind != openas::Kind::agent))
            return wrong(std::format("`as` is a person or an agent as openas writes one (person:ana, agent:ada), not `{}`", *who));
        if (actor->kind == openas::Kind::person) {
            if (person && openas::format(*person) != openas::format(*actor))
                return wrong(std::format("a window has one person at it, `{}` here", openas::format(*person)));
            person = actor;
        }
        out.push_back({.at = *at, .by = *actor, .op = std::string(*op), .request = entry["request"].dump()});
    }
    return out;
}

// A directory of the system's for one run, gone with it.
struct Scratch {
    fs::path path = fs::temp_directory_path() / std::format("mstudio-film-{:08x}", std::random_device{}());
    Scratch() = default;
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

// The project copied to film it: what was made from it (out, target, build, boards), its repository and the designer's
// history stay where they are, and so does what one person arranged and did in the workbench there (.mstudio's).
std::expected<void, std::string> copy_project(const fs::path& from, const fs::path& to) {
    constexpr std::array<std::string_view, 6> left{"out", "target", "build", "boards", ".git", ".omui"};
    std::error_code error;
    fs::create_directories(to, error);
    for (auto entries = fs::directory_iterator(from, error); !error && entries != fs::directory_iterator(); entries.increment(error)) {
        if (std::ranges::contains(left, mcpplibs::os::fs::utf8(entries->path().filename()))) continue;
        fs::copy(entries->path(), to / entries->path().filename(), fs::copy_options::recursive | fs::copy_options::copy_symlinks, error);
    }
    if (error) return std::unexpected(std::format("`{}` cannot be copied to be filmed: {}", mcpplibs::os::fs::utf8(from), error.message()));
    for (const std::string_view own : {"workbench.json", "facts.jsonl", "history", "trust.json", "following.json"}) fs::remove_all(to / ".mstudio" / own, error);
    return {};
}

// Who asks in the film: the person through the window's studio, each agent through a session of its own on the books
// the window keeps, governed as one an agent reaches the window by.
class Cast {
public:
    Cast(Project& project, omui::Runtime& runtime) : project_(project), runtime_(runtime) {}

    // Error: the request was refused, or is not answered at once.
    std::expected<void, std::string> ask(const Act& act) {
        if (act.by.kind == openas::Kind::person) {
            const auto reply = project_.studio().ask(act.request);
            if (reply.later) return std::unexpected(std::string("not answered at once"));
            if (!reply.done) return std::unexpected(std::format("refused ({}): {}", reply.code, reply.text));
            return {};
        }
        auto& session = agents_[openas::format(act.by)];
        if (!session) {
            const Governance rule = project_.workbench().governance();
            session = std::make_unique<agent::SubjectSession>(project_.studio().held(),
                                                              agent::SessionOptions{.access = rule.access, .actor = act.by, .facts = rule.facts, .changes = rule.changes,
                                                                                    .annotations = rule.annotations, .claims = rule.claims, .clock = rule.clock,
                                                                                    .presence = rule.presence, .wake = runtime_.kernel_books().wake,
                                                                                    .approvals = rule.approvals, .levels = rule.levels,
                                                                                    .role_of = runtime_.kernel_books().role_of});
        }
        std::optional<std::int64_t> ended;
        std::string code, text;
        session->request(act.request, [&](std::string_view record) {
            const auto parsed = mlibs::json::Document::parse(record, "record");
            if (!parsed) return;
            const auto root = parsed->root();
            const auto kind = root["kind"].text().value_or("");
            if (kind == "error") code = root["code"].text().value_or(""), text = root["text"].text().value_or("");
            if (kind == "result") ended = root["exitCode"].integer().value_or(-1);
        });
        if (!ended) return std::unexpected(std::string("not answered at once"));
        if (*ended != 0) return std::unexpected(std::format("refused ({}): {}", code, text));
        return {};
    }

private:
    Project& project_;
    omui::Runtime& runtime_;
    std::map<std::string, std::unique_ptr<agent::SubjectSession>> agents_;
};

// What one file holds at most: pixels in all its frames.
constexpr std::int64_t pixels_a_file = 64'000'000;

struct Film {
    int width = 1152, height = 648, fps = 10, quality = 80;
    double scale = 1, seconds = 0;
    // A frame's pixels as it is drawn.
    [[nodiscard]] std::int64_t pixels() const { return std::llround(width * scale) * std::llround(height * scale); }
};

// The options of a run; `last` the list's last moment, a second and a half before the end when no length is given.
std::expected<Film, std::string> film_of(const agent::Arguments& arguments, double last) {
    Film film;
    film.seconds = last + 1.5;
    if (const auto size = arguments.value("size")) {
        const auto by = size->find('x');
        if (by == std::string::npos || std::from_chars(size->data(), size->data() + by, film.width).ec != std::errc{} ||
            std::from_chars(size->data() + by + 1, size->data() + size->size(), film.height).ec != std::errc{} || film.width < 320 || film.height < 200)
            return std::unexpected(std::format("`--size {}` is WxH, at least 320x200", *size));
    }
    const auto whole = [&](std::string_view key, int& out, int low, int high) -> std::expected<void, std::string> {
        const auto given = arguments.value(key);
        if (!given) return {};
        if (std::from_chars(given->data(), given->data() + given->size(), out).ec != std::errc{} || out < low || out > high)
            return std::unexpected(std::format("`--{} {}` is a whole number from {} to {}", key, *given, low, high));
        return {};
    };
    if (auto read = whole("fps", film.fps, 1, 60); !read) return std::unexpected(read.error());
    if (auto read = whole("quality", film.quality, 0, 100); !read) return std::unexpected(read.error());
    if (const auto given = arguments.value("scale")) {
        if (std::from_chars(given->data(), given->data() + given->size(), film.scale).ec != std::errc{} || film.scale < 0.5 || film.scale > 4)
            return std::unexpected(std::format("`--scale {}` is a number from 0.5 to 4", *given));
    }
    if (film.pixels() > pixels_a_file) return std::unexpected(std::format("a frame of {} pixels is more than one file holds ({})", film.pixels(), pixels_a_file));
    if (const auto given = arguments.value("seconds")) {
        if (std::from_chars(given->data(), given->data() + given->size(), film.seconds).ec != std::errc{} || film.seconds <= last)
            return std::unexpected(std::format("`--seconds {}` is the film's length, past the list's last moment ({} s)", *given, last));
    }
    return film;
}

// The film's file, or its `part`th: <name>-1.webp, <name>-2.webp.
fs::path part_of(const fs::path& file, int part) {
    fs::path out = file.parent_path() / file.stem();
    out += std::format("-{}", part);
    out += file.extension();
    return out;
}

// The parts written in `from` put in their places, and what an earlier run of the same film left beside them taken
// away. Error: one cannot be written.
std::expected<std::vector<fs::path>, std::string> placed(const std::vector<fs::path>& from, const fs::path& file) {
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    std::vector<fs::path> out;
    for (std::size_t index = 0; index < from.size(); ++index) {
        out.push_back(from.size() == 1 ? file : part_of(file, static_cast<int>(index) + 1));
        if (!fs::copy_file(from[index], out.back(), fs::copy_options::overwrite_existing, error))
            return std::unexpected(std::format("`{}` is not written: {}", mcpplibs::os::fs::utf8(out.back()), error.message()));
    }
    if (from.size() > 1) fs::remove(file, error);
    for (int part = from.size() > 1 ? static_cast<int>(from.size()) + 1 : 1; fs::remove(part_of(file, part), error); ++part) {}
    return out;
}

}  // namespace

int workbench_film(const agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const auto failed = [&err](std::string_view what, int code = 1) {
        err << std::format("mstudio workbench film: {}\n", what);
        return code;
    };
    const fs::path requests = fs::absolute(mcpplibs::os::fs::from_utf8(arguments.value("requests").value_or("")));
    const fs::path dir = fs::absolute(mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or(".")));
    std::error_code error;
    if (!fs::is_directory(dir, error)) return failed(std::format("`{}` is no directory: name a project's (`--dir`)", mcpplibs::os::fs::utf8(dir)), 2);
    const auto acts = acts_of(requests);
    if (!acts) return failed(acts.error(), 2);
    const auto film = film_of(arguments, acts->back().at);
    if (!film) return failed(film.error(), 2);
    std::string stem = mcpplibs::os::fs::utf8(requests.filename());
    if (const auto at = stem.find('.'); at != std::string::npos) stem.resize(at);
    const fs::path file = arguments.value("out") ? fs::absolute(mcpplibs::os::fs::from_utf8(*arguments.value("out"))) : dir / "boards" / mcpplibs::os::fs::from_utf8(stem + ".webp");

    const Scratch scratch;
    const fs::path copy = scratch.path / dir.filename();
    if (const auto copied = copy_project(dir, copy); !copied) return failed(copied.error());
    Opening opening{.directory = copy, .domains = domains(), .plugins = {}, .installed = installed_plugins(copy), .carried = {}, .document = "", .follows = {}, .person = {},
                    .told = [&err](std::string_view what) { err << std::format("mstudio workbench film: {}\n", what); }};
    for (const Act& act : *acts)
        if (act.by.kind == openas::Kind::person) opening.person = act.by;
    if (auto carried = designers(mcpplibs::os::dirs::cache().value_or(fs::temp_directory_path()) / "mstudio")) opening.carried = std::move(*carried);
    auto opened = Project::open(std::move(opening));
    if (!opened) return failed(opened.error());
    Project& project = **opened;

    omui::HeadlessOptions options;
    options.size = {static_cast<float>(film->width), static_cast<float>(film->height)};
    options.scale = static_cast<float>(film->scale);
    options.app = "dev.meng.studio";
    omui::Headless headless(options);
    omui::Runtime& runtime = headless.runtime();
    project.attach(runtime);
    struct Detach {
        Project& project;
        omui::Runtime& runtime;
        ~Detach() { project.detach(runtime); }
    } const detach{project, runtime};
    headless.mount("main", editors::window(project.studio()));
    // Who is at work, over the window as its host mounts it; a spectator's: the person here is marked too.
    runtime.set_slot_presented(omui::agent_presence_slot, false);
    runtime.mount(omui::agent_presence_slot, omui::agent_presence({.id = "presence"}));
    runtime.kernel_books().person.clear();

    Cast cast(project, runtime);
    std::size_t next = 0;
    // The requests due by `moment`, in the list's order.
    const auto act_until = [&](double moment) -> std::expected<void, std::string> {
        for (; next < acts->size() && (*acts)[next].at <= moment; ++next) {
            const Act& act = (*acts)[next];
            if (const auto done = cast.ask(act); !done)
                return std::unexpected(std::format("/requests/{} (at {} s, {}, {}) {}", next, act.at, openas::format(act.by), act.op, done.error()));
        }
        return {};
    };
    // What is asked at the start sets the window up: the film begins once it is at rest.
    if (const auto set_up = act_until(0); !set_up) return failed(set_up.error());
    (void)headless.settle();
    const double start = headless.now().count();
    const int frames = static_cast<int>(std::lround(film->seconds * film->fps));
    // Written part by part beside the copy, and put in the project once the whole list has been asked.
    const std::size_t held = static_cast<std::size_t>(pixels_a_file / film->pixels());
    std::vector<fs::path> parts;
    const omui::RecordingOptions coding{.delay_num = 1, .delay_den = static_cast<std::uint16_t>(film->fps), .loops = 0, .quality = static_cast<float>(film->quality)};
    const auto write_part = [&]() -> std::expected<void, std::string> {
        parts.push_back(scratch.path / std::format("part-{}.webp", parts.size() + 1));
        if (const auto saved = headless.save_recording(parts.back(), coding); !saved)
            return std::unexpected(std::format("the film is not written: {}", saved.error().message));
        return {};
    };
    for (int frame = 0; frame < frames; ++frame) {
        const double moment = static_cast<double>(frame) / film->fps;
        if (const auto done = act_until(moment); !done) return failed(done.error());
        // At least one frame, so that what was just asked is in the picture.
        (void)headless.step();
        while (headless.now().count() - start < moment) (void)headless.step();
        headless.record();
        if (headless.recorded() == held)
            if (const auto written = write_part(); !written) return failed(written.error());
    }
    if (next < acts->size()) return failed(std::format("/requests/{} is at {} s, past the film's end", next, (*acts)[next].at));
    if (headless.recorded() > 0)
        if (const auto written = write_part(); !written) return failed(written.error());
    const auto files = placed(parts, file);
    if (!files) return failed(files.error());
    std::string said;
    std::uintmax_t bytes = 0;
    for (const fs::path& one : *files) {
        const std::uintmax_t size = fs::file_size(one, error);
        said += std::format(R"({}{{"out":{},"bytes":{}}})", said.empty() ? "" : ",", mlibs::quote::json(mcpplibs::os::fs::utf8(one)), size);
        bytes += size;
    }
    out << std::format(R"({{"files":[{}],"bytes":{},"frames":{},"fps":{},"size":[{},{}],"scale":{},"megapixels":{:.1f},"requests":{}}})", said, bytes, frames, film->fps, film->width,
                       film->height, film->scale, static_cast<double>(frames) * static_cast<double>(film->pixels()) / 1e6, acts->size())
        << '\n';
    return 0;
}

}  // namespace mstudio::cli
