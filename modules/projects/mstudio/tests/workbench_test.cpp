// The workbench headless (the plan's S4): every change of its catalog takes effect and its `undo`, sent as it is,
// gives the layout back byte for byte; areas opened as tabs and splits, moved, switched and closed; cards placed,
// expanded into areas and areas collapsed into cards; a participant's selection their own; plugins and their
// settings through the catalog; an editor no plugin contributes refused; and the agent contract's suite on it.
import std;
import mstudio;
import meng.agent.cts;
import meng.agent.control;
import openas;
import mlibs.json;
import mcpplibs.mtest;
import mlibs.quote;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

const std::filesystem::path data = std::filesystem::path(__FILE__).parent_path() / "data";

struct Desk {
    mstudio::PluginHost plugins;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<agent::SubjectSession> session;
    explicit Desk(openas::Actor actor = {openas::Kind::person, "ana", {}}) {
        (void)plugins.discover(data / "plugins");
        workbench = std::make_unique<mstudio::Workbench>(*mstudio::load_layout(data / "studio.workbench.xdef.ts"), plugins);
        for (const std::string_view editor : {"outline", "properties", "preview", "source", "timeline", "operations"})
            workbench->add_editor({.id = std::string(editor), .opens = {"design"}, .plugin = {}, .follows = editor == "properties"});
        session = std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{workbench.get()},
                                                          agent::SessionOptions{.actor = actor, .presence = workbench->governance().presence});
    }
    // What a request answered: its data (JSON), or its error's text.
    struct Reply {
        std::string data, error;
        bool done = false;
    };
    Reply ask(std::string_view line) {
        Reply out;
        session->request(line, [&](std::string_view record) {
            auto parsed = mlibs::json::Document::parse(record, "record");
            if (!parsed) return;
            const auto kind = parsed->root()["kind"].text().value_or("");
            if (kind == "data") out.data = parsed->root()["data"].dump();
            if (kind == "error") out.error = parsed->root()["text"].text().value_or("");
            if (kind == "result") out.done = parsed->root()["exitCode"].integer() == 0;
        });
        return out;
    }
    std::string layout() { return mstudio::write_layout(workbench->layout()); }
    // The change, then its undo: the layout before, byte for byte.
    bool takes_back(std::string_view change, std::string* said = nullptr) {
        const std::string before = layout();
        const Reply changed = ask(change);
        if (said) *said = changed.done ? changed.data : changed.error;
        if (!changed.done || layout() == before) return false;
        auto parsed = mlibs::json::Document::parse(changed.data, "answer");
        if (!parsed) return false;
        return ask(parsed->root()["undo"].dump()).done && layout() == before;
    }
};

std::vector<std::string> ids(const mstudio::Layout& layout) {
    std::vector<std::string> out;
    for (const mstudio::Area* area : mstudio::areas_of(layout)) out.push_back(area->id);
    return out;
}

}  // namespace

static UTest cases{"mstudio.workbench", [] {
    meng::agent::cts::Probe probe{.make = [] {
                                      static std::vector<std::unique_ptr<Desk>> kept;
                                      kept.push_back(std::make_unique<Desk>());
                                      struct Borrowed final : agent::Subject {
                                          mstudio::Workbench& held;
                                          explicit Borrowed(mstudio::Workbench& workbench) : held(workbench) {}
                                          std::string_view name() const noexcept override { return held.name(); }
                                          std::string_view interface_name() const noexcept override { return held.interface_name(); }
                                          agent::Capabilities capabilities() const noexcept override { return held.capabilities(); }
                                          std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return held.operations(); }
                                          meng::agent::control::Guide guide() const noexcept override { return held.guide(); }
                                          std::string_view listing() const noexcept override { return held.listing(); }
                                          std::uint64_t state_hash() const override { return held.state_hash(); }
                                          void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override { held.operate(operation, request, answer); }
                                      };
                                      return std::make_unique<Borrowed>(*kept.back()->workbench);
                                  },
                                  .read = R"({"op":"workbench.layout.get"})",
                                  .change = R"({"op":"workbench.canvas.view","zoom":2})"};
    meng::agent::cts::declare(probe, {.subject = "mstudio.workbench"});

    "an area says the subject of what it shows, kept with it wherever it goes; another thing shown without one says none"_test = [] {
        Desk bench;
        const auto subject = [&](std::string_view id) {
            mstudio::Layout now = bench.workbench->layout();
            const mstudio::Area* const area = mstudio::find_area(now, id);
            return area ? area->subject : std::string("(no area)");
        };
        expect(bench.ask(R"({"op":"workbench.area.open","editor":"timeline","of":"film","subject":"timeline","beside":"preview","side":"bottom","id":"cut"})").done && subject("cut") == "timeline");
        const auto again = mstudio::read_layout(bench.layout(), "written");
        expect(fatal(again.has_value()));
        expect(mstudio::write_layout(*again) == bench.layout() && bench.layout().contains(R"("of":"film","subject":"timeline")")) << bench.layout();
        expect(bench.ask(R"({"op":"workbench.canvas.collapse","area":"cut"})").done && bench.workbench->layout().canvas.cards.back().subject == "timeline");
        expect(bench.ask(R"({"op":"workbench.canvas.expand","card":"cut"})").done && subject("cut") == "timeline");
        expect(bench.ask(R"({"op":"workbench.area.switch","area":"cut","editor":"preview"})").done && subject("cut") == "timeline") << "the same shown by another editor";
        expect(bench.ask(R"({"op":"workbench.area.switch","area":"cut","editor":"preview","of":"bounce"})").done && subject("cut").empty()) << "another thing: the first subject that has it";
        // An editor that shows what is chosen takes over no place from the one before it; told one, it keeps to it.
        const auto place = [&] {
            mstudio::Layout now = bench.workbench->layout();
            return mstudio::find_area(now, "cut")->of;
        };
        expect(place() == "bounce" && bench.ask(R"({"op":"workbench.area.switch","area":"cut","editor":"properties"})").done && place().empty()) << place();
        expect(bench.ask(R"({"op":"workbench.area.switch","area":"cut","editor":"properties","of":"bounce/objects/ball"})").done && place() == "bounce/objects/ball");
        // What is selected says where: the subject of the one chosen last.
        expect(bench.ask(R"({"op":"select","subject":"workbench","at":["areas/cut"]})").done && bench.workbench->selected_in("person:ana") == "workbench") << bench.workbench->selected_in("person:ana");
    };

    "every change taken back by its undo, the layout byte for byte as it was"_test = [] {
        Desk bench;
        std::string said;
        for (const std::string_view change : {
                 R"({"op":"workbench.area.open","editor":"timeline","beside":"preview","side":"bottom"})",
                 R"({"op":"workbench.area.open","editor":"operations","beside":"source","side":"tab"})",
                 R"({"op":"workbench.area.open","editor":"properties","beside":"outline","side":"left","id":"more"})",
                 R"({"op":"workbench.area.close","area":"source"})",
                 R"({"op":"workbench.area.switch","area":"preview","editor":"timeline"})",
                 R"({"op":"workbench.area.move","area":"properties","beside":"outline","side":"bottom"})",
                 R"({"op":"workbench.area.state","area":"preview","state":{"time":0.5}})",
                 R"({"op":"workbench.area.resize","area":"outline","share":0.4})",
                 R"({"op":"workbench.area.maximize","area":"preview"})",
                 R"({"op":"workbench.canvas.place","editor":"preview","of":"bounce","x":10,"y":20})",
                 R"({"op":"workbench.canvas.move","card":"bounce-card","x":600})",
                 R"({"op":"workbench.canvas.remove","card":"bounce-card"})",
                 R"({"op":"workbench.canvas.arrange"})",
                 R"({"op":"workbench.canvas.expand","card":"bounce-card","beside":"outline","side":"right"})",
                 R"({"op":"workbench.canvas.collapse","area":"properties","x":0,"y":400})",
                 R"({"op":"workbench.layout.reset"})",
             }) {
            if (change.contains("layout.reset")) (void)bench.ask(R"({"op":"workbench.area.close","area":"outline"})");
            expect(bench.takes_back(change, &said)) << change << " → " << said;
        }
    };

    "how an area is looked at is no change of the design: a moment, a tab brought forward, an area over its window, the canvas's view are in no book and no undo"_test = [] {
        Desk bench;
        std::vector<std::string> recorded;
        const auto acts = bench.workbench->governance().acts;
        const auto heard = acts->on_act([&](const agent::Act& act) {
            if (act.kind != agent::ActKind::look) recorded.push_back(act.operation);
        });
        agent::SubjectSession session({bench.workbench.get()}, {.actor = {openas::Kind::person, "ana", {}}, .presence = bench.workbench->governance().presence, .acts = acts});
        const auto ask = [&](std::string_view line) {
            std::string said;
            session.request(line, [&](std::string_view record) { said += record; });
            return said;
        };
        expect(ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right","id":"more"})").contains(R"("exitCode":0)"));
        const std::array<std::string_view, 6> looks{R"({"op":"workbench.area.switch","area":"preview","editor":"preview","of":"another"})",
                                                     R"({"op":"workbench.area.state","area":"preview","state":{"time":0.5}})",
                                                     R"({"op":"workbench.area.state","area":"outline","state":{"expanded":["sky"]}})",
                                                     R"({"op":"workbench.area.show","area":"source"})",
                                                     R"({"op":"workbench.area.maximize","area":"preview"})",
                                                     R"({"op":"workbench.canvas.view","zoom":2})"};
        for (const std::string_view look : looks) {
            const std::string said = ask(look);
            expect(said.contains(R"("exitCode":0)") && said.contains(R"("undo":)")) << look << " → " << said;
        }
        for (const std::string_view operation : {"workbench.area.switch", "workbench.area.state", "workbench.area.show", "workbench.area.maximize", "workbench.canvas.view"})
            expect(std::ranges::contains(recorded, operation)) << operation << ": the record of work has it";
        const std::string changes = ask(R"({"op":"changes","since":0})");
        expect(changes.contains("areas/more") && !changes.contains("areas/outline") && !changes.contains("areas/source") && !changes.contains("canvas")) << changes;
        // What is taken back is the last change of the layout's structure, the looks as they are.
        const std::string undone = ask(R"({"op":"undo"})");
        expect(undone.contains(R"("exitCode":0)")) << undone;
        mstudio::Layout now = bench.workbench->layout();
        expect(!mstudio::find_area(now, "more")) << bench.layout();
        expect(mstudio::find_area(now, "preview")->state == R"({"time":0.5})" && mstudio::find_area(now, "preview")->of == "another" && now.canvas.zoom == 2) << bench.layout();
    };

    "two participants' areas do not block one another: each takes back its own areas, the others left as they are"_test = [] {
        Desk bench;
        const auto changes = std::make_shared<agent::Changes>();
        const auto session_of = [&](openas::Actor actor) {
            return std::make_unique<agent::SubjectSession>(std::vector<agent::Subject*>{bench.workbench.get()},
                                                           agent::SessionOptions{.actor = actor, .changes = changes, .presence = bench.workbench->governance().presence});
        };
        const auto ana = session_of({openas::Kind::person, "ana", {}}), helper = session_of({openas::Kind::agent, "helper", {}});
        const auto ask = [&](const std::unique_ptr<agent::SubjectSession>& session, std::string_view line) {
            std::string said;
            session->request(line, [&](std::string_view record) { said += record; });
            return said;
        };
        const auto done = [&](const std::unique_ptr<agent::SubjectSession>& session, std::string_view line) {
            const std::string said = ask(session, line);
            expect(said.contains(R"("exitCode":0)")) << line << " → " << said;
        };
        const auto has = [&](std::string_view id) {
            mstudio::Layout now = bench.workbench->layout();
            return mstudio::find_area(now, id) != nullptr;
        };
        const std::string begun = bench.layout();
        // Opened by each, apart: each takes back its own.
        done(ana, R"({"op":"workbench.area.open","editor":"timeline","beside":"preview","side":"bottom","id":"mine"})");
        done(helper, R"({"op":"workbench.area.open","editor":"properties","beside":"outline","side":"right","id":"theirs"})");
        done(ana, R"({"op":"undo"})");
        expect(!has("mine") && has("theirs")) << bench.layout();
        done(helper, R"({"op":"undo"})");
        expect(bench.layout() == begun) << bench.layout();
        // One closed by a person is back where it was; what another opened meanwhile stays.
        done(ana, R"({"op":"workbench.area.close","area":"outline"})");
        done(helper, R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"bottom","id":"theirs"})");
        done(ana, R"({"op":"undo"})");
        expect(has("outline") && has("theirs")) << bench.layout();
        const auto& root = bench.workbench->layout().windows[0].root;
        expect(root.children.size() >= 2 && root.children[0].area.id == "outline") << "at the left, as it was: " << bench.layout();
        done(helper, R"({"op":"undo"})");
        expect(bench.layout() == begun) << bench.layout();
        // A divider moved and another's area switched: the divider goes back, the switch stays.
        done(ana, R"({"op":"workbench.area.resize","area":"outline","share":0.4})");
        done(helper, R"({"op":"workbench.area.switch","area":"preview","editor":"timeline"})");
        done(ana, R"({"op":"undo"})");
        mstudio::Layout now = bench.workbench->layout();
        expect(mstudio::find_area(now, "preview")->editor == "timeline" && now.windows[0].root.sizes == mstudio::read_layout(begun, "begun")->windows[0].root.sizes) << bench.layout();
        done(helper, R"({"op":"undo"})");
        expect(bench.layout() == begun) << bench.layout();
        // The same area changed by another since: said, not written over.
        done(ana, R"({"op":"workbench.area.switch","area":"preview","editor":"timeline"})");
        done(helper, R"({"op":"workbench.area.switch","area":"preview","editor":"operations"})");
        const std::string refused = ask(ana, R"({"op":"undo"})");
        expect(refused.contains("changed since by agent:helper")) << refused;
    };

    "areas: a tab group made and unmade, a split in a split of the same direction, the last area kept"_test = [] {
        Desk bench;
        expect(bench.ask(R"({"op":"workbench.area.open","editor":"timeline","beside":"outline","side":"tab"})").done);
        const auto& root = bench.workbench->layout().windows[0].root;
        expect(root.children[0].kind == mstudio::LayoutNode::Kind::tabs && root.children[0].active == 1);
        expect(bench.ask(R"({"op":"workbench.area.close","area":"timeline"})").done && root.children[0].kind == mstudio::LayoutNode::Kind::area);
        const std::vector<double> before = root.sizes;
        expect(bench.ask(R"({"op":"workbench.area.open","editor":"timeline","beside":"properties","side":"right"})").done);
        expect(eq(root.children.size(), std::size_t{4}) && root.sizes.back() == root.sizes[2]) << "a row in a row: one row, the share split";
        expect(bench.ask(R"({"op":"workbench.area.close","area":"timeline"})").done && root.sizes == before) << "closed, its room is that one's again, the others as they were";
        expect(before == std::vector<double>{1, 3, 1} && bench.ask(R"({"op":"workbench.area.close","area":"properties"})").done && root.sizes == std::vector<double>{1, 4});
        Desk single;
        (void)single.ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"windows":[{"id":"main","root":{"area":"only","editor":"outline"}}]}}})");
        const auto last = single.ask(R"({"op":"workbench.area.close","area":"only"})");
        expect(!last.done && last.error.contains("last area")) << last.error;
    };

    "a divider moved: the two sides share their room, the others as large as they were; named by the areas across it; what is no divider said"_test = [] {
        Desk desk;
        expect(fatal(desk.ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"windows":[{"id":"main","root":{"split":"row","sizes":[2,6,2],"children":[
            {"area":"outline","editor":"outline"},
            {"split":"column","sizes":[3,1],"children":[{"area":"preview","editor":"preview"},{"tabs":[{"area":"timeline","editor":"timeline"},{"area":"source","editor":"source"}]}]},
            {"area":"properties","editor":"properties"}]}}]}}})").done));
        const auto& root = desk.workbench->layout().windows[0].root;
        const auto sizes = [&] { return root.sizes; };
        const auto resized = desk.ask(R"({"op":"workbench.area.resize","area":"outline","share":0.5})");
        expect(resized.done && resized.data.contains(R"("share":0.5)") && sizes() == std::vector<double>{4, 4, 2}) << resized.error;
        // Of a column within: its own divider, and the row's by the area across it, from either side.
        expect(desk.ask(R"({"op":"workbench.area.resize","area":"preview","share":0.5})").done && root.children[1].sizes == std::vector<double>{2, 2} && sizes() == std::vector<double>{4, 4, 2});
        expect(desk.ask(R"({"op":"workbench.area.resize","area":"source","beside":"properties","share":0.75})").done && sizes() == std::vector<double>{4, 4.5, 1.5});
        expect(desk.ask(R"({"op":"workbench.area.resize","area":"properties","beside":"preview","share":0.001})").done && sizes() == std::vector<double>{4, 5.7, 0.3}) << "neither side vanishes";
        const auto apart = desk.ask(R"({"op":"workbench.area.resize","area":"outline","beside":"properties","share":0.5})");
        expect(!apart.done && apart.error.contains("not beside each other")) << apart.error;
        const auto tabs = desk.ask(R"({"op":"workbench.area.resize","area":"timeline","beside":"source","share":0.5})");
        expect(!tabs.done && tabs.error.contains("tabs of one group")) << tabs.error;
        expect(!desk.ask(R"({"op":"workbench.area.resize","area":"outline","share":1.5})").done);
        expect(desk.ask(R"({"op":"workbench.area.resize","area":"nowhere","share":0.5})").error.contains("no area `nowhere`"));
    };

    "an area over the whole of its window: the others kept as they are; it gives way to one placed or shown; gone with the area"_test = [] {
        Desk desk;
        const auto maximized = [&] { return desk.workbench->layout().windows[0].maximized; };
        const auto areas = ids(desk.workbench->layout());
        expect(fatal(desk.ask(R"({"op":"workbench.area.maximize","area":"preview"})").done));
        expect(maximized() == "preview" && ids(desk.workbench->layout()) == areas);
        // Kept in the snapshot, and read back.
        const auto read = mstudio::read_layout(mstudio::write_layout(desk.workbench->layout()), "layout");
        expect(fatal(read.has_value() && read->windows[0].maximized == "preview"));
        expect(desk.ask(R"({"op":"workbench.area.maximize","area":"preview"})").done && maximized().empty()) << "asked again: back";
        expect(desk.ask(R"({"op":"workbench.area.maximize","area":"preview","on":false})").done && maximized().empty()) << "off where it is off: nothing";
        (void)desk.ask(R"({"op":"workbench.area.maximize","area":"preview"})");
        expect(desk.ask(R"({"op":"workbench.area.open","editor":"timeline","beside":"outline","side":"right"})").done && maximized().empty()) << "what is opened is seen";
        (void)desk.ask(R"({"op":"workbench.area.maximize","area":"timeline"})");
        expect(desk.ask(R"({"op":"workbench.area.close","area":"timeline"})").done && maximized().empty()) << "closed: nothing to be over the window";
        expect(desk.ask(R"({"op":"workbench.area.maximize","area":"nowhere"})").error.contains("no area `nowhere`"));
        const auto wrong = desk.ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"windows":[{"id":"main","maximized":"nowhere","root":{"area":"only","editor":"outline"}}]}}})");
        expect(!wrong.done && wrong.error.contains("no area of this window")) << wrong.error;
    };

    "an area in a window of its own and back: its id, editor and state the same; each taken back byte for byte"_test = [] {
        Desk desk;
        expect(fatal(desk.ask(R"({"op":"workbench.area.state","area":"outline","state":{"scroll":40}})").done));
        std::string said;
        expect(desk.takes_back(R"({"op":"workbench.area.detach","area":"outline"})", &said)) << said;
        const Desk::Reply detached = desk.ask(R"({"op":"workbench.area.detach","area":"outline","title":"Outline"})");
        expect(fatal(detached.done)) << detached.error;
        expect(detached.data.contains(R"("window":"window-outline")")) << detached.data;
        const mstudio::Layout& layout = desk.workbench->layout();
        expect(fatal(layout.windows.size() == 2));
        expect(layout.windows[1].title == "Outline" && layout.windows[1].root.kind == mstudio::LayoutNode::Kind::area && layout.windows[1].root.area.id == "outline");
        expect(layout.windows[1].root.area.state.contains("40")) << "its state with it";
        expect(!std::ranges::contains(ids(mstudio::Layout{.home = {}, .windows = {layout.windows.front()}, .canvas = {}}), std::string("outline")));
        // Once alone in a window, detached again is refused; the main window's last area is kept.
        expect(desk.ask(R"({"op":"workbench.area.detach","area":"outline"})").error.contains("alone in its window"));
        // Back beside the properties, in the main window: the window gone, the same area.
        expect(desk.takes_back(R"({"op":"workbench.area.dock","area":"outline","beside":"properties","side":"bottom"})", &said)) << said;
        expect(fatal(desk.ask(R"({"op":"workbench.area.dock","area":"outline","beside":"properties","side":"bottom"})").done));
        expect(desk.workbench->layout().windows.size() == 1);
        const mstudio::Area* back = mstudio::find_area(const_cast<mstudio::Layout&>(desk.workbench->layout()), "outline");
        expect(fatal(back != nullptr));
        expect(back->editor == "outline" && back->state.contains("40"));
        expect(desk.ask(R"({"op":"workbench.area.dock","area":"outline"})").error.contains("main window"));
    };

    "a card and an area are one editor placed two ways: expanded and collapsed, its state kept"_test = [] {
        Desk bench;
        expect(bench.ask(R"({"op":"workbench.area.state","area":"preview","state":{"time":1.5}})").done);
        expect(bench.ask(R"({"op":"workbench.canvas.collapse","area":"preview","x":100,"y":50})").done);
        const auto& cards = bench.workbench->layout().canvas.cards;
        expect(cards.back().id == "preview" && cards.back().state == R"({"time":1.5})" && cards.back().of == "bounce");
        expect(!std::ranges::contains(ids(bench.workbench->layout()), "preview"));
        expect(bench.ask(R"({"op":"workbench.canvas.expand","card":"preview","beside":"source","side":"tab"})").done);
        expect(std::ranges::contains(ids(bench.workbench->layout()), "preview") && mstudio::find_area(const_cast<mstudio::Layout&>(bench.workbench->layout()), "preview")->state == R"({"time":1.5})");
    };

    "an editor no plugin contributes is refused, with where to look; a malformed layout is refused whole"_test = [] {
        Desk bench;
        const auto unknown = bench.ask(R"({"op":"workbench.area.open","editor":"curves"})");
        expect(!unknown.done && unknown.error.contains("workbench.editors")) << unknown.error;
        const auto bad = bench.ask(R"({"op":"workbench.layout.set","layout":{"$format":"workbench@1","workbench":{"windows":[{"id":"main","root":{"split":"row","children":[]}}]}}})");
        expect(!bad.done && bad.error.contains("two children")) << bad.error;
        const auto missing = bench.ask(R"({"op":"workbench.area.close","area":"nowhere"})");
        expect(!missing.done && missing.error.contains("no area `nowhere`"));
    };

    "a participant's selection is their own"_test = [] {
        Desk ana({openas::Kind::person, "ana", {}});
        agent::SubjectSession agent_session({ana.workbench.get()}, {.actor = {openas::Kind::agent, "ada", {}}, .presence = ana.workbench->governance().presence});
        expect(ana.ask(R"({"op":"select","subject":"document","at":["bounce/objects/ball"]})").done);
        agent_session.request(R"({"op":"select","subject":"document","at":["bounce/program/0"]})", [](std::string_view) {});
        expect(ana.workbench->selection("person:ana") == std::vector<std::string>{"bounce/objects/ball"});
        expect(ana.workbench->selection("agent:ada") == std::vector<std::string>{"bounce/program/0"});
        expect(ana.ask(R"({"op":"presence","of":"agent:ada"})").data.contains("bounce/program/0"));
    };

    "plugins and their settings through the catalog: enabled, listed with their state, a setting typed"_test = [] {
        Desk bench;
        const auto enabled = bench.ask(R"({"op":"workbench.plugin.enable","name":"notes"})");
        expect(enabled.done && enabled.data.contains(R"("state":"enabled")") && enabled.data.contains("workbench.plugin.disable")) << enabled.data;
        const auto listed = bench.ask(R"({"op":"workbench.plugin.list"})");
        expect(listed.data.contains(R"("name":"notes")") && listed.data.contains(R"("name":"broken")") == false) << listed.data;
        const auto refused = bench.ask(R"({"op":"workbench.plugin.enable","name":"greedy"})");
        expect(!refused.done && refused.error.contains("does no more than it says")) << refused.error;
        const auto settings = bench.ask(R"({"op":"workbench.settings.get"})").data;
        expect(!settings.contains(R"("name":"notes.)")) << "notes declares none: " << settings;
    };
    "how others' work is shown is the person's: typed settings with their default and words, a wrong value refused at its place, undone as given"_test = [] {
        Desk bench;
        const auto shown = bench.ask(R"({"op":"workbench.settings.get","name":"participants.shown"})").data;
        expect(shown.contains(R"("value":"full","default":"full","doc":")") && shown.contains(R"("values":["full","pointer","marks","off"])")) << shown;
        expect(!bench.ask(R"({"op":"workbench.settings.set","name":"participants.shown","value":"quiet"})").done);
        expect(!bench.ask(R"({"op":"workbench.settings.set","name":"participants.pace","value":0})").done);
        expect(!bench.ask(R"({"op":"workbench.settings.set","name":"participants.acts","value":[1]})").done);
        // A table is read by whoever draws acts: its faults are said at their places, and nothing is set.
        bench.workbench->reads_acts([](std::string_view table) {
            std::vector<mstudio::ActsFault> out;
            if (table.contains("nothing")) out.push_back({"/nothing", "`nothing` is no kind of act", "look, set, …"});
            return out;
        });
        const auto refused = bench.ask(R"({"op":"workbench.settings.set","name":"participants.acts","value":{"nothing":"none"}})");
        expect(!refused.done && refused.error.contains("/nothing: `nothing` is no kind of act")) << refused.error;
        const auto set = bench.ask(R"({"op":"workbench.settings.set","name":"participants.shown","value":"off"})");
        expect(set.done && set.data.contains(R"("value":"off")") && set.data.contains(R"("value":"full")")) << set.data;
        expect(bench.workbench->personal().settings.at("participants.shown") == R"("off")");
        expect(bench.ask(R"({"op":"workbench.settings.set","name":"participants.acts","value":{"travel":{"trail":"shadow"}}})").done);
    };
    test("each participant looks somewhere of their own; a person's layout change is taken back by the kernel's undo") = [] {
        Desk bench;
        expect(bench.ask(R"({"op":"workbench.view.set","area":"outline","zoom":2})").done);
        auto own = mlibs::json::Document::parse(bench.ask(R"({"op":"workbench.view.get"})").data, "view");
        expect(own && own->root()["area"].text() == "outline" && own->root()["zoom"].number() == 2.0);
        agent::SubjectSession other({bench.workbench.get()}, {.actor = {openas::Kind::agent, "helper", {}}});
        std::string theirs;
        other.request(R"({"op":"workbench.view.get"})", [&](std::string_view record) {
            if (record.contains("\"kind\":\"data\"")) theirs = record;
        });
        expect(theirs.contains("\"area\":\"\"")) << "the helper's own: none yet";
        expect(!bench.ask(R"({"op":"workbench.view.set","area":"nowhere"})").done) << "an area that is not there";
        // The person's change, taken back by `undo` (the book of changes): the layout before, byte for byte.
        const std::string before = bench.layout();
        expect(bench.ask(R"({"op":"workbench.area.open","editor":"properties","beside":"preview","side":"right"})").done);
        expect(bench.layout() != before);
        expect(bench.ask(R"({"op":"undo"})").done && bench.layout() == before);
    };
    test("what waits for a kind is activated by a canvas card that opens it, and by an editor type added after the area that shows it") = [] {
        // A service with no subject, enabled and waiting for the kind `clips`.
        const auto waiting = [](mstudio::PluginHost& host) {
            mstudio::Manifest manifest;
            manifest.name = "clips.service";
            manifest.version = {0, 1, 0};
            manifest.role = mstudio::Role::service;
            manifest.tier = mstudio::Tier::builtin;
            manifest.kinds = {"clips"};
            struct Nothing final : mstudio::Plugin {};
            host.add_builtin(manifest, [](const mstudio::Manifest&) { return std::make_unique<Nothing>(); });
            expect(fatal(host.enable("clips.service").has_value()));
        };
        {
            mstudio::PluginHost host;
            waiting(host);
            mstudio::Workbench workbench(*mstudio::load_layout(data / "studio.workbench.xdef.ts"), host);
            workbench.add_editor({.id = "clips", .opens = {"clips"}, .plugin = {}});
            expect(host.find("clips.service")->state == mstudio::PluginState::enabled) << "no area or card shows it yet";
            agent::SubjectSession session({&workbench}, {.actor = {openas::Kind::person, "ana", {}}});
            std::string said;
            session.request(R"({"op":"workbench.canvas.place","editor":"clips","x":0,"y":0})", [&](std::string_view record) { said += record; });
            expect(said.contains("\"exitCode\":0")) << said;
            expect(host.find("clips.service")->state == mstudio::PluginState::active) << "a card opens what its editor opens";
        }
        {
            mstudio::PluginHost host;
            waiting(host);
            mstudio::Layout layout = *mstudio::load_layout(data / "studio.workbench.xdef.ts");
            mstudio::find_area(layout, "outline")->editor = "clips";  // shown before the type is known
            mstudio::Workbench workbench(std::move(layout), host);
            expect(host.find("clips.service")->state == mstudio::PluginState::enabled);
            workbench.add_editor({.id = "clips", .opens = {"clips"}, .plugin = {}});
            expect(host.find("clips.service")->state == mstudio::PluginState::active) << "the type added: what the areas show is opened";
        }
    };
    test("the agents governed: levels read and set (a person raises, an agent only lowers), participants, and a stop for all") = [] {
        Desk bench;
        expect(!bench.ask(R"({"op":"workbench.policy.get"})").done) << "nothing governed until the host says so";
        mstudio::Governance rule{.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, {})),
                                 .levels = std::make_shared<meng::agent::control::Levels>(),
                                 .approvals = std::make_shared<agent::Approvals>(),
                                 .claims = std::make_shared<agent::Claims>(),
                                 .facts = std::make_shared<agent::Facts>(),
                                 .changes = std::make_shared<agent::Changes>(),
                                 .clock = [] { return 0.0; }};
        bench.workbench->govern(rule);
        expect(bench.ask(R"({"op":"workbench.policy.get"})").data.contains("\"level\":\"edit\""));
        agent::SubjectSession helper({bench.workbench.get()}, {.actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts, .changes = rule.changes, .claims = rule.claims});
        std::string said;
        const auto ask_as_helper = [&](std::string_view line) {
            said.clear();
            helper.request(line, [&](std::string_view record) { said += record; });
            return said.contains("\"exitCode\":0");
        };
        expect(!ask_as_helper(R"({"op":"workbench.policy.set","level":"open"})") && said.contains("only a person raises")) << said;
        expect(ask_as_helper(R"({"op":"workbench.policy.set","level":"observe","agent":"agent:helper"})")) << "an agent lowers its own";
        expect(rule.levels->of({openas::Kind::agent, "helper", {}}) == meng::agent::control::Level::observe);
        expect(bench.ask(R"({"op":"workbench.policy.set","level":"propose"})").done && rule.levels->level == meng::agent::control::Level::propose) << "a person sets the level for all";
        expect(rule.access->policy().source == "level:propose");
        // Who is here: the person (where she looks) and the helper (what it asked), each with their level.
        expect(bench.ask(R"({"op":"workbench.view.set","area":"outline"})").done);
        const auto present = bench.ask(R"({"op":"workbench.participants"})");
        expect(present.data.contains("\"actor\":\"agent:helper\"") && present.data.contains("\"level\":\"observe\"") && present.data.contains("person:ana")) << present.data;
        // Stop: grants, standing approvals and claims taken back.
        rule.access->give({{openas::Kind::agent, "helper", {}}, openas::Effect::external, {"*"}});
        (void)rule.claims->claim({.part = "doc/a", .property = {}, .subtree = false, .intent = {}, .seconds = 30}, "agent:helper", 0);
        expect(bench.ask(R"({"op":"workbench.stop"})").done);
        expect(rule.access->grants().empty() && rule.claims->held(0).empty());
        // Every agent at observe, its own level too: what it writes next is refused until a person raises it.
        expect(rule.levels->level == meng::agent::control::Level::observe && rule.levels->agents.empty());
        expect(bench.ask(R"({"op":"workbench.policy.get"})").data.contains("\"level\":\"observe\""));
    };
    test("roles (role@1): a person defines and gives them, an agent may not; participants show them; what a session takes; undone") = [] {
        Desk bench;
        auto roles = std::make_shared<mstudio::Roles>();
        mstudio::Governance rule{.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, {})),
                                 .levels = std::make_shared<meng::agent::control::Levels>(),
                                 .approvals = {},
                                 .claims = {},
                                 .facts = std::make_shared<agent::Facts>(),
                                 .changes = std::make_shared<agent::Changes>(),
                                 .clock = [] { return 0.0; },
                                 .roles = roles};
        bench.workbench->govern(rule);
        agent::SubjectSession helper({bench.workbench.get()}, {.actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts, .changes = rule.changes});
        std::string said;
        helper.request(R"({"op":"workbench.role.set","participant":"agent:helper","role":"designer"})", [&](std::string_view record) { said += record; });
        expect(said.contains("refused") && said.contains("a person's to define and give")) << said;
        const auto defined = bench.ask(R"({"op":"workbench.role.define","role":{"$format":"role@1","role":{"name":"reviewer","doc":"Looks at what agents changed","level":"observe","subjects":["workbench"],"reviews":["workbench"]}}})");
        expect(defined.done && defined.data.contains(R"("undo":{"op":"workbench.role.remove","name":"reviewer"})")) << defined.data << defined.error;
        expect(!bench.ask(R"({"op":"workbench.role.set","participant":"agent:helper","role":"designer"})").done) << "no such role";
        const auto given = bench.ask(R"({"op":"workbench.role.set","participant":"agent:helper","role":"reviewer"})");
        expect(given.done && given.data.contains(R"("undo":{"op":"workbench.role.set","participant":"agent:helper","role":""})")) << given.data;
        const auto role = roles->of({openas::Kind::agent, "helper", {}});
        expect(fatal(role != nullptr));
        expect(role->name == "reviewer" && role->level == meng::agent::control::Level::observe) << "what a session of the helper's takes";
        helper.request(R"({"op":"workbench.view.get"})", [](std::string_view) {});
        expect(bench.ask(R"({"op":"workbench.participants"})").data.contains(R"("actor":"agent:helper","kind":"agent","role":"reviewer")"));
        expect(bench.ask(R"({"op":"workbench.roles"})").data.contains(R"("held_by":["agent:helper"])"));
        expect(!bench.ask(R"({"op":"workbench.role.remove","name":"reviewer"})").done) << "held: not removed";
        expect(bench.ask(R"({"op":"workbench.role.set","participant":"agent:helper","role":""})").done && !roles->of({openas::Kind::agent, "helper", {}}));
        expect(bench.ask(R"({"op":"workbench.role.remove","name":"reviewer"})").done && roles->defined.empty());
    };
    test("the book of facts (CO3): verified as its chain says, exported with its head, a copy changed or cut found against the head kept") = [] {
        const auto dir = std::filesystem::temp_directory_path() / std::format("mstudio-facts-{}", std::random_device{}());
        std::filesystem::remove_all(dir);
        Desk bench;
        expect(!bench.ask(R"({"op":"workbench.facts.verify"})").done) << "no book until the host gives one";
        mstudio::Governance rule{.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, {})),
                                 .levels = std::make_shared<meng::agent::control::Levels>(),
                                 .facts = agent::Facts::kept_in(dir / "facts.jsonl")};
        bench.workbench->govern(rule);
        agent::SubjectSession helper({bench.workbench.get()}, {.actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts});
        for (const std::string_view line : {R"({"op":"workbench.view.set","area":"outline"})", R"({"op":"workbench.area.close","area":"doc/a"})",
                                            R"({"op":"workbench.view.set","area":"preview"})"})
            helper.request(line, [](std::string_view) {});
        const auto intact = bench.ask(R"({"op":"workbench.facts.verify"})");
        expect(intact.done && intact.data.contains(R"("verified":true,"head":{"count":3,)")) << intact.data << intact.error;
        // Exported beside the book under its count, with the head a reader keeps; the copy checked against it.
        const auto exported = bench.ask(R"({"op":"workbench.facts.export"})");
        expect(fatal(exported.done)) << exported.error;
        const auto answer = *mlibs::json::Document::parse(exported.data, "answer");
        const std::string file(answer.root()["file"].text().value_or("")), head = answer.root()["head"].dump();
        expect(file.ends_with("facts.3.jsonl") && std::filesystem::exists(file)) << file;
        const std::string check = std::format(R"({{"op":"workbench.facts.verify","file":{},"head":{}}})", mlibs::quote::json(file), head);
        expect(bench.ask(check).done);
        // A line of the copy changed: found at its place; the copy cut short: found against the head kept.
        std::vector<std::string> lines;
        {
            std::ifstream in(file, std::ios::binary);
            for (std::string line; std::getline(in, line);) lines.push_back(line);
        }
        const auto write = [&](std::vector<std::string> some) {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            for (const std::string& line : some) out << line << '\n';
        };
        auto altered = lines;
        altered[1].replace(altered[1].find("doc/a"), 5, "doc/b");
        write(altered);
        const auto found = bench.ask(check);
        expect(!found.done && found.data.contains(R"("verified":false,"fault":"altered","index":1)")) << found.data;
        write({lines[0], lines[1]});
        expect(bench.ask(check).data.contains(R"("fault":"truncated")"));
        expect(bench.ask(std::format(R"({{"op":"workbench.facts.verify","file":{}}})", mlibs::quote::json(file))).done) << "without the head, two lines linked right are a book";
        // A head as export answers it, or refused; the book itself is no copy.
        expect(!bench.ask(R"({"op":"workbench.facts.verify","head":{"count":1,"hash":"00"}})").done);
        expect(!bench.ask(std::format(R"({{"op":"workbench.facts.export","file":{}}})", mlibs::quote::json((dir / "facts.jsonl").string()))).done);
        std::filesystem::remove_all(dir);
    };
    test("grants given by a person, with places, a budget and approvers; listed with their use; taken back by number") = [] {
        Desk bench;
        mstudio::Governance rule{.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, {})),
                                 .levels = std::make_shared<meng::agent::control::Levels>(),
                                 .approvals = std::make_shared<agent::Approvals>(),
                                 .claims = {},
                                 .facts = std::make_shared<agent::Facts>(),
                                 .changes = std::make_shared<agent::Changes>(),
                                 .clock = [] { return 0.0; }};
        bench.workbench->govern(rule);
        agent::SubjectSession helper({bench.workbench.get()}, {.actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts, .changes = rule.changes});
        std::string said;
        helper.request(R"({"op":"workbench.grant","grant":"agent:helper=irreversible@document.*"})", [&](std::string_view record) { said += record; });
        expect(said.contains("refused") && said.contains("given by a person")) << said;
        const auto given = bench.ask(R"({"op":"workbench.grant","grant":"agent:helper=reversible@document.*#document/shapes|runs=20"})");
        expect(given.done && given.data.contains("\"grant\":1") && given.data.contains(R"("undo":{"op":"workbench.revoke","grant":1})")) << given.data << given.error;
        expect(bench.ask(R"({"op":"workbench.grant","grant":"agent:reviewer=irreversible@document.*|answers=agent:helper"})").done);
        expect(!bench.ask(R"({"op":"workbench.grant","grant":"agent:helper=irreversible@document.*|later=1"})").done) << "a term it does not know: no grant";
        const auto listed = bench.ask(R"({"op":"workbench.grants"})");
        expect(listed.data.contains("document/shapes|runs=20") && listed.data.contains("\"ran\":0") && listed.data.contains("\"approval\":true")) << listed.data;
        expect(rule.access->given().size() == 2u && rule.access->given()[1].grant.answers == std::optional<std::string>("agent:helper"));
        said.clear();
        helper.request(R"({"op":"workbench.revoke","grant":2})", [&](std::string_view record) { said += record; });
        expect(said.contains("refused") && said.contains("agent:reviewer's")) << "not its own: " << said;
        said.clear();
        helper.request(R"({"op":"workbench.revoke","grant":1})", [&](std::string_view record) { said += record; });
        expect(said.contains("\"exitCode\":0")) << "its own: " << said;
        expect(rule.access->given().size() == 1u && rule.access->given()[0].number == 2u);
    };
    test("the workbench at a glance: one answer says what this is, what goes on, who is here, what waits, which plugins serve, and how its window runs") = [] {
        Desk bench;
        const auto read = [&] {
            const auto answered = bench.ask(R"({"op":"workbench.status"})");
            auto parsed = mlibs::json::Document::parse(answered.done ? answered.data : "{}", "status");
            return parsed ? std::move(*parsed) : *mlibs::json::Document::parse("{}", "none");
        };
        // Governed by nothing, kept by nothing, shown by no window: said, not left out.
        const auto bare = read();
        expect(bare.root()["project"]["name"].text().has_value() && bare.root()["project"]["unsaved"].is_null() && bare.root()["level"].is_null() && bare.root()["window"].is_null()) << bare.root().dump();

        double now = 4;
        mstudio::Governance rule{.access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_of(meng::agent::control::Level::edit, {})),
                                 .levels = std::make_shared<meng::agent::control::Levels>(),
                                 .approvals = std::make_shared<agent::Approvals>(),
                                 .claims = std::make_shared<agent::Claims>(),
                                 .facts = std::make_shared<agent::Facts>(),
                                 .changes = std::make_shared<agent::Changes>(),
                                 .annotations = {},
                                 .presence = std::make_shared<agent::Presence>(),
                                 .acts = std::make_shared<agent::Acts>(),
                                 .clock = [&now] { return now; }};
        bench.workbench->govern(rule);
        bench.workbench->keep({.where = "disk", .unsaved = [] { return mstudio::Unsaved{.files = 2, .why = {}}; }, .save = {}});
        const auto follows = rule.acts->on_act([](const agent::Act&) {});  // (acts are made where someone is told)
        agent::SubjectSession helper({bench.workbench.get()}, {.actor = {openas::Kind::agent, "helper", {}}, .facts = rule.facts, .changes = rule.changes, .claims = rule.claims, .clock = rule.clock,
                                                               .presence = rule.presence, .acts = rule.acts});
        const auto ask = [&](std::string_view line) { helper.request(line, [](std::string_view) {}); };
        ask(R"({"op":"workbench.canvas.view","zoom":2,"intent":"room for the cards"})");
        now = 9;
        ask(R"({"op":"point","subject":"workbench","at":"areas/outline"})");
        const auto governed = read();
        const auto root = governed.root();
        expect(root["project"]["unsaved"].integer() == 2 && root["level"].text() == "edit" && root["waiting"].integer() == 0) << root.dump();
        expect(root["activity"]["who"].text() == "agent:helper" && root["activity"]["words"].text() == "room for the cards" && root["activity"]["under_way"].boolean() == false) << "what was done last, in its words; pointing is no news: " << root["activity"].dump();
        const auto people = root["people"].items();
        const auto here = std::ranges::find_if(people, [](const auto& one) { return one["participant"].text() == "agent:helper"; });
        expect(fatal(here != people.end())) << root["people"].dump();
        expect((*here)["name"].text() == "helper" && (*here)["at"].text() == "areas/outline" && (*here)["level"].text() == "edit" && (*here)["since"].number() == 9.0) << (*here).dump();
        expect(root["plugins"]["all"].items().size() == bench.plugins.plugins().size() && root["plugins"]["failed"].integer().has_value()) << root["plugins"].dump();
        // Read again with nothing done, the same to the byte: time going by is no change of it.
        now = 30;
        expect(read().root().dump() == root.dump());
        // A window tells how it runs, and what one says they are at: that goes on now, over what was done before.
        bench.workbench->window_tells([] {
            return mstudio::WindowStatus{.runs = R"({"frames":{"rate":120}})", .doing = {{.participant = "agent:ada", .words = "a warmer light", .at = {}, .since = 20, .under_way = true}}};
        });
        const auto shown = read();
        expect(shown.root()["window"]["frames"]["rate"].integer() == 120 && shown.root()["activity"]["who"].text() == "agent:ada" && shown.root()["activity"]["under_way"].boolean() == true)
            << shown.root()["activity"].dump();
    };
    test("whether the project is saved: how many files are not, why one was not, and saving now; without a keeper, said") = [] {
        Desk bench;
        expect(!bench.ask(R"({"op":"workbench.saved"})").done && !bench.workbench->unsaved().has_value()) << "nothing told how its files are kept";
        std::size_t files = 2;
        std::string why;
        bench.workbench->keep({.where = "opfs", .unsaved = [&] { return mstudio::Unsaved{.files = files, .why = why}; }, .save = [&] { files = 0; }});
        expect(bench.ask(R"({"op":"workbench.saved"})").data == R"({"where":"opfs","unsaved":2})") << bench.ask(R"({"op":"workbench.saved"})").data;
        expect(bench.ask(R"({"op":"workbench.save"})").data == R"({"where":"opfs","unsaved":0})");
        files = 1, why = "the store is full";
        expect(bench.ask(R"({"op":"workbench.saved"})").data.contains(R"("why":"the store is full")"));
    };
}};
