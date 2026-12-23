// The timeline editor over hanim's `timeline` subject, headless, as a person's hand and an agent's requests: each gesture
// on `tracks` — moved, either end dragged, stretched, cut at the playhead, taken out with and without its gap, to
// another row, two together — leaves the file as the request an agent sends leaves it, and one undo gives back its very
// bytes; a clip another holds does not move and the editor says why; an address stays when a clip goes in before it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mlibs.testing;
import openas;
import omui.host.headless;
import mstudio.editors;
import hanim.timeline.tool;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

constexpr std::string_view cut = R"({"$format": "timeline@1", "timeline": {
  "rate": 30,
  "tracks": [
    {"name": "picture", "kind": "video", "clips": [
      {"name": "title", "source": "title", "at": "0f", "length": "2s"},
      {"name": "fight", "source": "fight", "at": "3s", "length": "45f"}
    ]},
    {"name": "over", "kind": "video", "clips": []},
    {"name": "music", "kind": "audio", "clips": [{"name": "theme", "source": "theme", "at": "0s", "length": "5s"}]}
  ]
}})";

struct Said {
    std::string records, data, code;
    bool done = false;
};
Said say(agent::Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        out.records += record;
        out.records += '\n';
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto kind = parsed->root()["kind"].text().value_or("");
        if (kind == "data") out.data = parsed->root()["data"].dump();
        if (kind == "error") out.code = parsed->root()["code"].text().value_or("");
        if (kind == "result") out.done = parsed->root()["exitCode"].integer().value_or(1) == 0;
    });
    return out;
}

// The window over the timeline: one area, its editor on `cut`.
struct Window {
    std::filesystem::path project;
    hanim::timeline::tool::Timelines timelines;
    mstudio::PluginHost plugins;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    mstudio::Governance rule{.access = std::make_shared<agent::control::Access>(agent::control::policy_of(agent::control::Level::edit, {})),
                             .levels = std::make_shared<agent::control::Levels>(),
                             .approvals = std::make_shared<agent::Approvals>(),
                             .claims = std::make_shared<agent::Claims>(),
                             .facts = std::make_shared<agent::Facts>(),
                             .changes = std::make_shared<agent::Changes>(),
                             .clock = [] { return 0.0; }};
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {960, 320};
        return options;
    }()};

    static std::filesystem::path fresh(std::string_view name) {
        const auto directory = std::filesystem::temp_directory_path() / std::format("mstudio-tracks-{}", name);
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
        std::filesystem::create_directories(directory);
        (void)mcpplibs::os::fs::write_atomic(directory / "cut.timeline.xdef.json", cut);
        return directory;
    }
    explicit Window(std::string_view name) : project(fresh(name)), timelines(project) {
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "tl", .editor = "timeline", .of = "cut", .state = {}};
        layout.home = "tl";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), plugins);
        editors::add_editors(*workbench);
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&timelines});
        workbench->govern(rule);
        studio->share(rule);
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    agent::SubjectSession agent_session(std::string name) {
        return agent::SubjectSession({workbench.get(), &timelines}, {.access = rule.access, .actor = {openas::Kind::agent, std::move(name), {}}, .facts = rule.facts,
                                                                     .changes = rule.changes, .claims = rule.claims, .clock = [] { return 0.0; }, .approvals = rule.approvals,
                                                                     .levels = rule.levels});
    }
    std::string text() { return mcpplibs::os::fs::read(project / "cut.timeline.xdef.json").value_or(""); }
    std::string said(std::string_view id) { return headless.text(id); }
    omui::Rect clip(std::string_view address) {
        std::string key(address);
        std::ranges::replace(key, '/', ':');
        const omui::Rect found = headless.bounds("timeline.tl.tracks/" + key);
        expect(fatal(found.width > 0)) << address;
        return found;
    }
    // Pixels a second, from the theme's five seconds.
    float second() { return clip("cut/music/theme").width / 5; }
    void step(omui::PointerKind kind, omui::Point at, omui::Modifiers mods = {}) {
        headless.step({omui::PointerEvent{.kind = kind, .position = at, .button = omui::MouseButton::left, .buttons = kind == omui::PointerKind::up ? 0u : 1u, .mods = mods}});
    }
    void drag(omui::Point from, omui::Point to, omui::Modifiers mods = {}) {
        step(omui::PointerKind::down, from, mods);
        for (int part = 1; part <= 4; ++part) step(omui::PointerKind::move, {from.x + (to.x - from.x) * part / 4, from.y + (to.y - from.y) * part / 4}, mods);
        step(omui::PointerKind::up, to, mods);
        headless.settle();
    }
    void click(omui::Point at, omui::Modifiers mods = {}) {
        step(omui::PointerKind::down, at, mods);
        step(omui::PointerKind::up, at, mods);
        headless.settle();
    }
    void key(omui::Key key, omui::Modifiers mods = {}) {
        omui::KeyEvent e;
        e.kind = omui::KeyKind::down, e.key = key, e.mods = mods;
        headless.step({e});
        e.kind = omui::KeyKind::up;
        headless.step({e});
        headless.settle();
    }
    omui::Point middle(std::string_view address) {
        const omui::Rect r = clip(address);
        return {r.x + r.width / 2, r.y + r.height / 2};
    }
    std::size_t batches() {
        std::set<std::int64_t> out;
        for (const auto& change : rule.changes->read({.since = 0, .subject = "timeline", .at = {}, .limit = 256})) out.insert(static_cast<std::int64_t>(change.batch));
        return out.size();
    }
};

std::string edit(std::string_view rest) { return std::format(R"({{"op":"timeline.edit","file":"cut.timeline.xdef.json",{}}})", rest); }

// What the requests leave the file as, on a window of their own.
std::string by_requests(std::string_view name, const std::vector<std::string>& requests) {
    Window window(name);
    auto helper = window.agent_session("helper");
    if (requests.size() > 1) expect(say(helper, R"({"op":"begin"})").done);
    for (const std::string& request : requests) {
        const Said done = say(helper, request);
        expect(done.done) << request << done.records;
    }
    if (requests.size() > 1) expect(say(helper, R"({"op":"commit"})").done);
    return window.text();
}

// The gesture made by hand leaves the file as the requests do, in one batch that one undo takes back to the byte.
void same(Window& window, std::string_view name, const std::function<void()>& gesture, const std::vector<std::string>& requests) {
    const std::string before = window.text();
    const std::size_t made = window.batches();
    gesture();
    const std::string after = window.text();
    expect(after != before) << name << " changed nothing: " << window.said("timeline.tl.refused");
    expect(eq(after, by_requests(std::format("{}-asked", name), requests))) << name;
    expect(eq(window.batches(), made + 1)) << name << ": one gesture, one batch";
    expect(window.studio->ask(R"({"op":"undo"})").done) << name;
    window.headless.settle();
    expect(eq(window.text(), before)) << name << ": undone to the byte";
}

}  // namespace

UTest cases{"mstudio.tracks", [] {

    test("each gesture by hand is the request an agent sends, one edit and one undo to the very bytes") = [] {
        Window window("gestures");
        const float second = window.second();
        const auto right = [&](std::string_view address, float inset) {
            const omui::Rect r = window.clip(address);
            return omui::Point{r.x + r.width - inset, r.y + r.height / 2};
        };
        const auto moved = [&](omui::Point from, float seconds) { return omui::Point{from.x + seconds * second, from.y}; };
        same(window, "move", [&] { window.drag(window.middle("cut/picture/title"), moved(window.middle("cut/picture/title"), 0.5f)); },
             {edit(R"("track":"picture","clip":"title","edit":"move","at_seconds":0.5,"to_track":"cut/picture")")});
        same(window, "end", [&] { window.drag(right("cut/picture/title", 2), moved(right("cut/picture/title", 2), 0.4f)); },
             {edit(R"("track":"picture","clip":"title","edit":"trim","at_seconds":0,"length_seconds":2.4)")});
        same(window, "begin",
             [&] {
                 const omui::Rect r = window.clip("cut/picture/fight");
                 window.drag({r.x + 2, r.y + r.height / 2}, {r.x + 2 - 0.4f * second, r.y + r.height / 2});
             },
             {edit(R"("track":"picture","clip":"fight","edit":"trim","at_seconds":2.6,"end_seconds":4.5)")});
        same(window, "stretch", [&] { window.drag(right("cut/picture/title", 2), moved(right("cut/picture/title", 2), 0.6f), omui::Modifier::alt); },
             {edit(R"("track":"picture","clip":"title","edit":"stretch","length_seconds":2.6)")});
        same(window, "row",
             [&] {
                 const omui::Point from = window.middle("cut/picture/title");
                 window.drag(from, {from.x, from.y + 46});
             },
             {edit(R"("track":"picture","clip":"title","edit":"move","at_seconds":0,"to_track":"cut/over")")});
        // The playhead put by the ruler, then S on the chosen clip.
        const omui::Rect tracks = window.headless.bounds("timeline.tl.tracks");
        expect(fatal(tracks.width > 0));
        window.click({tracks.x + 112 + 1 * second, tracks.y + 10});
        window.click(window.middle("cut/picture/title"));
        expect(window.studio->selection.peek() == std::vector<std::string>{"cut/picture/title"});
        same(window, "split", [&] { window.key(omui::Key::s); }, {edit(R"("track":"picture","clip":"title","edit":"split","at_seconds":1)")});
        window.click(window.middle("cut/picture/fight"));
        same(window, "remove", [&] { window.key(omui::Key::delete_); }, {edit(R"("track":"picture","clip":"fight","edit":"remove")")});
        window.click(window.middle("cut/picture/title"));
        same(window, "close", [&] { window.key(omui::Key::delete_, omui::Modifier::shift); }, {edit(R"("track":"picture","clip":"title","edit":"ripple-remove")")});
        // Two chosen and moved together: the one in front first.
        window.click(window.middle("cut/picture/title"));
        window.click(window.middle("cut/picture/fight"), omui::Modifier::shift);
        same(window, "two", [&] { window.drag(window.middle("cut/picture/title"), moved(window.middle("cut/picture/title"), 0.3f)); },
             {edit(R"("track":"picture","clip":"fight","edit":"move","at_seconds":3.3,"to_track":"cut/picture")"),
              edit(R"("track":"picture","clip":"title","edit":"move","at_seconds":0.3,"to_track":"cut/picture")")});
    };

    test("two agents hold two stretches of one track, each refused in the other's; a person's hand takes one over, and what cannot be made is said") = [] {
        Window window("held");
        auto one = window.agent_session("one"), two = window.agent_session("two");
        expect(say(one, R"({"op":"claim","subject":"timeline","at":"cut/picture","subtree":true,"span":[0,2],"intent":"the opening"})").done);
        expect(say(two, R"({"op":"claim","subject":"timeline","at":"cut/picture","subtree":true,"span":[2.8,5],"intent":"the fight"})").done);
        expect(say(two, edit(R"("track":"picture","clip":"fight","edit":"move","at_seconds":3.2)")).done);
        expect(say(one, edit(R"("track":"picture","clip":"fight","edit":"move","at_seconds":3.4)")).code == "refused") << "the other's stretch";
        expect(say(one, edit(R"("track":"picture","clip":"title","edit":"trim","at_seconds":0,"length_seconds":1.9)")).done) << "its own";
        window.studio->refresh();
        window.headless.settle();
        expect(window.headless.save_png(mlibs::testing::scratch_dir("mstudio-tracks") / "held.png").has_value());
        // A person's write takes an agent's claim over.
        const std::string before = window.text();
        const omui::Point title = window.middle("cut/picture/title");
        window.drag(title, {title.x + 0.3f * window.second(), title.y});
        expect(window.text() != before) << window.said("timeline.tl.refused");
        // Onto the fight: clips on a track do not overlap. Nothing written, and the editor says why.
        const std::string moved = window.text();
        const omui::Point again = window.middle("cut/picture/title");
        window.drag(again, {again.x + 2 * window.second(), again.y});
        expect(eq(window.text(), moved)) << "nothing written";
        expect(window.said("timeline.tl.refused").contains("overlap")) << window.said("timeline.tl.refused");
    };

    test("an address is a name: a clip put in before another leaves it chosen and drawn") = [] {
        Window window("names");
        auto helper = window.agent_session("helper");
        window.click(window.middle("cut/picture/fight"));
        expect(say(helper, edit(R"("track":"picture","edit":"add","source":"card","name":"card","at_seconds":2.2,"length_seconds":0.5)")).done);
        window.studio->refresh();
        window.headless.settle();
        expect(window.studio->selection.peek() == std::vector<std::string>{"cut/picture/fight"});
        const omui::Rect fight = window.clip("cut/picture/fight"), card = window.clip("cut/picture/card");
        expect(card.x < fight.x) << card.x << " " << fight.x;
    };

    test("pictures: the editor in light and dark, at two zooms, with others on it") = [] {
        const auto out = mlibs::testing::scratch_dir("mstudio-tracks-pictures");
        for (const bool dark : {false, true}) {
            Window window(dark ? "dark" : "light");
            if (dark) window.headless.runtime().set_theme(omui::Theme::dark_theme());
            auto ada = window.agent_session("ada");
            expect(say(ada, R"({"op":"claim","subject":"timeline","at":"cut/music/theme","intent":"mixing"})").done);
            expect(say(ada, R"({"op":"select","subject":"timeline","at":["cut/picture/fight"]})").done);
            window.click(window.middle("cut/picture/title"));
            window.studio->refresh();
            window.headless.settle();
            const std::string_view look = dark ? "dark" : "light";
            expect(window.headless.save_png(out / std::format("editor-{}.png", look)).has_value());
            // Farther: Ctrl+wheel out over the rows.
            omui::WheelEvent wheel;
            const omui::Point at = window.middle("cut/picture/title");
            wheel.position = at, wheel.delta = {0, -600}, wheel.mods = omui::Modifier::ctrl;
            window.headless.step({wheel});
            window.headless.settle();
            expect(window.headless.save_png(out / std::format("editor-{}-far.png", look)).has_value());
        }
    };
}};
