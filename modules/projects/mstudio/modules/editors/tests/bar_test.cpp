// The bar over Meng Studio's window (the window's design §8, D-489): what shows is whole at every width and what always
// stays stays; its middle stands still whoever comes and goes; who is here, what they said and did, and how far they may
// go are a press away; a plugin's stands in its place, read again as it is written, and one that does not read is not
// taken; Mui is over every bar, looks where the pointer is, and has on her card what no bar takes away.
import std;
import mstudio.editors;
import omui.host.headless;
import omui.ui.base;
import meng.agent;
import meng.agent.control;
import meng.agent.cts;
import mcpplibs.os;
import openas;
import mlibs.hash;
import mlibs.i18n;
import mlibs.testing;
import mlibs.text.harfbuzz;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

const std::filesystem::path& pictures() {
    static const std::filesystem::path directory = mlibs::testing::scratch_dir("mstudio-bar");
    return directory;
}

struct Desk {
    mstudio::PluginHost plugins;
    agent::cts::Poster poster;
    std::string jobs = "[]";  // what the program tells is under way
    mstudio::Workbench workbench{editors::first_layout({.document = {}, .subject = {}, .title = "One Dot"}), plugins};
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {1280, 480};
        options.fonts = &fonts();
        return options;
    }()};

    // `bars`: a directory with a plugin that has a bar (`ribbon`, as `mstudio plugin new --face bar` writes one).
    explicit Desk(const std::filesystem::path& bars = {}) {
        if (!bars.empty()) {
            expect(plugins.discover(bars).empty());
            expect(plugins.enable("ribbon").has_value());
        }
        // As `mstudio open` has it: the person at the window may do everything here.
        auto access = std::make_shared<omui::AgentAccess>();
        access->set_policy({.mode = omui::AgentMode::development, .source = "bar-test"});
        headless.runtime().set_agent_access(std::move(access));
        editors::add_editors(workbench);
        workbench.status_tells("branch", [] { return std::string("\"main\""); });
        workbench.status_tells("jobs", [this] { return jobs; });
        studio = std::make_unique<editors::Studio>(workbench, std::vector<agent::Subject*>{&poster});
        editors::attach(*studio, headless.runtime());
        headless.mount("main", editors::window(*studio));
        read();
    }
    ~Desk() { editors::detach(*studio, headless.runtime()); }

    omui::Runtime& runtime() { return headless.runtime(); }
    omui::NodeId node(std::string_view id) { return headless.find(id); }
    omui::Rect bounds(std::string_view id) { return headless.bounds(id); }
    // In the window as it is now: not left out, by itself or with what holds it.
    bool shows(std::string_view id) {
        const auto found = headless.tree().node(runtime().path(node(id)));
        return found && !found->states.has(omui::State::hidden) && bounds(id).width > 0;
    }
    bool press(std::string_view id) { return headless.click(id) && headless.settle() > 0; }
    void wide(float width) {
        runtime().resize({width, 480}, 1);
        headless.step();
    }
    // The bar's reading of the workbench, which the window takes twice a second.
    void read() {
        headless.advance(omui::seconds(0.6));
        headless.settle();
    }
    // An agent of the window's: here, at a place, and what it says or does there on record.
    void comes(std::string_view actor, std::string_view at = "sky/sun") {
        const double now = runtime().now().count();
        runtime().kernel_books().presence->come(actor, now);
        runtime().kernel_books().presence->point(actor, agent::Pointed{.target = {"poster", std::string(at)}, .place = {}, .time = {}, .doing = {}}, now);
    }
    void acts(std::string_view actor, agent::ActKind kind, std::string words, bool over = true) {
        agent::Acts& book = *runtime().kernel_books().acts;
        const double now = runtime().now().count();
        agent::Act one;
        one.actor = std::string(actor), one.kind = kind, one.operation = kind == agent::ActKind::say ? "poster.intend" : "poster.set";
        one.targets = {{"poster", "sky/sun"}}, one.intent = words, one.at = now;
        if (kind == agent::ActKind::say) one.text = words;
        one.number = book.begin(one);
        if (!over) return;
        one.ended = now, one.batch = 1;
        book.end(one);
    }
    std::string status() { return studio->ask(R"({"op":"workbench.status"})").data; }
};

// A plugin with a bar, in a directory of its own; the setting that puts it over the window.
std::filesystem::path ribbon(std::string_view where) {
    const auto directory = mlibs::testing::scratch_dir(std::format("mstudio-bar-{}", where)) / "ribbon";
    const auto written = mstudio::write_plugin(directory, {.name = "ribbon", .role = mstudio::Role::view, .face = mstudio::Face::bar});
    expect(fatal(written.has_value())) << (written ? "" : written.error());
    return directory;
}
constexpr std::string_view put_ribbon = R"({"op":"workbench.settings.set","name":"window.bar","value":"ribbon"})", put_usual = R"({"op":"workbench.settings.set","name":"window.bar","value":""})";

// What the bar may leave out, what it never does, in the order they stand.
constexpr std::array<std::string_view, 13> in_order{"workbench.studio", "workbench.save", "workbench.branch", "workbench.undo", "workbench.redo", "workbench.bar.start.more", "workbench.find", "workbench.people",
                                                    "workbench.level", "workbench.stop", "workbench.plugins", "workbench.frames", "workbench.bar.end.more"};

}  // namespace

static UTest cases{"mstudio.bar", [] {
    test("a window made narrower, a point at a time: in each frame what shows is whole and in its place, and what always stays is there") = [] {
        Desk desk;
        for (const std::string_view actor : {"agent:ada", "agent:bo", "agent:kit", "agent:lin", "agent:mo"}) desk.comes(actor);
        desk.read();
        std::set<std::string> kinds;
        for (float width = 1400; width >= 560; width -= 1) {
            desk.wide(width);
            const omui::Rect bar = desk.bounds("workbench.bar");
            float end = 0;
            std::string shown;
            for (const std::string_view id : in_order) {
                if (!desk.shows(id)) continue;
                const omui::Rect at = desk.bounds(id);
                expect(at.x >= end - 0.02f && at.right() <= bar.right() + 0.02f && at.y >= bar.y - 0.01f && at.bottom() <= bar.bottom() + 0.01f) << std::format("{} at {} wide: {:.1f} to {:.1f}, after {:.1f}", id, width, at.x, at.right(), end);
                end = at.right();
                shown += std::string(id.substr(id.rfind('.') + 1)) + " ";
            }
            kinds.insert(shown);
            for (const std::string_view id : {"workbench.save", "workbench.find", "workbench.people", "workbench.stop"}) expect(desk.shows(id)) << id << "at" << width;
        }
        expect(kinds.size() >= 3u) << "something left, one at a time";
    };

    test("no value that changes moves what stands beside it: a window moving or at rest, its rate of one digit or three, a project saved or not") = [] {
        Desk desk;
        constexpr std::array<std::string_view, 9> standing{"workbench.studio", "workbench.save", "workbench.branch", "workbench.undo", "workbench.redo", "workbench.level", "workbench.stop", "workbench.plugins", "workbench.frames"};
        std::vector<omui::Rect> stood;
        for (const std::string_view id : standing) stood.push_back(desk.bounds(id));
        const auto same = [&](std::string_view when) {
            for (std::size_t each = 0; each < standing.size(); ++each) expect(desk.bounds(standing[each]) == stood[each]) << standing[each] << when;
        };
        const auto says = [&](std::string_view frames, std::string_view unsaved) {
            auto status = omui::parse_json(std::format(R"({{"project":{{"name":"One Dot","unsaved":0}},"activity":null,"people":[],"waiting":0,"review":null,"level":"edit","plugins":{{"active":1,"failed":0,"all":[]}},"window":{{"frames":{}}},"branch":"main","jobs":[]}})", frames));
            expect(fatal(status.has_value()));
            desk.studio->status.set(std::move(*status));
            desk.studio->unsaved.set(unsaved.empty() ? std::optional<mstudio::Unsaved>() : std::optional(mstudio::Unsaved{.files = 1, .why = std::string(unsaved)}));
            (void)desk.headless.step();
        };
        says(R"({"moving":false})", "");
        same("at rest");
        for (const int rate : {9, 47, 60, 111, 120, 88}) {
            says(std::format(R"({{"moving":true,"rate":{},"low":{},"display":120,"work_ms":1.2,"missed":{},"line":"M0 20L100 20"}})", rate, rate, rate % 3), rate % 2 ? "the disk is full" : "");
            same(std::format("at {} a second", rate));
            expect(desk.headless.text("workbench.frames.rate") == std::format("{}", rate));
        }
    };

    test("a review left with marks is told by their number, not by how many are done, until it is handed over") = [] {
        Desk desk;
        expect(!desk.runtime().valid(desk.node("workbench.review.count")));
        for (const std::string_view request : {R"({"op":"review.begin"})", R"({"op":"annotate","subject":"poster","at":"sky/sun","text":"warmer","asks":"change"})", R"({"op":"review.leave"})"}) {
            const auto reply = desk.studio->ask(request);
            expect(reply.kind != agent::Reply::Kind::error) << request << reply.text;
        }
        desk.read();
        expect(fatal(desk.runtime().valid(desk.node("workbench.review.count")))) << desk.status();
        expect(desk.headless.text("workbench.review.count") == "1") << desk.headless.text("workbench.review.count");
        for (const std::string_view request : {R"({"op":"review.begin"})", R"({"op":"review.submit","words":""})"}) (void)desk.studio->ask(request);
        desk.read();
        expect(desk.headless.text("workbench.review.count") == "0/1") << desk.headless.text("workbench.review.count");
    };

    test("the middle depends on the window's width alone: whoever comes, whatever is said, it stands where it stood") = [] {
        Desk desk;
        const omui::Rect alone = desk.bounds("workbench.find");
        expect(std::abs((alone.x + alone.right()) / 2 - 640) < 1) << alone.x << alone.right();
        for (const std::string_view actor : {"agent:ada", "agent:bo", "agent:kit", "agent:lin", "agent:mo"}) desk.comes(actor);
        desk.acts("agent:ada", agent::ActKind::set, "The light of the sun is warmer than it was before, and so is what it falls on, in the evening as in the morning");
        desk.read();
        const omui::Rect busy = desk.bounds("workbench.find");
        expect(busy.x == alone.x && busy.width == alone.width) << busy.x << busy.width;
        expect(desk.headless.text("workbench.now").starts_with("ada: The light")) << desk.headless.text("workbench.now");
        expect(desk.headless.text("workbench.people.more") == "+2") << desk.headless.text("workbench.people.more") << "three faces, the rest a number";
    };

    test("who is here, what they said and what they did, on one card; opened, what was said is read, and those who said it know") = [] {
        Desk desk;
        desk.comes("agent:ada");
        desk.comes("agent:bo", "ground/house");
        desk.acts("agent:ada", agent::ActKind::say, "I go on with the light");
        desk.acts("agent:bo", agent::ActKind::set, "The house is a little smaller");
        desk.read();
        expect(desk.status().contains(R"("unread":1)")) << desk.status();
        expect(desk.press("workbench.people"));
        expect(desk.shows("people.agent_ada") && desk.shows("people.agent_bo"));
        expect(desk.headless.save_png(pictures() / "people.png").has_value());
        expect(desk.press("people.agent_bo") && desk.studio->following.peek() == "agent:bo") << "a press follows them";
        const auto show = [&](std::string_view which) {
            expect(desk.runtime().perform(desk.node("workbench.people.shows"), "set_value", omui::Value{}.set("value", std::string(which))));
            desk.headless.settle();
        };
        const auto lists = [&](std::string_view words) {
            for (const auto& [id, node] : [&] {
                     std::vector<std::pair<std::string, omui::NodeId>> out;
                     for (int number = 1; number <= 8; ++number) out.emplace_back(std::format("workbench.people.act.{}", number), desk.node(std::format("workbench.people.act.{}", number)));
                     return out;
                 }())
                if (desk.runtime().valid(node) && desk.headless.tree().node(desk.runtime().path(node))->name.contains(words)) return true;
            return false;
        };
        show("done");
        expect(lists("The house is a little smaller") && !lists("I go on with the light"));
        expect(desk.status().contains(R"("unread":1)")) << "not read yet";
        show("said");
        expect(lists("I go on with the light") && !lists("The house"));
        expect(!desk.status().contains(R"("unread":1)")) << desk.status();
    };

    test("what is under way in other processes is there while something is, how long each has run on its card") = [] {
        Desk desk;
        expect(!desk.shows("workbench.jobs") && desk.shows("workbench.branch"));
        desk.jobs = R"([{"name":"out/teaser.webm","state":"done","seconds":41},{"name":"out/film.webm","state":"running","seconds":12}])";
        desk.read();
        expect(desk.shows("workbench.jobs") && desk.headless.text("workbench.jobs.count") == "1") << desk.headless.text("workbench.jobs.count");
        expect(desk.press("workbench.jobs"));
        expect(desk.headless.save_png(pictures() / "jobs.png").has_value());
        desk.jobs = "[]";
        desk.read();
        expect(!desk.shows("workbench.jobs"));
    };

    test("how far agents may go is a press; the stop is always there") = [] {
        Desk desk;
        expect(desk.press("workbench.level"));
        expect(desk.headless.save_png(pictures() / "level.png").has_value());
        expect(desk.press("workbench.level.observe"));
        desk.read();
        expect(desk.status().contains(R"("level":"observe")")) << desk.status();
        expect(desk.shows("workbench.stop"));
    };

    test("a plugin's bar in the usual one's place, and back: it shows what it is given, what its items do is done, Mui stays") = [] {
        const auto directory = ribbon("place");
        Desk desk(directory.parent_path());
        const omui::NodeId she = desk.node("workbench.mui");
        const omui::Rect at = desk.bounds("workbench.mui");
        expect(desk.shows("workbench.find") && !desk.runtime().valid(desk.node("ribbon.now")));
        expect(desk.studio->ask(put_ribbon).done);
        desk.read();
        expect(desk.shows("ribbon.now") && !desk.runtime().valid(desk.node("workbench.find")) && desk.shows("workbench.stop")) << "its own middle, the program's stop where it places it";
        expect(desk.node("workbench.mui") == she && desk.bounds("workbench.mui") == at && desk.bounds("ribbon.project").x >= at.right()) << "she stands where she stood, and it keeps clear of her";
        expect(desk.press("ribbon.now") && desk.studio->finding.peek()) << "its middle opens the palette";
        expect(desk.headless.save_png(pictures() / "palette.png").has_value());
        desk.studio->finding.set(false);
        desk.headless.settle();
        expect(desk.headless.save_png(pictures() / "ribbon.png").has_value());
        expect(desk.studio->ask(put_usual).done);
        desk.read();
        expect(desk.shows("workbench.find") && !desk.runtime().valid(desk.node("ribbon.now")));
        const auto unknown = desk.studio->ask(R"({"op":"workbench.settings.set","name":"window.bar","value":"nobody"})");
        expect(!unknown.done && unknown.text.contains("`ribbon`")) << unknown.text;
    };

    test("a plugin's bar written while it is over the window: in place at once, what it keeps keeping its node; one that does not read is not taken, and why is said") = [] {
        const auto directory = ribbon("written");
        Desk desk(directory.parent_path());
        expect(desk.studio->ask(put_ribbon).done);
        desk.read();
        const auto view = directory / "ui" / "ribbon.view.xdef.ts";
        const std::string first = mcpplibs::os::fs::read(view).value_or("");
        const auto write = [&](std::string_view from, std::string_view to) {
            std::string text = first;
            const auto place = text.find(from);
            expect(fatal(place != std::string::npos)) << from;
            text.replace(place, from.size(), to);
            expect(mcpplibs::os::fs::write_atomic(view, text).has_value());
            (void)desk.plugins.reload("ribbon");
            desk.read();
        };
        const omui::NodeId now = desk.node("ribbon.now");
        write("max_width: 420", "max_width: 300");
        expect(desk.bounds("ribbon.now").width == 300.0f && desk.node("ribbon.now") == now) << desk.bounds("ribbon.now").width;
        write("({ type: \"more\", id: at(id)", "({ type: \"mor\", id: at(id)");
        expect(desk.shows("ribbon.now") && desk.bounds("ribbon.now").width == 300.0f) << "what stood before stays";
        expect(desk.studio->bar_wrong.peek().contains("mor")) << desk.studio->bar_wrong.peek();
        write("max_width: 420", "max_width: 420");
        expect(desk.bounds("ribbon.now").width > 300.0f && desk.studio->bar_wrong.peek().empty());
    };

    test("what no bar takes away is on Mui's card: how far agents go, their stop, what waits, which bar is there") = [] {
        const auto directory = ribbon("card");
        Desk desk(directory.parent_path());
        expect(desk.studio->ask(put_ribbon).done);
        desk.read();
        expect(desk.press("workbench.studio"));
        for (const std::string_view id : {"workbench.studio.find", "workbench.studio.level", "workbench.studio.stop", "workbench.studio.bar.own", "workbench.studio.bar.ribbon", "workbench.studio.look"}) expect(desk.shows(id)) << id;
        expect(desk.headless.save_png(pictures() / "mui-card.png").has_value());
        expect(desk.press("workbench.studio.bar.own"));
        desk.read();
        expect(desk.shows("workbench.find")) << "the usual one is back";
    };

    test("Mui looks where the pointer is, and is drawn again only as she looks another way; a minute without anyone and she sleeps") = [] {
        Desk desk;
        const omui::Rect at = desk.bounds("workbench.mui");
        // Her pixels, as one number.
        const auto seen = [&] {
            desk.headless.settle();
            const auto pixels = desk.headless.pixels();
            mlibs::hash::Fnv1a hash;
            for (int y = static_cast<int>(at.y); y < static_cast<int>(at.bottom()); ++y) hash.bytes(std::as_bytes(std::span(pixels.row(y) + static_cast<int>(at.x), static_cast<std::size_t>(at.width))));
            return hash.value();
        };
        const auto look = [&](float x, float y) {
            desk.headless.move({x, y});
            return seen();
        };
        const std::uint64_t right = look(900, at.y + at.height / 2), below = look(at.x + at.width / 2, 400), aslant = look(500, 460);
        expect(right != below && below != aslant && aslant != right) << "three ways";
        expect(look(1000, at.y + at.height / 2) == right) << "farther the same way: the same look";
        const std::uint64_t drawn = desk.runtime().frame_history().empty() ? 0 : desk.runtime().shown_frames().total;
        for (int step = 0; step < 40; ++step) desk.headless.move({900.0f + static_cast<float>(step), at.y + at.height / 2 + 3});
        desk.headless.settle();
        std::println("    frames for forty moves the same way: {}", desk.runtime().shown_frames().total - drawn);
        const std::uint64_t glad = look(at.x + at.width / 2, at.y + at.height / 2);
        expect(glad != right);
        const std::uint64_t awake = look(900, at.y + at.height / 2);
        desk.headless.advance(omui::seconds(61));
        expect(seen() != awake) << "asleep";
        expect(look(905, at.y + at.height / 2) == awake) << "the pointer moves: awake";
        expect(desk.headless.save_png(pictures() / "mui.png").has_value());
    };

    test("pictures of it: four widths, light and dark, both languages (looked at)") = [] {
        Desk desk;
        desk.comes("agent:ada");
        desk.comes("agent:bo", "ground/house");
        desk.comes("agent:kit");
        desk.acts("agent:kit", agent::ActKind::say, "Shall the music start earlier?");
        desk.acts("agent:ada", agent::ActKind::set, "The light of the sun is warmer");
        desk.read();
        for (const std::string_view look : {"light", "dark"}) {
            expect(desk.studio->ask(std::format(R"({{"op":"workbench.settings.set","name":"window.appearance","value":"{}"}})", look)).done);
            desk.studio->refresh();
            for (const float width : {640.0f, 900.0f, 1280.0f, 1920.0f}) {
                desk.wide(width);
                desk.headless.settle();
                expect(desk.headless.save_png(pictures() / std::format("bar-{}-{:.0f}.png", look, width)).has_value());
            }
        }
        omui::languages().request({*mlibs::i18n::Locale::parse("zh-Hans")});
        desk.headless.settle();
        desk.wide(1280);
        desk.headless.settle();
        expect(desk.headless.save_png(pictures() / "bar-zh.png").has_value());
    };
}};
