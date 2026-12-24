// What the person does reaches the agent (D-472): with every answer, once a participant; presses on what looks
// like a control and took nothing apart; `wait` with `person`; and who may be told.
import std;
import mlibs.text.harfbuzz;
import omui.agent;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace agent = omui::agent;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

// A value a person can set.
struct Level {
    static constexpr std::string_view name = "level";
    static constexpr Role             role = Role::spin_button;
    std::int64_t value = 0;

    void semantics(SemanticsContext&, spec::SemanticNode& node) const {
        node.name = "level";
        node.value = Value(value);
        node.actions.push_back({"set_value", Effect::reversible, {}, {}, {{"value", "i64"}}});
    }
    ActResult act(ActContext& ctx, std::string_view) {
        value = ctx.args.get("value") ? ctx.args.get("value")->as_int() : 0;
        return ActResult::done(Value(value));
    }
};

Element level(std::string id) {
    Element element;
    element.type = &component_type<Level>();
    element.id = std::move(id);
    return element;
}

// A window a person works in: a button that does something, one that looks like a button and takes nothing, a
// disabled one, plain words, and seven buttons in a row. The agents' access is its own: its development level or not.
struct Page {
    Runtime                      rt;
    std::shared_ptr<AgentAccess> access = std::make_shared<AgentAccess>();
    int                          saved = 0;
    double                       now = 0;

    explicit Page(AgentMode mode = AgentMode::development) : rt([] {
          RuntimeOptions options;
          options.fonts = &fonts();
          options.size = {480, 320};
          return options;
      }()) {
        access->set_policy({.mode = mode});
        rt.set_agent_access(access);
        std::vector<Element> row_of;
        for (int i = 0; i < 7; ++i)
            row_of.push_back(box({.id = std::format("b{}", i), .width = 30, .height = 20, .label = std::format("B{}", i), .on = {{"press", [](const Value&) {}}}}));
        rt.mount("main", column({.id = "page", .padding = 8, .gap = 8},
                                {box({.id = "save", .width = 80, .height = 24, .label = "Save", .on = {{"press", [this](const Value&) { ++saved; }}}}),
                                 box({.id = "stop", .width = 80, .height = 24, .label = "Stop"}).prop("role", Source{Value("button"), {}, {}}),
                                 box({.id = "off", .width = 80, .height = 24, .disabled = true, .label = "Off"}).prop("role", Source{Value("button"), {}, {}}),
                                 text({.id = "words", .text = "Just words here"}),
                                 row({.id = "many", .gap = 4}, row_of)}));
        frame();
    }

    void frame(std::vector<InputEvent> events = {}, double later = 1.0 / 60) {
        now += later;
        FrameInput in;
        in.time = seconds(now);
        in.events = std::move(events);
        (void)rt.frame(in);
    }
    [[nodiscard]] Point middle(std::string_view node) const { return rt.screen_bounds(rt.find(node)).center(); }
    static InputEvent pointer(PointerKind kind, Point at) {
        PointerEvent event;
        event.kind = kind;
        event.position = at;
        event.button = kind == PointerKind::move ? MouseButton::none : MouseButton::left;
        event.buttons = kind == PointerKind::down ? 1 : 0;
        return event;
    }
    void press(Point at) {
        frame({pointer(PointerKind::move, at), pointer(PointerKind::down, at)});
        frame({pointer(PointerKind::up, at)});
    }
    void press(std::string_view node) { press(middle(node)); }
};

std::vector<Value> talk(agent::Protocol& protocol, std::string_view line) {
    std::vector<Value> out;
    protocol.request(line, [&](std::string_view record) { out.push_back(parse_json(record).value()); });
    return out;
}

// The result's list `name` (person, unanswered), as JSON ("" none).
std::string said(const std::vector<Value>& answer, std::string_view name = "person") {
    if (answer.empty()) return "no answer";
    const Value* list = answer.back().get(name);
    return list ? list->json() : std::string();
}

std::string ask(agent::Protocol& protocol, std::string_view actor, std::string_view name = "person") {
    return said(talk(protocol, std::format(R"({{"op":"changes","actor":"{}"}})", actor)), name);
}

}  // namespace

static UTest cases{"agent.person", [] {

    "with every answer, what the person did since that participant's last request: once, whatever connection it asks over (D-472)"_test = [] {
        Page page;
        agent::Protocol protocol(page.rt);
        expect(eq(ask(protocol, "agent:ada"), std::string())) << "nothing done: no member";
        page.press("main/save");
        expect(page.saved == 1);
        expect(eq(ask(protocol, "agent:ada"), std::string(R"([{"what":"press","node":"main/save","action":"activate"}])")));
        expect(eq(ask(protocol, "agent:ada"), std::string())) << "told once";
        agent::Protocol again(page.rt);  // a connection for each request is the same participant
        expect(eq(ask(again, "agent:ada"), std::string()));
        expect(ask(again, "agent:bo").contains(R"("main/save")")) << "another participant has not heard it";
        // What the agent does is not the person's.
        (void)talk(protocol, R"({"op":"act","node":"main/save","action":"activate","actor":"agent:ada"})");
        expect(eq(ask(protocol, "agent:ada"), std::string()));
        // The answer of a request that fails says it too.
        page.press("main/save");
        const auto failed = talk(protocol, R"({"op":"find","actor":"agent:ada"})");
        expect(said(failed).contains(R"("press")")) << said(failed);
    };

    "a press on what looks like a control and took nothing stands apart, as `unanswered`; a press on words is a press that nothing took"_test = [] {
        Page page;
        agent::Protocol protocol(page.rt);
        page.press("main/stop");
        page.press("main/stop");
        page.press("main/off");
        const auto answer = talk(protocol, R"({"op":"changes","actor":"agent:ada"})");
        expect(eq(said(answer, "unanswered"), std::string(R"([{"what":"press","node":"main/stop","times":2,"taken":false},{"what":"press","node":"main/off","taken":false}])")));
        expect(eq(said(answer), std::string())) << "apart from what was done";
        page.press("main/words");
        const auto words = talk(protocol, R"({"op":"changes","actor":"agent:ada"})");
        expect(eq(said(words), std::string(R"([{"what":"press","node":"main/words","taken":false}])"))) << said(words);
        expect(eq(said(words, "unanswered"), std::string()));
    };

    "at most five, the same ones merged with a count, the newest kept"_test = [] {
        Page page;
        agent::Protocol protocol(page.rt);
        for (int i = 0; i < 7; ++i) page.press(std::format("main/many/b{}", i));
        page.press("main/many/b2");
        const std::string told = ask(protocol, "agent:ada");
        const auto list = parse_json(told).value();
        expect(fatal(list.list() && list.list()->size() == 5)) << told;
        std::vector<std::string> nodes;
        for (const Value& one : *list.list()) nodes.emplace_back(one.get("node")->as_string());
        expect(nodes == std::vector<std::string>{"main/many/b3", "main/many/b4", "main/many/b5", "main/many/b6", "main/many/b2"}) << told;
        expect(list.list()->back().get("times")->as_int() == 2) << told;
    };

    "the window resized, taking over and handing back, where the pointer rested over a second — the node and how long, never its path"_test = [] {
        Page page;
        agent::Protocol protocol(page.rt);
        (void)ask(protocol, "agent:ada");
        page.frame({Page::pointer(PointerKind::move, page.middle("main/save"))});
        page.frame({}, 0.5);
        expect(eq(ask(protocol, "agent:ada"), std::string())) << "half a second is no rest";
        page.frame({}, 2.0);
        const std::string rested = ask(protocol, "agent:ada");
        expect(rested.contains(R"("what":"rest","node":"main/save","seconds":2.5)")) << rested;
        expect(eq(ask(protocol, "agent:ada"), std::string())) << "a rest is said once";
        // Moving on: two rests told apart, the newest alone.
        page.frame({Page::pointer(PointerKind::move, page.middle("main/stop"))});
        page.frame({Page::pointer(PointerKind::move, page.middle("main/words"))}, 3.0);
        page.frame({Page::pointer(PointerKind::move, {470, 310})}, 2.0);
        const std::string newest = ask(protocol, "agent:ada");
        expect(newest.contains(R"("node":"main/words")") && !newest.contains("main/stop")) << newest;

        page.rt.resize({640, 400}, 1);
        page.frame();
        expect(eq(ask(protocol, "agent:ada"), std::string(R"([{"what":"resize","size":[640,400]}])")));
        expect(page.rt.invoke("agents.take_over").exit_code() == 0);
        expect(eq(ask(protocol, "agent:ada"), std::string(R"([{"what":"take_over"}])")));
        expect(page.rt.invoke("agents.hand_back").exit_code() == 0);
        expect(eq(ask(protocol, "agent:ada"), std::string(R"([{"what":"hand_back"}])")));
    };

    "what is typed is counted, never kept (D-148); a value set says its action and the value"_test = [] {
        Page page;
        agent::Protocol protocol(page.rt);
        Invocation person;
        person.args = Value{}.set("value", Value(3));
        page.rt.mount("tools", column({}, {level("n")}));
        page.frame();
        expect(page.rt.act(page.rt.find("tools/n"), "set_value", person).exit_code() == 0);
        expect(eq(ask(protocol, "agent:ada"), std::string(R"([{"what":"act","node":"tools/n","action":"set_value","value":3}])")));
        page.press("main/save");
        page.frame({Page::pointer(PointerKind::move, {470, 310})});
        (void)ask(protocol, "agent:ada");
        page.rt.focus(page.rt.find("main/save"));
        page.frame({InputEvent{TextEvent{"a secret"}}});
        const std::string typed = ask(protocol, "agent:ada");
        expect(typed.contains(R"("what":"type","node":"main/save","chars":8)") && !typed.contains("secret")) << typed;
    };

    "`wait` with `person` answers when the person has done something, and with `q` whichever comes first"_test = [] {
        Page page;
        agent::Protocol protocol(page.rt);
        (void)ask(protocol, "agent:ada");
        std::vector<Value> answer;
        protocol.request(R"({"op":"wait","person":true,"timeout":30,"actor":"agent:ada"})", [&](std::string_view record) { answer.push_back(parse_json(record).value()); });
        page.frame();
        protocol.poll();
        expect(answer.empty()) << "nothing done yet";
        // A pointer at rest is not doing something.
        page.frame({Page::pointer(PointerKind::move, page.middle("main/words"))});
        page.frame({}, 5.0);
        protocol.poll();
        expect(answer.empty());
        page.press("main/stop");
        protocol.poll();
        expect(fatal(answer.size() == 2u)) << (answer.empty() ? std::string() : answer.back().json());
        expect(answer[0].get("data")->get("by")->as_string() == "person" && answer[1].get("exitCode")->as_int() == 0);
        expect(said(answer, "unanswered").contains("main/stop")) << answer[1].json();
        // Done before the wait came: told at once.
        page.press("main/save");
        const auto at_once = talk(protocol, R"({"op":"wait","person":true,"actor":"agent:ada"})");
        expect(at_once.size() == 2u && said(at_once).contains("main/save"));
        // With a condition: whichever comes first.
        const auto by_q = talk(protocol, R"({"op":"wait","person":true,"q":{"id":"main/save"},"actor":"agent:ada"})");
        expect(by_q.size() == 2u && by_q[0].get("data")->get("by")->as_string() == "q" && said(by_q).empty()) << by_q[0].json();
        std::vector<Value> timed;
        protocol.request(R"({"op":"wait","person":true,"timeout":0,"actor":"agent:ada"})", [&](std::string_view record) { timed.push_back(parse_json(record).value()); });
        protocol.poll();
        expect(timed.size() == 2u && timed[0].get("code")->as_string() == "timeout" && timed[1].get("exitCode")->as_int() == 3)
            << (timed.empty() ? std::string() : timed[0].json());
    };

    "who may: at once in development; outside it once the person said yes; never once they turned it off (`agents.watch`)"_test = [] {
        Page page(AgentMode::dual_user);
        agent::Protocol protocol(page.rt);
        const auto described = [&] { return talk(protocol, R"({"op":"describe","actor":"agent:ada"})")[0].get("data")->get("person")->json(); };
        page.press("main/save");
        expect(eq(ask(protocol, "agent:ada"), std::string())) << "nothing of it is said";
        expect(described().contains(R"("told":false)") && described().contains("answer")) << described();
        const auto asked = talk(protocol, R"({"op":"wait","person":true,"actor":"agent:ada"})");
        expect(asked.size() == 2u && asked[0].get("code")->as_string() == "needs-answer" && asked[1].get("exitCode")->as_int() == 2 && said(asked).empty())
            << asked[0].json();
        const auto yes = talk(protocol, R"({"op":"wait","person":true,"answer":"yes","actor":"agent:ada"})");
        expect(said(yes).contains("main/save")) << (yes.empty() ? std::string() : yes.back().json());
        expect(described().contains(R"("told":true)")) << described();
        page.press("main/save");
        expect(ask(protocol, "agent:ada").contains("main/save")) << "for the rest of the session";

        // The person's alone: no agent turns it on or off (S-10).
        const auto theirs = talk(protocol, R"({"op":"invoke","verb":"agents.watch","args":{"on":true},"actor":"agent:ada"})");
        expect(!theirs.empty() && theirs.back().get("exitCode")->as_int() != 0) << theirs.back().json();
        Invocation off;
        off.args = Value{}.set("on", false);
        expect(page.rt.invoke("agents.watch", off).exit_code() == 0);
        page.press("main/save");
        expect(eq(ask(protocol, "agent:ada"), std::string()));
        expect(described().contains(R"("watched":false)")) << described();
        const auto refused = talk(protocol, R"({"op":"wait","person":true,"answer":"yes","actor":"agent:ada"})");
        expect(refused[0].get("code")->as_string() == "refused") << refused[0].json();
        const auto timeline = talk(protocol, R"({"op":"timeline","answer":"yes","actor":"agent:ada"})");
        expect(timeline.back().get("exitCode")->as_int() == 1 && !timeline[0].json().contains("person:user")) << timeline[0].json();
        Invocation on;
        on.args = Value{}.set("on", true);
        expect(page.rt.invoke("agents.watch", on).exit_code() == 0);
        expect(eq(ask(protocol, "agent:ada"), std::string())) << "what was done meanwhile is told to no one";
        page.press("main/save");
        expect(ask(protocol, "agent:ada").contains("main/save"));
    };

    "the kernel's requests say it as well, once"_test = [] {
        Page page;
        agent::ProcessSession session(page.rt, {});
        const auto ask_kernel = [&](std::string_view line) {
            std::vector<Value> out;
            session.request(line, [&](std::string_view record) { out.push_back(parse_json(record).value()); });
            return out;
        };
        page.press("main/save");
        const auto subjects = ask_kernel(R"({"op":"subjects","actor":"agent:ada"})");
        expect(said(subjects).contains("main/save")) << (subjects.empty() ? std::string() : subjects.back().json());
        expect(eq(said(ask_kernel(R"({"op":"ui.snapshot","depth":0,"actor":"agent:ada"})")), std::string()));
        page.press("main/save");
        const auto whole = ask_kernel(R"({"op":"ui.changes","actor":"agent:ada"})");
        expect(said(whole).contains("main/save")) << (whole.empty() ? std::string() : whole.back().json());
    };
}};
