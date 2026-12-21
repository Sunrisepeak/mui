// The dope sheet (plan 2026-12-21 ED2) in the editors over hanim's `timeline` subject, headless: two clips selected,
// their keyed properties a row each on the timeline's time; a box dragged across the rows chooses keys of both clips;
// one drag moves them together — written in one transaction, one batch of the book of changes, held from agents while
// the hand is down — and one undo gives the file its bytes back; Alt held, the same drag scales their times.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import openas;
import omui.host.headless;
import mstudio.editors;
import hanim.timeline.tool;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

// The title's opacity and y, the fight's opacity: keyed over each clip's own time (the fight starts at 2 s).
constexpr std::string_view promo = R"({"$format": "timeline@1", "timeline": {
  "rate": 30,
  "tracks": [
    {"name": "picture", "kind": "video", "clips": [
      {"name": "title", "at": "0f", "length": "2s", "properties": [
        {"name": "opacity", "keys": [["0f", 0], ["15f", 1, "out_cubic"], ["45f", 1]]},
        {"name": "y", "keys": [["0f", 40], ["18f", 0]]}
      ]},
      {"name": "fight", "at": "2s", "length": "90f", "properties": [{"name": "opacity", "keys": [["0f", 0], ["9f", 1]]}]}
    ]}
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

// The window over the timelines: one area, the dope sheet, showing what the person selects.
struct Sheet {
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
    double now = 0;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {960, 360};
        return options;
    }()};

    static std::filesystem::path fresh() {
        const auto directory = std::filesystem::temp_directory_path() / "mstudio-keys";
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
        std::filesystem::create_directories(directory);
        (void)mcpplibs::os::fs::write_atomic(directory / "promo.timeline.xdef.json", promo);
        return directory;
    }
    Sheet() : project(fresh()), timelines(project) {
        rule.clock = [this] { return now; };
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "keys", .editor = "keys", .of = {}, .state = {}};
        layout.home = "keys";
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
                                                                     .changes = rule.changes, .claims = rule.claims, .clock = [this] { return now; }, .approvals = rule.approvals,
                                                                     .levels = rule.levels});
    }
    std::string text() { return mcpplibs::os::fs::read(project / "promo.timeline.xdef.json").value_or(""); }
    // An item the sheet draws (a key): its middle in the window.
    omui::Point item(std::string_view id) {
        for (const auto& each : headless.tree().snapshot({}).nodes)
            if (each.id.ends_with(std::format("/{}", id)) && each.bounds) return {each.bounds->x + each.bounds->width / 2, each.bounds->y + each.bounds->height / 2};
        return {-1, -1};
    }
    // The sheet's value: its rows and the keys chosen.
    omui::Value seen() {
        for (const auto& each : headless.tree().snapshot({}).nodes)
            if (each.id.ends_with("keys.keys.sheet")) return each.value;
        return {};
    }
    std::vector<std::string> chosen() {
        std::vector<std::string> out;
        const omui::Value value = seen();
        if (const omui::Value* selected = value.get("selected"); selected && selected->list())
            for (const omui::Value& one : *selected->list()) out.emplace_back(one.as_string());
        return out;
    }
    // A clip's keyed property as the timeline gives it now.
    std::string keys(std::string_view clip, std::string_view property) {
        agent::SubjectSession reader({&timelines}, {.actor = {openas::Kind::program, "reader", {}}});
        const Said props = say(reader, std::format(R"({{"op":"props","subject":"timeline","at":"{}"}})", clip));
        auto parsed = mlibs::json::Document::parse(props.data.empty() ? std::string_view("{}") : std::string_view(props.data), "props");
        if (!parsed) return "(none)";
        for (const auto& one : parsed->root()["properties"].items())
            if (one["name"].text() == property) return one["value"].dump();
        return "(none)";
    }
    void step(omui::PointerKind kind, omui::Point at, omui::Modifiers mods = {}) {
        headless.step({omui::PointerEvent{.kind = kind,
                                          .position = at,
                                          .button = omui::MouseButton::left,
                                          .buttons = kind == omui::PointerKind::up ? 0u : 1u,
                                          .mods = mods}});
    }
    std::size_t batches() {
        std::set<std::int64_t> out;
        for (const auto& change : rule.changes->read({.since = 0, .subject = "timeline", .at = {}, .limit = 64})) out.insert(static_cast<std::int64_t>(change.batch));
        return out.size();
    }
};

}  // namespace

UTest cases{"mstudio.keys", [] {

    test("ED2: keys of two clips chosen by one box, moved together in one edit held from agents, their times scaled; each undone to the byte") = [] {
        Sheet sheet;
        auto other = sheet.agent_session("other");
        const std::string original = sheet.text();
        expect(sheet.studio->ask(R"({"op":"workbench.selection.set","addresses":["promo/0/0","promo/0/1"]})").done);
        sheet.headless.settle();
        // Three rows on the timeline's time: the fight's keys at 2 s and after.
        const omui::Value seen = sheet.seen();
        const omui::Value::List* rows = seen.get("rows") ? seen.get("rows")->list() : nullptr;
        expect(fatal(rows != nullptr && rows->size() == 3)) << seen.json();
        expect(eq(std::string((*rows)[2].get("id")->as_string()), std::string("promo_0_1_keys_opacity")));
        expect(eq((*(*rows)[2].get("keys")->list())[1].get("at")->as_double(), 2.3)) << "the fight's second key at 2 s + 9 frames";
        // Where times and rows are: 0.5 s and 1.5 s of the title's opacity a second apart.
        const omui::Point half = sheet.item("promo_0_0_keys_opacity.k1"), late = sheet.item("promo_0_0_keys_opacity.k2"), fight = sheet.item("promo_0_1_keys_opacity.k0");
        expect(fatal(half.x > 0 && late.x > half.x && fight.y > half.y)) << "the keys drawn";
        const float second = late.x - half.x;
        const auto x_at = [&](double seconds) { return half.x + static_cast<float>((seconds - 0.5) * second); };
        // A box from 0.25 s on the first row to 2.15 s on the third: the title's keys after 0 and the fight's first.
        const omui::Point from{x_at(0.25), half.y - 9}, to{x_at(2.15), fight.y + 9};
        sheet.step(omui::PointerKind::down, from);
        for (int part = 1; part <= 4; ++part) sheet.step(omui::PointerKind::move, {from.x + (to.x - from.x) * part / 4, from.y + (to.y - from.y) * part / 4});
        sheet.step(omui::PointerKind::up, to);
        sheet.headless.settle();
        expect(eq(sheet.chosen(), std::vector<std::string>{"promo_0_0_keys_opacity.k1", "promo_0_0_keys_opacity.k2", "promo_0_0_keys_y.k1", "promo_0_1_keys_opacity.k0"}));
        expect(eq(sheet.text(), original)) << "a choice writes nothing";
        // One drag of a chosen key by a fifth of a second: every chosen key with it. Held meanwhile.
        sheet.step(omui::PointerKind::down, half);
        sheet.step(omui::PointerKind::move, {half.x + second * 0.1f, half.y});
        sheet.step(omui::PointerKind::move, {half.x + second * 0.2f, half.y});
        const Said held = say(other, R"({"op":"timeline.edit","file":"promo.timeline.xdef.json","track":0,"clip":0,"edit":"keys","property":"y","keys":[[0,0],[1,1]]})");
        expect(!held.done && held.code == "refused" && held.data.contains("retry_after")) << held.records;
        expect(eq(sheet.text(), original)) << "nothing written while the hand is down";
        sheet.step(omui::PointerKind::up, {half.x + second * 0.2f, half.y});
        sheet.headless.settle();
        expect(eq(sheet.keys("promo/0/0", "keys.opacity"), std::string(R"([[0.0,0.0],[0.7,1.0,"out_cubic"],[1.7,1.0]])")));
        expect(eq(sheet.keys("promo/0/0", "keys.y"), std::string("[[0.0,40.0],[0.8,0.0]]")));
        expect(eq(sheet.keys("promo/0/1", "keys.opacity"), std::string("[[0.2,0.0],[0.3,1.0]]"))) << "the fight's first key, on its own time";
        expect(eq(sheet.batches(), std::size_t{1})) << "three properties of two clips: one batch";
        expect(eq(sheet.chosen().size(), std::size_t{4})) << "the keys still chosen";
        const std::string moved = sheet.text();
        expect(sheet.studio->ask(R"({"op":"undo"})").done);
        sheet.headless.settle();
        expect(eq(sheet.text(), original)) << "one undo: the very bytes";
        // Alt held: the latest chosen key (1.5 s) dragged a second later scales their times twice about the earliest (0.5 s).
        sheet.step(omui::PointerKind::down, late, omui::Modifier::alt);
        sheet.step(omui::PointerKind::move, {late.x + second * 0.5f, late.y}, omui::Modifier::alt);
        sheet.step(omui::PointerKind::move, {late.x + second, late.y}, omui::Modifier::alt);
        sheet.step(omui::PointerKind::up, {late.x + second, late.y}, omui::Modifier::alt);
        sheet.headless.settle();
        expect(eq(sheet.keys("promo/0/0", "keys.opacity"), std::string(R"([[0.0,0.0],[0.5,1.0,"out_cubic"],[2.5,1.0]])")));
        expect(eq(sheet.keys("promo/0/0", "keys.y"), std::string("[[0.0,40.0],[0.7,0.0]]")));
        expect(eq(sheet.keys("promo/0/1", "keys.opacity"), std::string("[[0.3,1.0],[1.5,0.0]]"))) << "past the key it did not move: kept in order";
        expect(sheet.text() != moved);
        expect(sheet.studio->ask(R"({"op":"undo"})").done);
        expect(eq(sheet.text(), original)) << "undone to the byte";
        // The hand let go: the agent's write goes through.
        expect(say(other, R"({"op":"timeline.edit","file":"promo.timeline.xdef.json","track":0,"clip":0,"edit":"keys","property":"y","keys":[[0,0],[1,1]]})").done);
    };
}};
