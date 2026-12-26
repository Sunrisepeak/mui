// A live window's pictures drawn on a thread of their own (Studio::draws_apart, Studio::shown): a picture that takes long
// holds up no frame; meanwhile the last one is shown, first a quick one, then the whole; what is asked meanwhile takes the
// place of what waits; a change not on disk yet is drawn again once it is; and where time is not the window's own — a
// film, a test — each picture is drawn where it is asked.
import std;
import mstudio.editors;
import omui.core;
import omui.host.headless;
import hanim;
import meng.agent;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

using Clock = std::chrono::steady_clock;
double since(Clock::time_point then) { return std::chrono::duration<double>(Clock::now() - then).count(); }

// What was drawn, on whichever thread.
struct Log {
    std::mutex mutex;
    std::vector<agent::PreviewAsk> asked;
    std::set<std::thread::id> threads;
    std::size_t let_go = 0;
    std::vector<agent::PreviewAsk> all() {
        const std::scoped_lock lock(mutex);
        return asked;
    }
};

// A sheet of 160 × 96 whose picture takes `parts` of 10 ms (`shutter` times as many, whole), its blue the moment's.
struct Sheet final : agent::DesignSubject {
    std::shared_ptr<Log> log = std::make_shared<Log>();
    std::shared_ptr<std::atomic<std::uint64_t>> version = std::make_shared<std::atomic<std::uint64_t>>(1);
    int parts = 0, shutter = 1;

    std::string_view name() const noexcept override { return "sheet"; }
    std::string_view interface_name() const noexcept override { return "sheet@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true}; }
    std::span<const agent::control::CatalogEntry> operations() const noexcept override { return {}; }
    std::uint64_t state_hash() const override { return *version; }
    void operate(std::string_view, const agent::Request&, agent::Answer& answer) override { answer.result(); }
    agent::Facets facets() const noexcept override { return {.preview = true}; }
    std::optional<Extent> extent(std::string_view of) override { return of == "torn" ? std::nullopt : std::optional(Extent{160, 96}); }
    std::expected<agent::Picture, std::string> preview(const agent::PreviewAsk& ask) override {
        {
            const std::scoped_lock lock(log->mutex);
            log->asked.push_back(ask);
            log->threads.insert(std::this_thread::get_id());
        }
        if (ask.at == "torn") return std::unexpected(std::string("it does not read"));
        const bool sharp = shutter > 1 && ask.moving;
        for (int part = 0; part < (sharp ? parts : parts * shutter); ++part) {
            if (ask.let_go.stop_requested()) {
                const std::scoped_lock lock(log->mutex);
                ++log->let_go;
                return std::unexpected(std::string("let go"));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        const auto width = static_cast<std::uint32_t>(std::ceil(160 * ask.scale)), height = static_cast<std::uint32_t>(std::ceil(96 * ask.scale));
        std::string bytes(std::size_t{width} * height * 4, '\xff');
        for (std::size_t at = 0; at < bytes.size(); at += 4) bytes[at + 2] = static_cast<char>(static_cast<int>(ask.time * 10));
        return agent::Picture{.format = std::string(agent::rgba8), .width = width, .height = height, .bytes = std::move(bytes), .sharp = sharp};
    }
};

struct Source final : editors::PictureSource {
    Sheet sheet;
    agent::Design* design(std::string_view subject) override { return subject == "sheet" ? sheet.design() : nullptr; }
};

// A window on a sheet, its pictures drawn apart by another that shares its log and its version; on the window's own time.
struct Desk {
    Sheet sheet;
    mstudio::PluginHost plugins;
    mstudio::Workbench workbench{editors::first_layout({.document = "page"}), plugins};
    std::unique_ptr<editors::Studio> studio;
    std::shared_ptr<std::atomic<int>> made = std::make_shared<std::atomic<int>>(0);
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {800, 480};
        return options;
    }()};
    double longest = 0;  // the longest frame, in seconds

    explicit Desk(int parts, int shutter = 1, bool live = true, const std::filesystem::path& kept = {}) {
        sheet.parts = parts, sheet.shutter = shutter;
        editors::add_editors(workbench);
        studio = std::make_unique<editors::Studio>(workbench, std::vector<agent::Subject*>{&sheet});
        studio->draws_apart({"sheet"}, [made = made, log = sheet.log, version = sheet.version, parts, shutter] {
            ++*made;
            auto source = std::make_unique<Source>();
            source->sheet.log = log, source->sheet.version = version, source->sheet.parts = parts, source->sheet.shutter = shutter;
            return source;
        }, kept);
        if (live) headless.runtime().clock() = hanim::Clock::interactive();
        editors::attach(*studio, headless.runtime());
    }
    ~Desk() { editors::detach(*studio, headless.runtime()); }
    // Frames as a live host runs them, until `done` (true) or five seconds have passed.
    bool until(const std::function<bool()>& done) {
        for (const auto began = Clock::now(); since(began) < 5;) {
            const auto frame = Clock::now();
            (void)headless.runtime().queue().drain();
            (void)headless.runtime().frame({});
            longest = std::max(longest, since(frame));
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        return false;
    }
    int blue(const editors::Studio::Shown& shown) { return shown.surface ? shown.surface->row(0)[0].b : -1; }
};

}  // namespace

static UTest cases{"mstudio.editors", [] {
    test("a picture that takes long holds up no frame of the window; a quick one is shown first, then the whole")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        Desk desk(30, 4);  // 0.3 s a picture without its blur, 1.2 s with it
        desk.headless.mount("main", editors::window(*desk.studio));
        const auto whole = [&] {
            const auto asked = desk.sheet.log->all();
            return !asked.empty() && !asked.back().moving;
        };
        (void)desk.until([&] { return !desk.sheet.log->all().empty(); });
        desk.longest = 0;  // (the window built)
        expect(desk.until(whole)) << "the whole one is asked";
        expect(desk.longest < 0.25) << std::format("the longest frame took {:.3f} s", desk.longest);
        const auto asked = desk.sheet.log->all();
        expect(fatal(asked.size() >= 2u));
        expect(asked.front().moving && asked.front().scale < asked.back().scale) << std::format("first at {}, then at {}", asked.front().scale, asked.back().scale);
        const std::scoped_lock lock(desk.sheet.log->mutex);
        expect(!desk.sheet.log->threads.contains(std::this_thread::get_id())) << "none on the window's thread";
        expect(*desk.made == 1);
    };

    test("the last picture is shown while another is drawn, and what stands is shown whole")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        Desk desk(5);
        const auto shown = [&](double time) { return desk.studio->shown("a", "page", time, 1, "sheet"); };
        const auto first = shown(1);
        expect(fatal(first.has_value()));
        expect(!first->surface && !first->whole) << "nothing yet";
        expect(desk.until([&] { return shown(1)->whole; }));
        expect(desk.blue(*shown(1)) == 10 && shown(1)->surface->width() == 160);
        const auto next = shown(2);
        expect(!next->whole && desk.blue(*next) == 10) << "the one before, meanwhile";
        expect(desk.until([&] { return shown(2)->whole; }));
        expect(desk.blue(*shown(2)) == 20);
        ++*desk.sheet.version;
        expect(!shown(2)->whole) << "the subject changed";
        expect(desk.until([&] { return shown(2)->whole; }));
        const std::size_t drawn = desk.sheet.log->all().size();
        (void)desk.until([count = 0]() mutable { return ++count > 20; });
        (void)shown(2);
        expect(desk.sheet.log->all().size() == drawn) << "nothing changed: nothing is drawn again";
    };

    test("a moment asked while another is drawn takes the place of those that wait; a whole one no longer wanted is let go")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        Desk desk(3, 100);  // 30 ms without its blur, 3 s with it
        double time = 0;
        const auto shown = [&] { return desk.studio->shown("a", "page", time, 1, "sheet"); };
        // Stood until the whole one is being drawn, then moved on.
        expect(desk.until([&] {
            (void)shown();
            const auto asked = desk.sheet.log->all();
            return !asked.empty() && !asked.back().moving;
        }));
        const auto moved = Clock::now();
        std::size_t asked = 0;
        (void)desk.until([&] {
            time += 0.1, ++asked;
            (void)desk.studio->shown("a", "page", time, 1, "sheet", true);
            return since(moved) > 0.5;
        });
        expect(desk.until([&] { return std::abs(desk.blue(*shown()) - static_cast<int>(time * 10)) <= 1; })) << "the last asked is what is shown";
        const std::size_t drawn = desk.sheet.log->all().size();
        expect(drawn >= 5u && drawn < asked) << std::format("{} drawn of {} asked", drawn, asked);
        const std::scoped_lock lock(desk.sheet.log->mutex);
        expect(desk.sheet.log->let_go == 1u) << "the whole one, given up";
    };

    test("played, the frames after the one shown are drawn before they are asked, each once; elsewhere on the way, it goes on from there")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        Desk desk(3);  // 30 ms a picture, ten frames a second
        const auto shown = [&](int frame) { return desk.studio->shown("a", "page", frame / 10.0, 1, "sheet", true, 10); };
        const auto play = [&](int from, int count) {
            int at_once = 0;
            for (int frame = from; frame < from + count; ++frame) {
                const auto asked = Clock::now();
                (void)shown(frame);
                at_once += desk.until([&] { return desk.blue(*shown(frame)) == frame || since(asked) > 0.1; }) && since(asked) < 0.02;
                (void)desk.until([&] { return since(asked) >= 0.1; });
            }
            return at_once;
        };
        // How many were there at once is judged where a time means something: on a machine nothing else uses (OMUI_BENCH=1).
        const bool timed = !mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty();
        const int at_first = play(0, 12);
        expect(!timed || at_first >= 9) << at_first << "there when they are asked, but for the first";
        const std::size_t drawn = desk.sheet.log->all().size();
        expect(drawn <= 12u + 4u + 1u) << drawn << " pictures of twelve frames";
        const int further_on = play(100, 6);
        expect(!timed || further_on >= 4) << further_on;
        // Stopped: no more of them.
        expect(desk.until([&] { return desk.studio->shown("a", "page", 10.5, 1, "sheet")->whole; }));
        const std::size_t stopped = desk.sheet.log->all().size();
        (void)desk.until([count = 0]() mutable { return ++count > 40; });
        expect(desk.sheet.log->all().size() == stopped);
    };

    test("what is not on disk yet is drawn, and drawn again once it is")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        Desk desk(1);
        auto files = std::make_shared<std::size_t>(1);
        desk.workbench.keep({.where = "disk", .unsaved = [files] { return mstudio::Unsaved{.files = *files, .why = {}}; }, .save = {}});
        const auto shown = [&] { return desk.studio->shown("a", "page", 1, 1, "sheet"); };
        expect(desk.until([&] { return shown()->surface != nullptr; })) << "shown meanwhile";
        expect(!shown()->whole);
        *files = 0;
        expect(desk.until([&] { return shown()->whole; }));
    };

    test("why there is no picture is told; two views of one document have each its own")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        Desk desk(1);
        expect(desk.until([&] { return !desk.studio->shown("a", "torn", 0, 1, "sheet").has_value(); }));
        expect(desk.studio->shown("a", "torn", 0, 1, "sheet").error() == "it does not read");
        expect(desk.until([&] {
            const auto small = desk.studio->shown("a", "page", 1, 0.5, "sheet"), large = desk.studio->shown("b", "page", 3, 1, "sheet");
            return small->whole && large->whole;
        }));
        expect(desk.studio->shown("a", "page", 1, 0.5, "sheet")->surface->width() == 80 && desk.blue(*desk.studio->shown("b", "page", 3, 1, "sheet")) == 30);
    };

    test("a window let go of while a picture is drawn does not wait for it")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        const auto began = [] {
            Desk desk(3, 200);  // 6 s, whole
            (void)desk.until([&] {
                (void)desk.studio->shown("a", "page", 1, 1, "sheet");
                const auto asked = desk.sheet.log->all();
                return !asked.empty() && !asked.back().moving;
            });
            return Clock::now();
        }();
        expect(since(began) < 1) << std::format("{:.2f} s", since(began));
    };

    test("opened again, a window shows at once what it showed, and draws it anew; of another moment or another state it shows nothing")[skip_if{!mlibs::testing::threads, "a page has no thread to draw on"}] = [] {
        const auto kept = mlibs::testing::scratch_dir("mstudio-pictures");
        {
            Desk desk(5);
            desk.studio->draws_apart({}, {});  // (nothing is kept where no directory is given)
        }
        expect(std::filesystem::is_empty(kept));
        {
            Desk desk(5, 1, true, kept);
            expect(desk.until([&] { return desk.studio->shown("a", "page", 2, 1, "sheet")->whole; }));
        }
        expect(!std::filesystem::is_empty(kept)) << "kept as the window closed";
        Desk again(5, 1, true, kept);
        const auto at_once = again.studio->shown("a", "page", 2, 1, "sheet");
        expect(at_once->surface && !at_once->whole && again.blue(*at_once) == 20) << "there with the first frame";
        expect(again.sheet.log->all().empty());
        expect(again.until([&] { return again.studio->shown("a", "page", 2, 1, "sheet")->whole; })) << "and drawn anew";
        expect(!again.studio->shown("b", "page", 2, 1, "sheet")->surface) << "another view's";
        for (const bool changed : {false, true}) {
            Desk other(5, 1, true, kept);
            if (changed) ++*other.sheet.version;
            expect(!other.studio->shown("a", "page", changed ? 2 : 3, 1, "sheet")->surface) << (changed ? "changed since" : "another moment");
        }
        // A file that is not what was kept is no picture.
        for (const auto& file : std::filesystem::directory_iterator(kept)) std::filesystem::resize_file(file.path(), std::filesystem::file_size(file.path()) - 4);
        Desk torn(5, 1, true, kept);
        expect(!torn.studio->shown("a", "page", 2, 1, "sheet")->surface);
    };

    test("where every frame is a function of what is asked, a picture is drawn there and is whole") = [] {
        Desk desk(1, 4, false);
        const auto shown = desk.studio->shown("a", "page", 2, 1, "sheet", true);
        expect(fatal(shown.has_value()));
        expect(shown->whole && desk.blue(*shown) == 20);
        expect(*desk.made == 0) << "no thread";
    };
}};
