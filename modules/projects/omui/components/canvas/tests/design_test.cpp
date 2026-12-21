// The canvas behaviours' subject (CV1.9), as an agent reaches it: a module of behaviours read, its transitions, states
// and names changed where they are written — comments, templates and layout kept — and taken back to the bytes; what
// does not compile refused at its line; the design service's suite; and a canvas that runs the changed file from its
// next event, a gesture under way kept.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import omui.core;
import omui.view;
import omui.host.headless;
import omui.ui.canvas;
import omui.ui.canvas.kit;
import omui.ui.canvas.design;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace world = omui::world;
using world::design::Behaviors;

namespace {

constexpr std::string_view note = R"ts(// A note is held, carried and let go.
import { defineBehavior } from "omui/define";

const left = "hit != null && pointer.button == 'left'";

export default defineBehavior({
  note: {
    on: "canvas",
    initial: "idle",
    priority: 45,
    vars: { step: "number", locked: "boolean" },

    states: {
      idle: {
        on: {
          // The first that holds is taken.
          pointer_down: [
            { when: `${left} && mods.alt`, to: "copying", do: ["capture()"] },
            { when: "hit != null && !vars.locked", to: "carrying", do: ["capture()", "set('step', 0)"] }, // a plain press
          ],
          tap: { do: ["clear_selection()"] },
        },
      },
      carrying: {
        entry: "raise(hit.node)",
        on: {
          pointer_move: { when: "vars.step < 100", do: ["move(hit.node, delta.world)", "set('step', vars.step + 1)"] },
          pointer_up: { to: "idle", do: ["commit('note.moved', {'key': hit.node, 'steps': vars.step})"] },
          pointer_cancel: { to: "idle" },
        },
      },
      // Not used much.
      copying: { on: { pointer_up: { to: "idle" }, pointer_cancel: { to: "idle" } } },
    },

    actions: {
      lock: { when: "state == 'idle' && !vars.locked", do: ["set('locked', true)"], doc: "Keeps it where it is." },
    },
  },
});
)ts";

struct Answered {
    std::optional<mlibs::json::Document> data;
    std::string                          error;
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data->root()["data"][key]; }
};

Answered ask(agent::SubjectSession& session, const std::string& line) {
    Answered out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        expect(fatal(parsed.has_value())) << record;
        const auto kind = parsed->root()["kind"].text();
        if (kind == "error") out.error = parsed->root()["code"].text().value_or("") + ": " + parsed->root()["text"].text().value_or("");
        if (kind == "data" && !out.data) out.data.emplace(std::move(*parsed));
    });
    return out;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// A fresh directory with the note's behaviour in it.
std::filesystem::path fresh(std::string_view name, std::string_view text = note) {
    const auto directory = std::filesystem::temp_directory_path() / "omui-canvas-design" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "note.behavior.xdef.ts", std::ios::binary) << text;
    return directory;
}

// A session on a directory's behaviours, and its file.
struct Desk {
    std::filesystem::path             directory;
    Behaviors                         behaviors;
    std::shared_ptr<agent::Changes>   book = std::make_shared<agent::Changes>();
    agent::SubjectSession             session;

    explicit Desk(std::string_view name, std::string_view text = note)
        : directory(fresh(name, text)), behaviors(directory), session({&behaviors}, {.actor = {openas::Kind::person, "you", {}}, .changes = book}) {}
    Answered    ask(const std::string& line) { return ::ask(session, line); }
    std::string text() const { return read(directory / "note.behavior.xdef.ts"); }
    // Done, and what its transitions are now, as labels.
    std::vector<std::string> transitions() {
        std::vector<std::string> out;
        const Answered checked = ask(R"({"op":"behavior.check","file":"note.behavior.xdef.ts"})");
        expect(fatal(checked.data.has_value())) << checked.error;
        for (const auto& one : checked["behaviors"][0]["transitions"].items()) out.push_back(one["label"].text().value_or(""));
        return out;
    }
};

}  // namespace

UTest cases{"omui.ui.canvas.design", [] {
    "checked: the states as a tree, the transitions in order with their nodes, variables, actions; a problem at its line, its pointer, with the way out"_test = [] {
        Desk desk("check");
        const Answered checked = desk.ask(R"json({"op":"behavior.check","file":"note.behavior.xdef.ts"})json");
        expect(fatal(checked.data.has_value())) << checked.error;
        const auto behavior = checked["behaviors"][0];
        expect(behavior["name"].text() == "note" && behavior["initial"].text() == "idle" && behavior["priority"].integer() == 45);
        expect(behavior["states"].size() == 3 && behavior["states"][1]["entry"].text() == "raise(hit.node)") << behavior.dump();
        expect(behavior["vars"].size() == 2 && behavior["actions"][0]["name"].text() == "lock");
        const auto transitions = behavior["transitions"];
        expect(fatal(transitions.size() == 8)) << transitions.dump();
        expect(transitions[0]["when"].text() == "hit != null && pointer.button == 'left' && mods.alt" && transitions[0]["to"].text() == "copying") << "a template's value";
        expect(transitions[2]["on"].text() == "tap" && !transitions[2]["to"] && transitions[2]["node"].text() == "note/note/transitions/2");
        expect(transitions[4]["label"].text() == "carrying → idle on pointer_up") << transitions[4].dump();
        // Written wrong: where the module writes it, not where its JSON would.
        std::string wrong(note);
        wrong.replace(wrong.find(R"json(to: "carrying")json"), 14, R"json(to: "carring")json");
        Desk broken("check-wrong", wrong);
        const Answered refused = broken.ask(R"json({"op":"behavior.check","file":"note.behavior.xdef.ts"})json");
        expect(refused.error.contains("note.behavior.xdef.ts:19:56: /note/states/idle/on/pointer_down/1/to: ") && refused.error.contains("did you mean `carrying`?")) << refused.error;
        // A file that does not evaluate: named as it was asked for.
        Desk thrown("check-thrown", "import { defineBehavior } from \"omui/define\";\nexport default defineBehavior({ note: missing });\n");
        const Answered why = thrown.ask(R"json({"op":"behavior.check","file":"note.behavior.xdef.ts"})json");
        expect(why.error.contains("missing") && !why.error.contains("omui-canvas-design")) << why.error;
    };

    // The design service's suite: structure, types, writes, a condition written and taken back, the sources.
    agent::cts::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                    static int made = 0;
                                    return std::make_unique<Behaviors>(fresh(std::format("suite-{}", ++made)));
                                },
                                .address = "note/note/transitions/1",
                                .property = "when",
                                .value = R"json("hit != null && !vars.locked && mods.shift")json",
                                .picture = "note"},
                               {.subject = "omui.behavior"});

    "a transition: set where it is written, moved to another state and event with its own text, inserted, put before another, taken out; each undone to the bytes"_test = [] {
        Desk desk("transitions");
        const std::string before = desk.text();
        const auto done = [&](const std::string& line, std::vector<std::string> labels, std::string_view holds, std::source_location at = std::source_location::current()) {
            const Answered answer = desk.ask(line);
            expect(answer.error.empty(), at) << line << answer.error;
            const auto now = desk.transitions();
            for (const std::string& label : labels) expect(std::ranges::contains(now, label), at) << label << " among " << now;
            expect(desk.text().contains(holds), at) << desk.text();
            expect(desk.ask(R"json({"op":"undo"})json").error.empty(), at);
            expect(desk.text() == before, at) << "undone to the bytes: " << desk.text();
        };
        done(R"json({"op":"behavior.set","node":"note/note/transitions/4","property":"to","value":"copying"})json", {"carrying → copying on pointer_up"}, R"json(pointer_up: { to: "copying", do: [)json");
        // From another state: what computes its condition goes with it.
        done(R"json({"op":"behavior.set","node":"note/note/transitions/0","property":"from","value":"carrying"})json",
             {"carrying → copying on pointer_down when hit != null && pointer.button == 'left' && mods.alt", "idle → carrying on pointer_down when hit != null && !vars.locked"},
             "pointer_down: { when: `${left} && mods.alt`, to: \"copying\", do: [\"capture()\"] }");
        // On another event of its state.
        done(R"json({"op":"behavior.set","node":"note/note/transitions/2","property":"on","value":"key"})json", {"idle on key"}, R"json(key: { do: ["clear_selection()"] })json");
        // The last event of its old state is taken out with it.
        done(R"json({"op":"behavior.set","node":"note/note/transitions/2","property":"from","value":"copying"})json", {"copying on tap"}, R"json(tap: { do: ["clear_selection()"] } } })json");
        // Alone under its event, then two.
        done(R"json({"op":"behavior.insert","node":"note/note/transitions","value":{"from":"idle","on":"key","when":"key == 'Escape'","do":["clear_selection()"]}})json", {"idle on key when key == 'Escape'"},
             R"json(key: { when: "key == 'Escape'", do: ["clear_selection()"] })json");
        done(R"json({"op":"behavior.insert","node":"note/note/transitions","index":0,"value":{"from":"idle","on":"tap","when":"hit != null","do":"select(hit.node)"}})json", {"idle on tap when hit != null", "idle on tap"},
             R"json(tap: [{ when: "hit != null", do: "select(hit.node)" }, { do: ["clear_selection()"] }])json");
        // Its order is its priority.
        expect(desk.ask(R"json({"op":"behavior.move","node":"note/note/transitions/1","into":"note/note/transitions","index":0})json").error.empty());
        expect(desk.transitions()[0] == "idle → carrying on pointer_down when hit != null && !vars.locked") << desk.transitions();
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before) << desk.text();
        const Answered stays = desk.ask(R"json({"op":"behavior.move","node":"note/note/transitions/2","into":"note/note/transitions","index":0})json");
        expect(stays.error.contains("on the same event")) << stays.error;
        // Taken out: one of a list; the last of an event, the comment beside it given back with it.
        done(R"json({"op":"behavior.remove","node":"note/note/transitions/1"})json", {"idle on tap"}, "copying");
        done(R"json({"op":"behavior.remove","node":"note/note/transitions/2"})json", {}, "The first that holds");
        expect(desk.text() == before);
    };

    "a state: put in with what goes into and out of it as one change; into another state and back; taken out once nothing names it; the file's own way of writing kept"_test = [] {
        Desk desk("states");
        const std::string before = desk.text();
        const Answered held = desk.ask(R"json({"op":"behavior.edit","edits":[{"op":"behavior.insert","node":"note/note/states","value":{"name":"resting","at":[240,40]}},{"op":"behavior.insert","node":"note/note/transitions","value":{"from":"idle","on":"key","when":"key == 'R'","to":"resting"}},{"op":"behavior.insert","node":"note/note/transitions","value":{"from":"resting","on":"key","to":"idle"}}]})json");
        expect(held.error.empty()) << held.error;
        const std::string with = desk.text();
        expect(with.contains("resting: { at: [240, 40], on: { key: { to: \"idle\" } } }")) << with;
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before);
        // A state's first child: entered with it.
        const Answered child = desk.ask(R"json({"op":"behavior.insert","node":"note/note/states/carrying","value":{"name":"slow"}})json");
        expect(child.error.empty() && desk.text().contains(R"json(initial: "slow")json") && desk.text().contains("states: { slow: {} }")) << child.error << desk.text();
        const Answered tree = desk.ask(R"json({"op":"tree","subject":"behavior","at":"note/note/states/carrying"})json");
        expect(tree.data && tree.data->root().dump().contains("note/note/states/carrying/slow")) << (tree.data ? tree.data->root().dump() : tree.error);
        // Taken out again: what it left empty goes too.
        expect(desk.ask(R"json({"op":"behavior.remove","node":"note/note/states/carrying/slow"})json").error.empty());
        expect(!desk.text().contains("slow") && !desk.text().contains(R"json(initial: "slow")json")) << desk.text();
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before) << desk.text();
        // Into another state, with all it holds.
        const Answered inside = desk.ask(R"json({"op":"behavior.move","node":"note/note/states/copying","into":"note/note/states/carrying"})json");
        expect(inside.error.empty()) << inside.error;
        expect(desk.text().contains(R"json(copying: { on: { pointer_up: { to: "idle" }, pointer_cancel: { to: "idle" } } })json")) << desk.text();
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before) << desk.text();
        // A transition still goes there: refused whole, the way out said.
        const Answered named = desk.ask(R"json({"op":"behavior.remove","node":"note/note/states/copying"})json");
        expect(named.error.contains("goes to `copying`, which is not one of its states")) << named.error;
        expect(desk.text() == before);
        expect(desk.ask(R"json({"op":"behavior.move","node":"note/note/states/carrying","into":"note/note/states/carrying"})json").error.contains("inside itself"));
    };

    "a name: a state's with what goes to it and what compares `state` with it; a variable's in every expression; an action's, a behaviour's; taken back to the bytes"_test = [] {
        Desk desk("names");
        const std::string before = desk.text();
        const Answered state = desk.ask(R"json({"op":"behavior.set","node":"note/note/states/idle","property":"name","value":"resting"})json");
        expect(state.error.empty()) << state.error;
        expect(!desk.text().contains("\"idle\"") && !desk.text().contains("idle:") && desk.text().contains("state == 'resting'")) << desk.text();
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before) << desk.text();
        const Answered variable = desk.ask(R"json({"op":"behavior.rename","node":"note/note/vars/step","to":"count"})json");
        expect(variable.error.empty()) << variable.error;
        expect(desk.text().contains("set('count', vars.count + 1)") && desk.text().contains("'steps': vars.count") && desk.text().contains("count: \"number\"") && !desk.text().contains("vars.step"))
            << desk.text();
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before) << desk.text();
        expect(desk.ask(R"json({"op":"behavior.rename","node":"note/note/actions/lock","to":"keep"})json").error.empty() && desk.text().contains("keep: { when"));
        expect(desk.ask(R"json({"op":"undo"})json").error.empty());
        expect(desk.ask(R"json({"op":"behavior.rename","node":"note/note","to":"card"})json").error.empty() && desk.text().contains("  card: {"));
        expect(desk.ask(R"json({"op":"undo"})json").error.empty() && desk.text() == before);
        // A name that is there: refused.
        expect(!desk.ask(R"json({"op":"behavior.rename","node":"note/note/states/idle","to":"copying"})json").error.empty() && desk.text() == before);
    };

    "refused, the file as it was: what does not compile, a condition the module computes, a section written as one"_test = [] {
        Desk desk("refused");
        const std::string before = desk.text();
        const auto refused = [&](const std::string& line, std::string_view with, std::source_location at = std::source_location::current()) {
            const Answered answer = desk.ask(line);
            expect(answer.error.contains(with), at) << line << answer.error;
            expect(desk.text() == before, at);
        };
        refused(R"json({"op":"behavior.set","node":"note/note/transitions/1","property":"when","value":"hitt != null"})json", "did you mean `hit`?");
        refused(R"json({"op":"behavior.set","node":"note/note/transitions/4","property":"do","value":"comit('x')"})json", "did you mean `commit`?");
        refused(R"json({"op":"behavior.set","node":"note/note/transitions/0","property":"when","value":"hit != null"})json", "is computed at 18:");
        refused(R"json({"op":"behavior.set","node":"note/note/transitions/0","property":"on","value":"press"})json", "has no event `press`");
        refused(R"json({"op":"behavior.set","node":"note/note/states","property":"idle","value":{}})json", "holds others");
        refused(R"json({"op":"behavior.insert","node":"note/note/transitions/0","value":{"name":"x"}})json", "takes nothing inside it");
        refused(R"json({"op":"behavior.remove","node":"note/note/transitions/12"})json", "not-found");
    };

    "the canvas goes on with the file as it is changed: a drag under way kept, its next move by the new transition"_test = [] {
        omui::register_canvas_kit();
        Desk desk("live");
        expect(desk.behaviors.load() == std::vector<std::string>{"note"}) << "registered from the module";
        expect(desk.behaviors.load().empty()) << "nothing changed since";
        world::Scene& scene = world::scene("design-live");
        scene.kind("card", {});
        const auto card = scene.add({.kind = "card", .x = -300, .y = -200, .width = 100, .height = 100, .key = "a"});
        omui::Headless h({.size = {800, 600}});
        h.mount("main", omui::column({.width = 800, .height = 600},
                                     {omui::canvas({.id = "board", .behaviors = std::vector<std::string>{"note"}, .scene = "design-live", .width = 800, .height = 600})}));
        h.settle();
        // The camera at the origin, zoom 1: the card's (-250, -150) is on screen at (150, 150).
        const auto position = [&] { return scene.rect(card).x; };
        const auto move_to = [&](float x) { h.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {x, 150}, .buttons = 1}}); };
        h.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = {150, 150}, .button = omui::MouseButton::left, .buttons = 1, .clicks = 1}});
        move_to(160);
        expect(position() == -290.0) << position();
        // The agent changes what a move does while the card is held: twice the way from the next one on.
        const Answered changed = desk.ask(R"json({"op":"behavior.set","node":"note/note/transitions/3","property":"do","value":["move(hit.node, {'x': delta.world.x * 2, 'y': 0})"]})json");
        expect(changed.error.empty()) << changed.error;
        move_to(170);
        expect(position() == -270.0) << "the drag went on, by the changed file: " << position();
        // Taken back: as before.
        expect(desk.ask(R"json({"op":"undo"})json").error.empty());
        move_to(180);
        expect(position() == -260.0) << position();
        h.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = {180, 150}, .button = omui::MouseButton::left}});
    };
}};
