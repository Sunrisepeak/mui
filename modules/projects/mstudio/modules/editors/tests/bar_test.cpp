// The bar over Meng Studio's window (the window's design §8): what shows is whole at every width and what always stays
// stays; its middle stands still whoever comes and goes; who is here, what they said and did, and how far they may go are
// a press away; a view document without a place for who may do what is not taken.
import std;
import mstudio.editors;
import omui.host.headless;
import omui.ui.base;
import meng.agent;
import meng.agent.control;
import meng.agent.cts;
import openas;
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
    mstudio::Workbench workbench{editors::first_layout({.document = {}, .subject = {}, .title = "One Dot"}), plugins};
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {1280, 480};
        options.fonts = &fonts();
        return options;
    }()};

    Desk() {
        editors::add_editors(workbench);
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

// What the bar may leave out, what it never does, in the order they stand.
constexpr std::array<std::string_view, 12> in_order{"workbench.studio", "workbench.save", "workbench.undo", "workbench.redo", "workbench.bar.start.more", "workbench.find", "workbench.people",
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

    test("the middle depends on the window's width alone: whoever comes, whatever is said, it stands where it stood") = [] {
        Desk desk;
        const omui::Rect alone = desk.bounds("workbench.find");
        expect(std::abs((alone.x + alone.right()) / 2 - 640) < 1) << alone.x << alone.right();
        for (const std::string_view actor : {"agent:ada", "agent:bo", "agent:kit", "agent:lin", "agent:mo"}) desk.comes(actor);
        desk.acts("agent:ada", agent::ActKind::set, "The light of the sun is warmer than it was before, and so is what it falls on", false);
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

    test("how far agents may go is a press; the stop is always there") = [] {
        Desk desk;
        expect(desk.press("workbench.level"));
        expect(desk.headless.save_png(pictures() / "level.png").has_value());
        expect(desk.press("workbench.level.observe"));
        desk.read();
        expect(desk.status().contains(R"("level":"observe")")) << desk.status();
        expect(desk.shows("workbench.stop"));
    };

    test("the document of the bar designed while the window is open: put in place at once; one without the stop's place is not taken") = [] {
        Desk desk;
        const std::string carried = desk.studio->bar_document.peek();
        const omui::NodeId stop = desk.node("workbench.stop");
        std::string taller = carried;
        const auto at = taller.find("\"height\":40");
        expect(fatal(at != std::string::npos)) << carried.substr(0, 300);
        taller.replace(at, 11, "\"height\":48");
        desk.studio->bar_document.set(taller);
        desk.headless.settle();
        expect(desk.bounds("workbench.bar").height == 48.0f && desk.node("workbench.stop") == stop) << desk.bounds("workbench.bar").height << "the same stop, where it stands now";
        std::string without = carried;
        const auto place = without.find("{\"slot\":\"stop\"}");
        expect(fatal(place != std::string::npos));
        without.replace(place, 15, "{\"type\":\"box\"}");
        desk.studio->bar_document.set(without);
        desk.headless.settle();
        expect(desk.shows("workbench.stop") && desk.bounds("workbench.bar").height == 48.0f) << "what stood before stays";
    };

    test("pictures of it: four widths, light and dark, both languages (looked at)") = [] {
        Desk desk;
        desk.comes("agent:ada");
        desk.comes("agent:bo", "ground/house");
        desk.comes("agent:kit");
        desk.acts("agent:kit", agent::ActKind::say, "Shall the music start earlier?");
        desk.acts("agent:ada", agent::ActKind::set, "The light of the sun is warmer", false);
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
