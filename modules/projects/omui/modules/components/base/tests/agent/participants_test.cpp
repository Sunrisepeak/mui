// Three participants at once (D-419): the person drags a slider with the system's devices, an agent types into a text
// box and another drags a second slider, each through its own `input` — every result as when done alone, and the
// person's focus where they left it. And what one asks of a control another uses.
import std;
import omui.agent;
import omui.ui.base;
import meng.agent;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {

std::vector<Value> ask(agent::Protocol& protocol, std::string_view request) {
    std::vector<Value> reply;
    protocol.request(request, [&](std::string_view line) { reply.push_back(parse_json(line).value()); });
    return reply;
}

// Every record of a reply, the error's among them.
std::string whole(const std::vector<Value>& reply) {
    std::string out;
    for (const Value& record : reply) out += record.json() + "\n";
    return out;
}

// The page: a slider, a text box, a second slider; the application's window in development.
struct Page {
    std::shared_ptr<AgentAccess> access = std::make_shared<AgentAccess>();
    Runtime                      rt{RuntimeOptions{.size = {420, 240}, .stages = Stages::layout, .access = access}};
    Signal<double>               volume{10.0}, pan{10.0};
    Signal<std::string>          name{std::string()};
    agent::Protocol              ada{rt, {.input = true}}, bo{rt, {.input = true}};
    std::string                  turn;
    double                       now = 0;
    Page() {
        register_base_components();
        access->set_policy({.mode = AgentMode::development});
        rt.mount("main", column({.padding = 10, .gap = 20}, {slider({.id = "volume", .value = volume, .width = 200}), text_box({.id = "name", .label = "Name", .text = name}),
                                                             slider({.id = "pan", .value = pan, .width = 200})}));
        (void)rt.frame({seconds(0), {}});
    }
    Point along(std::string_view path, float share) {
        const Rect box = rt.screen_bounds(rt.find(path));
        return {box.x + box.width * share, box.center().y};
    }
    // One frame: the person's events of it (the system's devices), then one agent's frame, then what each is owed.
    void frame(std::vector<InputEvent> person) {
        const std::size_t mine = person.size();
        const std::array<agent::Protocol*, 2> both{&ada, &bo};
        auto given = agent::Protocol::take_input(both, turn);
        std::array<InputAttribution, 1> theirs;
        FrameInput in;
        in.time = seconds(now += 0.016);
        in.events = std::move(person);
        if (given) in.events.insert(in.events.end(), given->events.begin(), given->events.end());
        if (given && in.events.size() > mine) {
            theirs[0] = {mine, in.events.size(), given->actor, given->session, given->from};
            in.attribution = theirs;
        }
        (void)rt.frame(in);
        ada.poll();
        bo.poll();
    }
    void settle() {
        for (int i = 0; i < 400 && (ada.queued() || bo.queued()); ++i) frame({});
        frame({});
    }
};

std::vector<std::vector<InputEvent>> drag_of(Point from, Point to) {
    auto at = [](PointerKind kind, Point p, std::uint32_t held) {
        PointerEvent e;
        e.kind = kind;
        e.position = p;
        e.button = kind == PointerKind::move ? MouseButton::none : MouseButton::left;
        e.buttons = held;
        return InputEvent{e};
    };
    std::vector<std::vector<InputEvent>> out{{at(PointerKind::move, from, 0), at(PointerKind::down, from, 1)}};
    for (int i = 1; i <= 10; ++i) out.push_back({at(PointerKind::move, {from.x + (to.x - from.x) * static_cast<float>(i) / 10, from.y}, 1)});
    out.push_back({at(PointerKind::up, to, 0)});
    return out;
}

std::string ada_types() {
    return R"({"op":"input","actor":"agent:ada","events":[{"type":"click","node":"main/name"},{"type":"text","text":"hel"},{"type":"wait","frames":3},{"type":"text","text":"lo"}]})";
}

std::string bo_drags(Point from, Point to) {
    return std::format(R"({{"op":"input","actor":"agent:bo","events":[{{"type":"drag","from":[{},{}],"to":[{},{}]}}]}})", from.x, from.y, to.x, to.y);
}

int exit_of(const std::vector<Value>& reply) {
    return reply.empty() || !reply.back().get("exitCode") ? -100 : static_cast<int>(reply.back().get("exitCode")->as_int());
}

struct Outcome {
    double      volume = 0, pan = 0;
    std::string name;
};

// Each of the three, or all at once.
Outcome run(bool person, bool typing, bool dragging) {
    Page page;
    const auto own = drag_of(page.along("main/volume", 0.1f), page.along("main/volume", 0.8f));
    std::vector<Value> ada_said, bo_said;
    if (typing) page.ada.request(ada_types(), [&](std::string_view line) { ada_said.push_back(parse_json(line).value()); });
    if (dragging)
        page.bo.request(bo_drags(page.along("main/pan", 0.1f), page.along("main/pan", 0.6f)), [&](std::string_view line) { bo_said.push_back(parse_json(line).value()); });
    if (person)
        for (const auto& events : own) page.frame(events);
    page.settle();
    if (typing) expect(exit_of(ada_said) == 0) << (ada_said.empty() ? std::string("no reply") : ada_said.back().json());
    if (dragging) expect(exit_of(bo_said) == 0) << (bo_said.empty() ? std::string("no reply") : bo_said.back().json());
    return {page.volume.peek(), page.pan.peek(), page.name.peek()};
}

}  // namespace

static UTest cases{"agent.participants", [] {
    "a take-over said before a request began is not about it: the next request runs whole"_test = [] {
        Page page;
        std::vector<Value> first, second;
        page.ada.request(ada_types(), [&](std::string_view line) { first.push_back(parse_json(line).value()); });
        page.settle();
        expect(exit_of(first) == 0) << whole(first);
        // The person clicks where ada typed just now: it is taken over, and ada is owed that word.
        const Point name = page.along("main/name", 0.5f);
        for (const auto& events : drag_of(name, name)) page.frame(events);
        const Point from = page.along("main/pan", 0.1f), to = page.along("main/pan", 0.6f);
        page.ada.request(std::format(R"({{"op":"input","actor":"agent:ada","events":[{{"type":"drag","from":[{},{}],"to":[{},{}]}}]}})", from.x, from.y, to.x, to.y),
                         [&](std::string_view line) { second.push_back(parse_json(line).value()); });
        page.settle();
        expect(exit_of(second) == 0 && page.pan.peek() > 50) << whole(second) << " pan " << page.pan.peek();
    };

    "a person drags a slider while one agent types and another drags a second slider: each result as alone"_test = [] {
        const Outcome alone_person = run(true, false, false), alone_ada = run(false, true, false), alone_bo = run(false, false, true);
        const Outcome together = run(true, true, true);
        expect(alone_person.volume > 70 && alone_ada.name == "hello" && alone_bo.pan > 50) << alone_person.volume << " " << alone_ada.name << " " << alone_bo.pan;
        expect(together.volume == alone_person.volume && together.name == alone_ada.name && together.pan == alone_bo.pan)
            << std::format("{} {} {}", together.volume, together.name, together.pan);
    };

    "an agent's input on what the person drags answers conflict, with who and when to try again, and changes nothing"_test = [] {
        Page page;
        const auto own = drag_of(page.along("main/volume", 0.1f), page.along("main/volume", 0.8f));
        page.frame(own[0]);
        page.frame(own[1]);
        std::vector<Value> said;
        const Point there = page.along("main/volume", 0.5f);
        page.bo.request(bo_drags(there, page.along("main/volume", 0.0f)), [&](std::string_view line) { said.push_back(parse_json(line).value()); });
        for (int i = 0; i < 20; ++i) page.frame({});
        for (std::size_t i = 2; i < own.size(); ++i) page.frame(own[i]);
        expect(exit_of(said) == 1) << (said.empty() ? std::string("no reply") : said.back().json());
        expect(whole(said).contains("conflict") && whole(said).contains("person:user") && whole(said).contains("retry_after")) << whole(said);
        expect(page.volume.peek() > 70) << page.volume.peek();
    };

    "input as the system's devices is for development; an agent's own needs no more than input does"_test = [] {
        Page page;
        const std::string request = R"({"op":"input","device":"system","events":[{"type":"move","x":20,"y":20}]})";
        std::vector<Value> allowed;
        page.ada.request(request, [&](std::string_view line) { allowed.push_back(parse_json(line).value()); });
        page.settle();
        const auto here = page.rt.pointers_and_focuses();
        expect(exit_of(allowed) != 1 && !here.empty() && here.front().pointer && here.front().pointer->x == 20) << "the person's pointer, moved by the test";
        page.access->set_policy({.mode = AgentMode::dual_user});
        agent::Protocol other(page.rt, {.input = true});
        const auto refused = ask(other, request);
        expect(exit_of(refused) == 1 && whole(refused).contains("development")) << whole(refused);
        const auto wrong = ask(other, R"({"op":"input","device":"mouse","events":[{"type":"move","x":1,"y":1}]})");
        expect(exit_of(wrong) != 0);
    };

    "where one is, over the endpoint: said by the agent the request names, a person not named over it"_test = [] {
        Page page;
        agent::ProcessSession session(page.rt, {.input = true});
        const auto say = [&](std::string_view request) {
            std::string out;
            session.request(request, [&](std::string_view record) { out += std::string(record) + "\n"; });
            return out;
        };
        (void)say(R"({"op":"select","actor":"agent:ada","subject":"ui","at":"main/name"})");
        expect(say(R"({"op":"point","actor":"person:alice","subject":"ui","at":"main/pan"})").contains("refused"));
        const auto* book = page.rt.kernel_books().presence.get();
        expect(fatal(book->of("agent:ada") != nullptr)) << say(R"({"op":"presence"})");
        expect(eq(book->of("agent:ada")->selection.size(), std::size_t{1}));
        expect(!book->of("person:alice")) << "not written by naming them";
    };
}};
