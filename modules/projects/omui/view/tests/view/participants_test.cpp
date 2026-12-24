// Participants (D-419): each one's pointer and focus in a window — and, first, what one participant's input does:
// captures inside one another, a gesture taken away, focus under overlays that hold it.
import std;
import meng.agent;
import omui.view;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {

// A handle dragged: it takes the pointer at a press (itself, or what was pressed inside it), counts how far it went,
// and puts back what it was when the gesture is taken away. `hears` is every pointer event that reached it.
struct Grip {
    static constexpr std::string_view name = "participants-grip";

    float                    value = 0;  // moved by the drag
    float                    before = 0, from = 0;
    bool                     dragging = false;
    int                      committed = 0, cancelled = 0, activations = 0;
    std::vector<std::string> hears;

    bool on_event(EventContext& ctx, const InputEvent& e) {
        const auto* p = std::get_if<PointerEvent>(&e);
        if (!p) return false;
        constexpr std::array words{"down", "up", "move", "enter", "leave", "cancel"};
        hears.push_back(words[static_cast<std::size_t>(p->kind)]);
        if (p->kind == PointerKind::down) {
            before = value;
            from = p->position.x;
            dragging = true;
            ctx.services.capture_pointer(ctx.node);
            return true;
        }
        if (!dragging) return false;
        if (p->kind == PointerKind::move) value = before + (p->position.x - from);
        if (p->kind == PointerKind::up) dragging = false, ++committed, ctx.services.release_pointer();
        if (p->kind == PointerKind::cancel) value = before, dragging = false, ++cancelled, ctx.services.release_pointer();
        return true;
    }
};

// An overlay with two buttons: modal (focus kept inside, a press outside goes no further) or not (a press outside
// dismisses it and goes on).
template <bool modal>
struct Sheet {
    static constexpr std::string_view name = modal ? "participants-sheet-modal" : "participants-sheet";
    static constexpr bool overlay = true;
    int dismissed = 0;
    Placement placement() const { return {.side = Placement::Side::center, .offset = 0, .modal = modal, .light_dismiss = true}; }
    void semantics(SemanticsContext&, spec::SemanticNode& node) const { node.actions.push_back({"dismiss", Effect::reversible, {}, {}, {}}); }
    ActResult act(ActContext&, std::string_view action) {
        if (action != "dismiss") return ActResult::fail("only dismiss");
        ++dismissed;
        return {};
    }
};

// What of the pointer's own events (not its coming and going) reached a grip.
std::vector<std::string> pressed_or_moved(const std::vector<std::string>& hears) {
    std::vector<std::string> out;
    for (const std::string& one : hears)
        if (one != "enter" && one != "leave") out.push_back(one);
    return out;
}

InputEvent at(PointerKind kind, float x, float y, MouseButton b = MouseButton::left) {
    PointerEvent e;
    e.kind = kind;
    e.position = {x, y};
    e.button = kind == PointerKind::move ? MouseButton::none : b;
    return e;
}

InputEvent key(Key k, Modifiers mods = {}) {
    KeyEvent e;
    e.key = k;
    e.mods = mods;
    return e;
}

void give(Runtime& rt, std::vector<InputEvent> events) { (void)rt.frame({std::nullopt, std::move(events)}); }

Element grip(std::string id, float width, float height, std::vector<Element> children = {}) {
    Element e;
    e.type = &component_type<Grip>();
    e.id = std::move(id);
    e.prop("width", Source(Value(static_cast<double>(width)))).prop("height", Source(Value(static_cast<double>(height))));
    e.children = std::move(children);
    return e;
}

Grip& grip_at(Runtime& rt, std::string_view path) {
    Grip* g = rt.component<Grip>(rt.find(path));
    expect(fatal(g != nullptr)) << std::string(path);
    return *g;
}

Element button(std::string id, int* presses) {
    return box({.id = std::move(id), .width = 60, .height = 20, .on = {{"press", [presses](const Value&) { ++*presses; }}}});
}

// A window of one button, and a sheet over it while `open`.
template <bool modal>
Element sheeted(Signal<bool> open, int* below, int* first, int* second) {
    // The sheet opens from the holder: a press inside the holder keeps it, anywhere else is outside it.
    return column({.id = "page"}, {button("below", below), box({.id = "holder", .width = 10, .height = 10}, {when([open] { return open.get(); }, [first, second] {
        Element sheet;
        sheet.type = &component_type<Sheet<modal>>();
        sheet.id = "sheet";
        sheet.prop("width", Source(Value(120.0))).prop("height", Source(Value(60.0)));
        sheet.children = {button("first", first), button("second", second)};
        return sheet;
    })})});
}

}  // namespace

static UTest cases{"view.participants", [] {
    "captures inside one another: the inner keeps its drag, the outer takes what the inner lets through"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        int pressed = 0;
        rt.mount("main", column({.id = "page"}, {grip("outer", 200, 100, {grip("inner", 80, 40), button("plain", &pressed)})}));
        (void)rt.frame({seconds(0), {}});
        Grip& outer = grip_at(rt, "main/outer");
        Grip& inner = grip_at(rt, "main/outer/inner");
        // On the inner: it handles the press, so the outer never hears of the drag, wherever the pointer goes.
        const Point in = rt.screen_bounds(rt.find("main/outer/inner")).center();
        give(rt, {at(PointerKind::down, in.x, in.y), at(PointerKind::move, in.x + 250, in.y + 150)});
        expect(inner.value == 250 && outer.value == 0 && pressed_or_moved(outer.hears).empty()) << inner.value;
        give(rt, {at(PointerKind::up, in.x + 250, in.y + 150)});
        expect(inner.committed == 1 && outer.committed == 0);
        // On a child that takes nothing: the press bubbles to the outer, which takes the pointer itself — the moves
        // are its, not the child's, and the child is not activated by the release over it (the drag travelled).
        inner.hears.clear(), outer.hears.clear();
        const Point on = rt.screen_bounds(rt.find("main/outer/plain")).center();
        give(rt, {at(PointerKind::down, on.x, on.y), at(PointerKind::move, on.x + 30, on.y), at(PointerKind::up, on.x + 30, on.y)});
        expect(outer.value == 30 && outer.committed == 1 && pressed_or_moved(inner.hears).empty()) << outer.value;
        expect(pressed == 0) << "the outer's drag, not the button's press";
    };

    "a gesture taken away (cancel): what holds it is told and puts it back, nothing is activated"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        int pressed = 0;
        rt.mount("main", column({.id = "page"}, {grip("handle", 100, 40), button("save", &pressed)}));
        (void)rt.frame({seconds(0), {}});
        Grip& handle = grip_at(rt, "main/handle");
        give(rt, {at(PointerKind::down, 10, 10), at(PointerKind::move, 60, 10)});
        expect(handle.value == 50 && rt.pointer_gesture().has_value());
        give(rt, {at(PointerKind::cancel, 60, 10)});
        expect(handle.value == 0 && handle.cancelled == 1 && !rt.pointer_gesture().has_value()) << handle.value;
        give(rt, {at(PointerKind::move, 90, 10)});
        expect(handle.value == 0) << "no drag goes on after it";
        // A button pressed and taken away is neither pressed nor activated.
        const Point save = rt.screen_bounds(rt.find("main/save")).center();
        give(rt, {at(PointerKind::down, save.x, save.y)});
        expect(rt.state(rt.find("main/save")).pressed);
        give(rt, {at(PointerKind::cancel, save.x, save.y), at(PointerKind::up, save.x, save.y)});
        expect(!rt.state(rt.find("main/save")).pressed && pressed == 0);
    };

    "the window losing focus lets go of what is pressed and held"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        int pressed = 0;
        rt.mount("main", column({.id = "page"}, {button("save", &pressed)}));
        (void)rt.frame({seconds(0), {}});
        give(rt, {at(PointerKind::down, 10, 10)});
        expect(rt.state(rt.find("main/save")).pressed);
        give(rt, {InputEvent(FocusEvent{false}), at(PointerKind::up, 10, 10)});
        expect(!rt.state(rt.find("main/save")).pressed && pressed == 0);
    };

    "what holds a press or focus goes: nothing is left pointing at it"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        Signal<bool> shown{true};
        rt.mount("main", column({.id = "page"}, {when([shown] { return shown.get(); }, [] { return grip("handle", 100, 40); })}));
        (void)rt.frame({seconds(0), {}});
        give(rt, {at(PointerKind::down, 10, 10)});
        expect(rt.focused() == NodeId{} && rt.pointer_gesture().has_value());
        shown.set(false);
        (void)rt.frame({});
        give(rt, {at(PointerKind::move, 40, 10), at(PointerKind::up, 40, 10)});
        expect(!rt.valid(rt.find("main/handle")));
    };

    "a modal overlay takes the focus, keeps Tab inside and gives the focus back; a press outside dismisses it and goes no further"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        Signal<bool> open{false};
        int below = 0, first = 0, second = 0;
        rt.mount("main", sheeted<true>(open, &below, &first, &second));
        (void)rt.frame({seconds(0), {}});
        give(rt, {key(Key::tab)});
        expect(rt.path(rt.focused()) == "main/below") << rt.path(rt.focused());
        open.set(true);
        (void)rt.frame({});
        expect(rt.path(rt.focused()) == "main/holder/sheet/first") << rt.path(rt.focused());
        give(rt, {key(Key::tab)});
        give(rt, {key(Key::tab)});
        expect(rt.path(rt.focused()) == "main/holder/sheet/first") << "Tab wraps inside: " + rt.path(rt.focused());
        give(rt, {at(PointerKind::down, 10, 10), at(PointerKind::up, 10, 10)});
        const Sheet<true>* sheet = rt.component<Sheet<true>>(rt.find("main/holder/sheet"));
        expect(fatal(sheet != nullptr));
        expect(sheet->dismissed == 1 && below == 0) << sheet->dismissed;
        open.set(false);
        (void)rt.frame({});
        expect(rt.path(rt.focused()) == "main/below") << rt.path(rt.focused());
    };

    "an overlay that is not modal: a press outside dismisses it and goes on to what it landed on"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        Signal<bool> open{true};
        int below = 0, first = 0, second = 0;
        rt.mount("main", sheeted<false>(open, &below, &first, &second));
        (void)rt.frame({seconds(0), {}});
        give(rt, {at(PointerKind::down, 10, 10), at(PointerKind::up, 10, 10)});
        const Sheet<false>* sheet = rt.component<Sheet<false>>(rt.find("main/holder/sheet"));
        expect(fatal(sheet != nullptr));
        expect(sheet->dismissed == 1 && below == 1) << sheet->dismissed;
    };
}};

// ── several participants (D-419) ──

namespace {

const Actor ada{"agent", "ada", {}}, bo{"agent", "bo", {}};

// Events an actor gives by its own virtual devices: its own pointer and focus.
void from(Runtime& rt, const Actor& who, std::vector<InputEvent> events, std::optional<seconds> at = {}) {
    const std::array<InputAttribution, 1> mine{{{0, events.size(), who, {}, InputFrom::virtual_devices}}};
    FrameInput in;
    in.time = at;
    in.events = std::move(events);
    in.attribution = mine;
    (void)rt.frame(in);
}

const PointerFocus* seen(const std::vector<PointerFocus>& all, const Actor& who) {
    for (const PointerFocus& one : all)
        if (!one.system && one.actor.name == who.name) return &one;
    return nullptr;
}

// A window of two handles side by side and a button below them, with a field (keys go to it) beside.
struct Field {
    static constexpr std::string_view name = "participants-field";
    static constexpr bool focusable = true;
    std::string text;
    bool on_event(EventContext&, const InputEvent& e) {
        if (const auto* t = std::get_if<TextEvent>(&e)) {
            text += t->text;
            return true;
        }
        return false;
    }
    void semantics(SemanticsContext&, spec::SemanticNode& node) const { node.role = Role::text_box; }
};

Element field(std::string id) {
    Element e;
    e.type = &component_type<Field>();
    e.id = std::move(id);
    e.prop("width", Source(Value(80.0))).prop("height", Source(Value(20.0)));
    return e;
}

// Counts how often it is drawn.
struct Watcher {
    static constexpr std::string_view name = "participants-watcher";
    mutable int drawn = 0;
    void paint(PaintContext&) const { ++drawn; }
};

// Watches the person's pointer, and is drawn again as it goes to the other side of the window alone.
struct Sided {
    static constexpr std::string_view name = "participants-sided";
    Services* services = nullptr;
    NodeId node;
    bool right = false;
    int told = 0;
    mutable int drawn = 0;
    void mount(Services& given, NodeId id) { services = &given, node = id, given.watch_pointer(id); }
    void pointer_moved() {
        ++told;
        const std::optional<Point> at = services->pointer();
        if (const bool now = at ? at->x > 120 : right; now != right) right = now, services->invalidate_paint(node);
    }
    void paint(PaintContext&) const { ++drawn; }
};

// A question in a modal: an irreversible "delete" first and a "keep" beside it, a field where asked; Escape dismisses it.
struct Question {
    static constexpr std::string_view name = "participants-question";
    static constexpr bool overlay = true;
    int dismissed = 0;
    Placement placement() const { return {.side = Placement::Side::center, .offset = 0, .modal = true, .light_dismiss = false}; }
    bool on_event(EventContext&, const InputEvent& e) {
        const auto* k = std::get_if<KeyEvent>(&e);
        if (!k || k->kind != KeyKind::down || k->key != Key::escape) return false;
        ++dismissed;
        return true;
    }
};

// A window of a field and a button, and a question over them while `open`.
struct Asked {
    Runtime      rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
    Signal<bool> open{false};
    int          below = 0, deleted = 0, kept = 0;
    Asked() {
        rt.mount("main", column({.id = "page"}, {field("note"), button("below", &below), box({.id = "holder", .width = 10, .height = 10}, {when([this] { return open.get(); }, [this] {
            Element question;
            question.type = &component_type<Question>();
            question.id = "question";
            question.prop("width", Source(Value(140.0))).prop("height", Source(Value(80.0)));
            Element destroy = button("delete", &deleted);
            destroy.prop("effect", Source(Value("irreversible")));
            question.children = {std::move(destroy), button("keep", &kept), field("reason")};
            return question;
        })})}));
        expect(fatal(rt.verbs()
                         .add({.name = "question.ask", .effect = Effect::read},
                              [this](const Value&) -> VerbResult {
                                  open.set(true);
                                  return Value{};
                              })
                         .has_value()));
        (void)rt.frame({seconds(0), {}});
    }
    void asked_by(const Actor& who) {
        Invocation call;
        call.actor = who;
        call.remote = true;
        expect(rt.invoke("question.ask", call).exit_code() == spec::exit_code::success);
        (void)rt.frame({});
    }
    // A press and release of a key, as the system's devices give them.
    void press(Key k, Modifiers mods = {}) {
        KeyEvent down, up;
        down.key = up.key = k;
        down.mods = up.mods = mods;
        up.kind = KeyKind::up;
        give(rt, {down, up});
    }
    void focus_of_the_person(std::string_view path) {
        const Point at_it = rt.screen_bounds(rt.find(path)).center();
        give(rt, {at(PointerKind::down, at_it.x, at_it.y), at(PointerKind::up, at_it.x, at_it.y)});
        expect(rt.path(rt.focused()) == path) << rt.path(rt.focused());
    }
    std::string focused() { return rt.path(rt.focused()); }
    std::string text(std::string_view path) { return rt.component<Field>(rt.find(path))->text; }
    Question*   question() { return rt.component<Question>(rt.find("main/holder/question")); }
};

// Items acted on without nodes of their own; it cannot say which of them a drag is on.
struct Shelf {
    static constexpr std::string_view name = "participants-shelf";
    std::vector<std::string> done;
    bool on_event(EventContext& ctx, const InputEvent& e) {
        const auto* p = std::get_if<PointerEvent>(&e);
        if (!p) return false;
        if (p->kind == PointerKind::down) ctx.services.capture_pointer(ctx.node);
        if (p->kind == PointerKind::up || p->kind == PointerKind::cancel) ctx.services.release_pointer();
        return p->kind != PointerKind::enter && p->kind != PointerKind::leave;
    }
    std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const {
        if (key != "one" && key != "two") return std::nullopt;
        spec::SemanticNode node;
        node.id = std::format("{}/{}", path, key);
        node.role = Role::option;
        node.name = std::string(key);
        node.actions.push_back({"activate", Effect::reversible, {}, {}, {}});
        return node;
    }
    std::vector<spec::SemanticNode> virtual_items(std::string_view path) const { return {*virtual_item(path, "one"), *virtual_item(path, "two")}; }
    ActResult act_item(ActContext&, std::string_view key, std::string_view) {
        done.emplace_back(key);
        return ActResult::done();
    }
};

struct Desk {
    Runtime rt{RuntimeOptions{.size = {400, 200}, .stages = Stages::layout}};
    int     presses = 0;
    Desk() {
        rt.mount("main", column({.id = "page", .gap = 10}, {row({.id = "handles", .gap = 40}, {grip("left", 100, 40), grip("right", 100, 40)}),
                                                            row({.id = "below", .gap = 40}, {button("save", &presses), field("note"), field("other")})}));
        (void)rt.frame({seconds(0), {}});
    }
    Point centre(std::string_view path) { return rt.screen_bounds(rt.find(path)).center(); }
    Grip& left() { return grip_at(rt, "main/handles/left"); }
    Grip& right() { return grip_at(rt, "main/handles/right"); }
    NodeState state(std::string_view path) { return rt.state(rt.find(path)); }
    // Down, then moved by `by`.
    static std::vector<InputEvent> grab(Point p, float by) {
        return {at(PointerKind::move, p.x, p.y), at(PointerKind::down, p.x, p.y), at(PointerKind::move, p.x + by, p.y)};
    }
};

}  // namespace

static UTest several{"view.participants.several", [] {
    "a person drags, one agent types, another drags: each as alone, the person's focus and hover untouched"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left"), right = w.centre("main/handles/right"), note = w.centre("main/below/note");
        give(w.rt, {key(Key::tab)});  // the person's focus: the button
        give(w.rt, Desk::grab(left, 30));
        const NodeId mine = w.rt.focused();
        from(w.rt, ada, {at(PointerKind::move, note.x, note.y), at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y), TextEvent{"hello"}});
        from(w.rt, bo, Desk::grab(right, 55));
        give(w.rt, {at(PointerKind::move, left.x + 60, left.y), at(PointerKind::up, left.x + 60, left.y)});
        from(w.rt, bo, {at(PointerKind::up, right.x + 55, right.y)});
        expect(w.left().value == 60 && w.right().value == 55 && w.left().committed == 1 && w.right().committed == 1)
            << std::format("{} {}", w.left().value, w.right().value);
        expect(w.rt.component<Field>(w.rt.find("main/below/note"))->text == "hello");
        expect(w.rt.focused() == mine) << "the person's focus stays where it was";
        expect(w.state("main/below/note").focused && !w.state("main/below/note").focus_visible) << "the agent's focus: stated, no ring of the control's";
        const auto all = w.rt.pointers_and_focuses();
        expect(fatal(all.size() == 3 && all[0].system)) << all.size();
        expect(seen(all, ada)->focus == w.rt.find("main/below/note") && seen(all, bo)->pointer.has_value());
        expect(all[0].pointer && all[0].pointer->x == left.x + 60) << "the person's pointer where they left it";
    };

    "hover, press and focus are the union: one leaving does not clear another's"_test = [] {
        Desk w;
        const Point save = w.centre("main/below/save");
        from(w.rt, ada, {at(PointerKind::move, save.x, save.y)});
        expect(w.state("main/below/save").hovered);
        give(w.rt, {at(PointerKind::move, save.x, save.y)});
        give(w.rt, {at(PointerKind::move, 390, 190)});
        expect(w.state("main/below/save").hovered) << "the agent's pointer is still there";
        from(w.rt, ada, {at(PointerKind::move, 390, 190)});
        expect(!w.state("main/below/save").hovered);
        from(w.rt, ada, {at(PointerKind::move, save.x, save.y), at(PointerKind::down, save.x, save.y)});
        expect(w.state("main/below/save").pressed) << "an agent's press shows";
        from(w.rt, ada, {at(PointerKind::up, save.x, save.y)});
        expect(!w.state("main/below/save").pressed && w.presses == 1);
    };

    "idle for a minute, or its session ended, a participant goes: what it dragged is put back"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left");
        from(w.rt, ada, Desk::grab(left, 40), seconds(1));
        expect(w.left().value == 40);
        (void)w.rt.frame({seconds(59), {}});
        expect(w.left().value == 40 && w.rt.pointers_and_focuses().size() == 2);
        (void)w.rt.frame({seconds(62), {}});
        expect(w.left().value == 0 && w.left().cancelled == 1 && w.rt.pointers_and_focuses().size() == 1) << w.left().value;
        expect(!w.state("main/handles/left").hovered && !w.state("main/handles/left").pressed);

        auto access = std::make_shared<AgentAccess>();
        access->set_policy({.mode = AgentMode::development});
        const auto session = access->open_session();
        w.rt.set_agent_access(access);
        std::vector<InputEvent> events = Desk::grab(left, 25);
        const std::array<InputAttribution, 1> mine{{{0, events.size(), bo, session, InputFrom::virtual_devices}}};
        (void)w.rt.frame({.time = seconds(63), .events = events, .attribution = mine});
        expect(w.left().value == 25);
        expect(access->revoke_session(*session));
        (void)w.rt.frame({seconds(64), {}});
        expect(w.left().value == 0 && w.rt.pointers_and_focuses().size() == 1) << w.left().value;
    };

    "one control, one participant: what another does there waits (conflict), passing over changes nothing"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left");
        // The person's: an agent's press is refused, and told who holds it, what they do, how long to wait.
        give(w.rt, Desk::grab(left, 30));
        from(w.rt, ada, {at(PointerKind::move, left.x, left.y), at(PointerKind::down, left.x, left.y), at(PointerKind::move, left.x - 50, left.y)});
        expect(w.left().value == 30) << "the agent's moves do not reach it: " << w.left().value;
        auto told = w.rt.take_input_notices(ada);
        expect(fatal(told.size() == 1));
        expect(told[0].holder == "person:user" && told[0].doing == "dragging" && told[0].retry_after > 0 && !told[0].taken_over) << told[0].holder;
        give(w.rt, {at(PointerKind::up, left.x + 30, left.y)});
        from(w.rt, ada, {at(PointerKind::up, left.x, left.y)});
        // An agent's: another agent waits too.
        const Point right = w.centre("main/handles/right");
        from(w.rt, ada, Desk::grab(right, 20));
        from(w.rt, bo, {at(PointerKind::move, right.x, right.y), at(PointerKind::down, right.x, right.y), at(PointerKind::up, right.x, right.y)});
        expect(w.right().value == 20 && w.right().committed == 0) << w.right().value;
        told = w.rt.take_input_notices(bo);
        expect(fatal(told.size() == 1));
        expect(told[0].holder == "agent:ada");
        // Passing over it: no take-over by the person's pointer alone.
        give(w.rt, {at(PointerKind::move, right.x, right.y)});
        expect(w.right().value == 20 && w.right().cancelled == 0);
    };

    "a person takes over what an agent holds: its gesture is cancelled first, then theirs goes on"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left");
        from(w.rt, ada, Desk::grab(left, 40));
        expect(w.left().value == 40);
        give(w.rt, Desk::grab(left, 15));
        expect(w.left().cancelled == 1 && w.left().value == 15) << std::format("from what it was before the gesture, then the person's: {}", w.left().value);
        const auto told = w.rt.take_input_notices(ada);
        expect(fatal(told.size() == 1));
        expect(told[0].taken_over && told[0].holder == "person:user");
        from(w.rt, ada, {at(PointerKind::move, left.x + 90, left.y)});
        expect(w.left().value == 15) << "the agent's drag is over";
    };

    "typing holds a control for a second: another's keys and presses there wait, the person's go through"_test = [] {
        Desk w;
        const Point note = w.centre("main/below/note"), other = w.centre("main/below/other");
        from(w.rt, ada, {at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y), TextEvent{"a"}}, seconds(1));
        from(w.rt, bo, {at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y), TextEvent{"b"}}, seconds(1.2));
        expect(w.rt.component<Field>(w.rt.find("main/below/note"))->text == "a");
        expect(!w.rt.take_input_notices(bo).empty());
        // Another field is bo's to use at once.
        from(w.rt, bo, {at(PointerKind::down, other.x, other.y), at(PointerKind::up, other.x, other.y), TextEvent{"b"}}, seconds(1.3));
        expect(w.rt.component<Field>(w.rt.find("main/below/other"))->text == "b");
        // The person clicks into ada's: theirs.
        (void)w.rt.frame({seconds(1.4), {at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y), TextEvent{"p"}}});
        expect(w.rt.component<Field>(w.rt.find("main/below/note"))->text == "ap");
        // A second after ada typed (long after), bo may.
        from(w.rt, ada, {TextEvent{"x"}}, seconds(5));
    };

    "an action on a control another agent holds is refused (conflict); the holder's own goes through"_test = [] {
        Desk w;
        const Point save = w.centre("main/below/save");
        from(w.rt, ada, {at(PointerKind::move, save.x, save.y), at(PointerKind::down, save.x, save.y)});
        const auto act = [&](const Actor& who) {
            Invocation call;
            call.actor = who;
            call.remote = true;
            return w.rt.act(w.rt.find("main/below/save"), "activate", call).exit_code();
        };
        expect(act(bo) == std::optional<int>(1) && w.presses == 0) << "ada holds it";
        expect(act(ada) == std::optional<int>(0) && w.presses == 1) << "its own";
    };

    "what takes input is the control: a button on a surface that drags, a handle in a scroll area, two rows of one list"_test = [] {
        Runtime rt{RuntimeOptions{.size = {400, 300}, .stages = Stages::layout}};
        int inside = 0, first = 0, second = 0;
        rt.mount("main", column({.id = "page", .gap = 10}, {
            grip("surface", 200, 100, {button("tool", &inside)}),
            scroll({.id = "area", .width = 200, .height = 60}, {grip("handle", 100, 30), box({.id = "tall", .width = 10, .height = 200})}),
            column({.id = "list"}, {button("one", &first), button("two", &second)}),
        }));
        (void)rt.frame({seconds(0), {}});
        const auto centre = [&](std::string_view path) { return rt.screen_bounds(rt.find(path)).center(); };
        const auto click = [](Point p) { return std::vector<InputEvent>{at(PointerKind::move, p.x, p.y), at(PointerKind::down, p.x, p.y), at(PointerKind::up, p.x, p.y)}; };
        // A surface dragged holds what is on it: its button is inside it.
        const Point surface{rt.screen_bounds(rt.find("main/surface")).right() - 10, centre("main/surface").y};
        from(rt, ada, Desk::grab(surface, -5));
        from(rt, bo, click(centre("main/surface/tool")));
        expect(inside == 0 && !rt.take_input_notices(bo).empty()) << "the surface is ada's";
        from(rt, ada, {at(PointerKind::up, surface.x - 5, surface.y)});
        from(rt, bo, click(centre("main/surface/tool")));
        expect(inside == 1);
        // A handle in a scroll area: another's wheel would move it under the holder's pointer, so it waits.
        const Point handle = centre("main/area/handle");
        from(rt, ada, Desk::grab(handle, 10));
        WheelEvent wheel;
        wheel.position = {handle.x, handle.y + 20};
        wheel.delta = {0, 40};
        from(rt, bo, {wheel});
        expect(rt.scroll_offset(rt.find("main/area")).value_or(Point{}).y == 0 && !rt.take_input_notices(bo).empty());
        from(rt, ada, {at(PointerKind::up, handle.x + 10, handle.y)});
        // Two rows of one list: each its own control.
        from(rt, ada, {at(PointerKind::move, centre("main/list/one").x, centre("main/list/one").y),
                       at(PointerKind::down, centre("main/list/one").x, centre("main/list/one").y)});
        from(rt, bo, click(centre("main/list/two")));
        expect(second == 1 && first == 0);
    };

    "the window writes each one's pointer and focus into the kernel's presence: the node, the place in it, what they do"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left"), note = w.centre("main/below/note");
        const Rect box = w.rt.screen_bounds(w.rt.find("main/handles/left"));
        from(w.rt, ada, {at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y)}, seconds(1));
        from(w.rt, bo, Desk::grab(left, 30), seconds(2));
        const meng::agent::Presence* book = w.rt.presence();
        expect(fatal(book != nullptr));
        const meng::agent::Participant* one = book->of("agent:ada");
        const meng::agent::Participant* two = book->of("agent:bo");
        expect(fatal(one && two));
        expect(one->focus && one->focus->subject == "ui" && one->focus->at == "main/below/note");
        expect(two->pointer && two->pointer->target.at == "main/handles/left" && two->pointer->doing == "drag") << two->pointer->doing;
        expect(two->pointer->place.count == 2 && std::abs(two->pointer->place.at[0] - (left.x + 30 - box.x)) < 0.01) << two->pointer->place.at[0];
        const std::uint64_t revision = book->revision();
        (void)w.rt.frame({seconds(3), {}});
        expect(book->revision() == revision) << "nothing moved, nothing written";
        (void)w.rt.frame({seconds(100), {}});
        expect(!book->of("agent:ada") && !book->of("agent:bo")) << "gone with them";
    };

    "who follows presence is drawn again as another's pointer moves, and only then"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}}};
        Element watcher;
        watcher.type = &component_type<Watcher>();
        watcher.id = "watcher";
        watcher.prop("width", Source(Value(20.0))).prop("height", Source(Value(20.0)));
        rt.mount("main", column({.id = "page"}, {box({.id = "field", .width = 100, .height = 40}), std::move(watcher)}));
        (void)rt.frame({seconds(0), {}});
        const Watcher* seen = rt.component<Watcher>(rt.find("main/watcher"));
        expect(fatal(seen != nullptr));
        from(rt, ada, {at(PointerKind::move, 10, 10)});
        rt.follow_presence(rt.find("main/watcher"), true);
        (void)rt.frame({});
        const int before = seen->drawn;
        (void)rt.frame({});
        expect(seen->drawn == before) << "nothing moved";
        from(rt, ada, {at(PointerKind::move, 30, 10)});  // within the same box: no hover changes, the place does
        expect(seen->drawn > before) << seen->drawn;
        const meng::agent::Participant* one = rt.presence()->of("agent:ada");
        expect(one && one->pointer && one->pointer->target.at == "main/field" && one->pointer->place.at[0] == 30);
    };

    "an agent's action that focuses moves the agent's focus, never the person's: their next keystroke goes where they were typing"_test = [] {
        Desk w;
        const Point note = w.centre("main/below/note");
        const NodeId mine = w.rt.find("main/below/note"), other = w.rt.find("main/below/other");
        // An application's verb that focuses, at once and a moment later — as a component that opens something does.
        expect(fatal(w.rt.verbs()
                         .add({.name = "field.open", .effect = Effect::read},
                              [&](const Value&) -> VerbResult {
                                  w.rt.focus(other);
                                  (void)w.rt.after(seconds(0.1), [&] { w.rt.focus_visibly(other); });
                                  return Value{};
                              })
                         .has_value()));
        Invocation agent;
        agent.actor = ada;
        agent.remote = true;
        (void)w.rt.frame({seconds(1), {at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y), TextEvent{"ab"}}});
        expect(w.rt.act(other, "focus", agent).exit_code() == spec::exit_code::success);
        expect(w.rt.invoke("field.open", agent).exit_code() == spec::exit_code::success);
        (void)w.rt.frame({seconds(1.5), {}});
        expect(w.rt.focused() == mine) << "the person's focus where they left it";
        const auto all = w.rt.pointers_and_focuses();
        expect(fatal(seen(all, ada) != nullptr)) << "the agent is here by its focus alone";
        expect(seen(all, ada)->focus == other && !seen(all, ada)->pointer);
        expect(w.state("main/below/other").focused && !w.state("main/below/other").focus_visible) << "stated, the ring the person's alone";
        (void)w.rt.frame({seconds(1.6), {TextEvent{"c"}}});
        from(w.rt, ada, {TextEvent{"x"}}, seconds(3));
        expect(w.rt.component<Field>(mine)->text == "abc") << w.rt.component<Field>(mine)->text;
        expect(w.rt.component<Field>(other)->text == "x") << "the agent's own keys go where its action put its focus";
        // The person's own call of the same verb moves their focus, as ever.
        expect(w.rt.invoke("field.open").exit_code() == spec::exit_code::success && w.rt.focused() == other);
    };

    "a modal an agent opens takes the agent's focus into it and leaves the person's until they press a key, which only moves them in"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        Signal<bool> open{false};
        int below = 0, inside = 0, unused = 0;
        rt.mount("main", sheeted<true>(open, &below, &inside, &unused));
        expect(fatal(rt.verbs()
                         .add({.name = "sheet.open", .effect = Effect::read},
                              [&](const Value&) -> VerbResult {
                                  open.set(true);
                                  return Value{};
                              })
                         .has_value()));
        (void)rt.frame({seconds(0), {}});
        (void)rt.frame({seconds(1), {key(Key::tab)}});  // the person's focus: the button below
        const NodeId mine = rt.focused();
        Invocation agent;
        agent.actor = ada;
        agent.remote = true;
        expect(rt.invoke("sheet.open", agent).exit_code() == spec::exit_code::success);
        (void)rt.frame({seconds(2), {}});
        expect(rt.focused() == mine) << rt.path(rt.focused());
        const auto all = rt.pointers_and_focuses();
        expect(fatal(seen(all, ada) != nullptr));
        expect(rt.path(seen(all, ada)->focus) == "main/holder/sheet/first") << rt.path(seen(all, ada)->focus);
        // Their Enter does not press the button behind, nor anything in the dialog: it moves them into it.
        (void)rt.frame({seconds(2.1), {key(Key::enter)}});
        expect(below == 0 && inside == 0) << std::format("{} {}", below, inside);
        expect(rt.path(rt.focused()) == "main/holder/sheet/first") << rt.path(rt.focused());
        (void)rt.frame({seconds(2.2), {key(Key::enter)}});
        expect(below == 0 && inside == 1) << std::format("{} {}", below, inside);
        open.set(false);
        (void)rt.frame({seconds(3), {}});
        expect(rt.focused() == mine) << rt.path(rt.focused());
    };

    "a modal overlay is everyone's: another's keys go into it"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        Signal<bool> open{false};
        int below = 0, inside = 0, unused = 0;
        rt.mount("main", sheeted<true>(open, &below, &inside, &unused));
        (void)rt.frame({seconds(0), {}});
        from(rt, ada, {key(Key::tab)});
        open.set(true);
        (void)rt.frame({});
        from(rt, ada, {key(Key::enter)});
        expect(below == 0) << "not what is behind it";
    };
    "a dialog another opened takes no answer from the person's keys: the first moves them into it, past the destructive button, the next acts"_test = [] {
        for (const Key k : {Key::enter, Key::space, Key::tab, Key::down, Key::left, Key::delete_, Key::s}) {
            Asked w;
            (void)w.rt.frame({seconds(1), {key(Key::tab)}});  // the person's focus: the field
            w.press(Key::tab);
            expect(w.focused() == "main/below") << w.focused();
            w.asked_by(ada);
            expect(w.focused() == "main/below") << "left where it is until a key";
            w.press(k);
            expect(w.below == 0 && w.deleted == 0 && w.kept == 0) << std::format("nothing pressed by key {}", static_cast<int>(k));
            expect(w.focused() == "main/holder/question/keep") << std::format("key {}: {}", static_cast<int>(k), w.focused());
            w.press(Key::enter);
            expect(w.kept == 1 && w.deleted == 0 && w.below == 0) << "the press after that acts in it";
            // Closed: back where the person was.
            w.open.set(false);
            (void)w.rt.frame({});
            expect(w.focused() == "main/below") << w.focused();
        }
    };

    "Escape moves the person into another's dialog and dismisses it, which is never consent"_test = [] {
        Asked w;
        w.focus_of_the_person("main/below");
        w.below = 0;
        w.asked_by(ada);
        w.press(Key::escape);
        expect(w.question()->dismissed == 1) << w.question()->dismissed;
        expect(w.below == 0 && w.deleted == 0 && w.kept == 0);
    };

    "a chord stays the person's while another's dialog waits; a dialog of their own takes Enter as before"_test = [] {
        Asked w;
        w.focus_of_the_person("main/below");
        w.below = 0;
        w.asked_by(ada);
        w.press(Key::s, Modifier::ctrl);
        expect(w.focused() == "main/below") << w.focused();
        Asked own;
        own.open.set(true);
        (void)own.rt.frame({});
        expect(own.focused() == "main/holder/question/delete") << own.focused();
        own.press(Key::enter);
        expect(own.deleted == 1) << "the person's own dialog is theirs";
    };

    "a person typing keeps typing while another's dialog waits: text, Enter and Escape go to the field; Tab and an unused Escape go in"_test = [] {
        Asked w;
        w.focus_of_the_person("main/note");
        w.asked_by(ada);
        give(w.rt, {TextEvent{"ab"}});
        w.press(Key::enter);
        w.press(Key::space);
        give(w.rt, {TextEvent{" c"}});
        w.press(Key::left);
        expect(w.text("main/note") == "ab c") << w.text("main/note");
        expect(w.focused() == "main/note" && w.below == 0 && w.deleted == 0 && w.kept == 0) << w.focused();
        // Escape the field does not use: the dialog's, and it takes nothing for an answer.
        w.press(Key::escape);
        expect(w.question()->dismissed == 1 && w.focused() == "main/note" && w.deleted == 0 && w.kept == 0) << w.question()->dismissed;
        w.press(Key::tab);
        expect(w.focused() == "main/holder/question/keep") << w.focused();
        expect(w.text("main/note") == "ab c");
    };

    "an application's own dialog is the person's, whoever acted last; one an agent's timer opens is the agent's"_test = [] {
        Asked w;
        w.focus_of_the_person("main/below");
        Invocation agent;
        agent.actor = ada;
        agent.remote = true;
        expect(w.rt.act(w.rt.find("main/below"), "activate", agent).exit_code() == spec::exit_code::success);
        (void)w.rt.frame({seconds(1), {}});
        (void)w.rt.frame({seconds(2), {}});
        w.open.set(true);  // the application's own, later
        (void)w.rt.frame({seconds(3), {}});
        expect(w.focused() == "main/holder/question/delete") << "the person's focus is taken into it: " + w.focused();

        Asked later;
        later.focus_of_the_person("main/below");
        const NodeId mine = later.rt.focused();
        expect(fatal(later.rt.verbs()
                         .add({.name = "question.soon", .effect = Effect::read},
                              [&later](const Value&) -> VerbResult {
                                  (void)later.rt.after(seconds(1), [&later] { later.open.set(true); });
                                  return Value{};
                              })
                         .has_value()));
        (void)later.rt.frame({seconds(1), {}});
        expect(later.rt.invoke("question.soon", agent).exit_code() == spec::exit_code::success);
        (void)later.rt.frame({seconds(1.5), {}});
        (void)later.rt.frame({seconds(3), {}});
        (void)later.rt.frame({seconds(3.1), {}});
        expect(later.rt.focused() == mine) << "an agent's: the person's focus stays, " + later.focused();
    };

    "an item's action passes the checks a node's does: another's hold, the person's take-over, a claim, disabled and read-only"_test = [] {
        Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
        Element shelf;
        shelf.type = &component_type<Shelf>();
        shelf.id = "shelf";
        shelf.prop("width", Source(Value(100.0))).prop("height", Source(Value(40.0)));
        rt.mount("main", column({.id = "page"}, {std::move(shelf)}));
        (void)rt.frame({seconds(0), {}});
        const NodeId holder = rt.find("main/shelf");
        Shelf& items = *rt.component<Shelf>(holder);
        const auto act = [&](const Actor& who) {
            Invocation call;
            call.actor = who;
            call.remote = who.kind != "person";
            return rt.act_item(holder, "one", "activate", call);
        };
        const Actor person{"person", "user", {}};
        const auto code = [](const Envelope& e) { return e.exit_code().value_or(-1); };
        give(rt, {at(PointerKind::down, 10, 10), at(PointerKind::move, 30, 10)});
        expect(code(act(ada)) == 1 && items.done.empty()) << "the person is dragging in it";
        give(rt, {at(PointerKind::up, 30, 10)});
        expect(code(act(ada)) == 0 && items.done.size() == 1);
        rt.take_over();
        expect(code(act(ada)) == 1 && items.done.size() == 1) << "the person has taken over";
        expect(code(act(person)) == 0);
        rt.hand_back();
        items.done.clear();
        expect(rt.claim({.part = "main/shelf/one", .property = {}, .subtree = false, .intent = "mine", .seconds = 60}, bo).has_value());
        expect(code(act(ada)) == 1 && items.done.empty()) << "bo's claim of the item";
        expect(rt.release_claim("main/shelf/one", "", bo));
        expect(rt.claim({.part = "main/shelf", .property = {}, .subtree = false, .intent = "mine", .seconds = 60}, bo).has_value());
        expect(code(act(ada)) == 1 && items.done.empty()) << "bo holds the shelf: its items are not changed either";
        expect(rt.release_claim("main/shelf", "", bo));
        rt.set(holder, "readonly", Value(true));
        (void)rt.frame({});
        expect(code(act(ada)) == 1 && items.done.empty()) << "read-only";
        rt.set(holder, "readonly", Value(false));
        rt.set(holder, "disabled", Value(true));
        (void)rt.frame({});
        expect(code(act(person)) == 1 && items.done.empty()) << "disabled, to anyone";
    };

    "an agent does not scroll what holds a person's drag"_test = [] {
        Runtime rt{RuntimeOptions{.size = {400, 300}, .stages = Stages::layout}};
        int far = 0;
        rt.mount("main", column({.id = "page"}, {scroll({.id = "area", .width = 200, .height = 60}, {grip("handle", 100, 30), box({.id = "tall", .width = 10, .height = 200}), button("far", &far)})}));
        (void)rt.frame({seconds(0), {}});
        const Point handle = rt.screen_bounds(rt.find("main/area/handle")).center();
        const auto act = [&](std::string_view path, std::string_view action, Value args, const Actor& who) {
            Invocation call;
            call.actor = who;
            call.remote = who.kind != "person";
            call.args = std::move(args);
            return rt.act(rt.find(path), action, call).exit_code().value_or(-1);
        };
        const auto offset = [&] { return rt.scroll_offset(rt.find("main/area")).value_or(Point{}).y; };
        // A scroll glides: looked at when it has come to rest.
        double now = 0;
        const auto settled = [&] {
            (void)rt.frame({seconds(now += 2), {}});
            return offset();
        };
        give(rt, {at(PointerKind::down, handle.x, handle.y), at(PointerKind::move, handle.x + 10, handle.y)});
        expect(act("main/area/far", "scroll_into_view", {}, ada) == 1);
        expect(act("main/area", "scroll_by", Value{}.set("dx", 0).set("dy", 40), ada) == 1);
        expect(act("main/area", "scroll_to", Value{}.set("x", 0).set("y", 40), ada) == 1);
        expect(settled() == 0.0f) << "nothing moved from under the hand";
        rt.scroll_into_view(rt.find("main/area/far"));
        expect(settled() > 0) << "the application's own scroll is not an agent's";
        expect(act("main/area", "scroll_to", Value{}.set("x", 0).set("y", 0), Actor{"person", "user", {}}) == 0);
        expect(settled() == 0.0f);
        give(rt, {at(PointerKind::up, handle.x + 10, handle.y)});
        expect(act("main/area/far", "scroll_into_view", {}, ada) == 0);
        expect(settled() > 0) << "let go, it is scrolled for whoever asks";
    };

    "while the person has taken over, an agent's raw input does nothing either"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left"), note = w.centre("main/below/note");
        w.rt.take_over();
        from(w.rt, ada, Desk::grab(left, 40));
        from(w.rt, ada, {at(PointerKind::up, left.x + 40, left.y), at(PointerKind::down, note.x, note.y), at(PointerKind::up, note.x, note.y), TextEvent{"x"}});
        expect(w.left().value == 0 && w.left().hears.empty()) << w.left().value;
        expect(w.rt.component<Field>(w.rt.find("main/below/note"))->text.empty());
        give(w.rt, Desk::grab(left, 25));
        expect(w.left().value == 25) << "the person's own goes on";
        w.rt.hand_back();
    };

    "taking over puts back what an agent was dragging"_test = [] {
        Desk w;
        const Point left = w.centre("main/handles/left");
        from(w.rt, ada, Desk::grab(left, 40));
        expect(w.left().value == 40);
        w.rt.take_over();
        expect(w.left().value == 0 && w.left().cancelled == 1) << w.left().value;
        w.rt.hand_back();
    };
}};

static UTest when_the_person_last_said_anything{"the person's devices say when they last said anything; no participant does", [] {
    Runtime rt{RuntimeOptions{.size = {300, 200}, .stages = Stages::layout}};
    rt.mount("main", column({.id = "page"}, {}));
    (void)rt.frame({});
    expect(!rt.person_input().has_value()) << "nothing said yet";
    const auto give = [&](double at, std::vector<InputEvent> events) {
        FrameInput in;
        in.time = seconds(at);
        in.events = std::move(events);
        (void)rt.frame(in);
    };
    give(1, {at(PointerKind::move, 4, 4)});
    expect(rt.person_input().value_or(-1) == rt.now().count()) << "their pointer";
    const double first = rt.now().count();
    from(rt, ada, {at(PointerKind::move, 8, 8), key(Key::enter)}, seconds(2));
    expect(rt.person_input().value_or(-1) == first) << "a participant's input is not theirs";
    const std::array<InputAttribution, 1> through{{{0, 1, ada, {}, InputFrom::system_devices}}};
    FrameInput agents;
    agents.time = seconds(3);
    agents.events = {at(PointerKind::move, 12, 12)};
    agents.attribution = through;
    (void)rt.frame(agents);
    expect(rt.person_input().value_or(-1) == first) << "nor one an agent gives through the system's devices";
    give(4, {key(Key::enter)});
    expect(rt.person_input().value_or(-1) == rt.now().count() && rt.now().count() > first) << "their keys";

    test("a node that watches the pointer and has something to say of it is told each move, and drawn again only where it says so") = [] {
        Runtime rt{RuntimeOptions{.size = {240, 200}}};
        Element sided;
        sided.type = &component_type<Sided>();
        sided.id = "sided";
        sided.prop("width", Source(Value(20.0))).prop("height", Source(Value(20.0)));
        rt.mount("main", column({.id = "page"}, {std::move(sided)}));
        (void)rt.frame({seconds(0), {}});
        const Sided* seen = rt.component<Sided>(rt.find("main/sided"));
        expect(fatal(seen != nullptr));
        for (int frame = 0; frame < 4; ++frame) (void)rt.frame({seconds(0.5), {}});  // at rest
        // (Coming over the page changes what is hovered, and that is drawn: counted from after it.)
        (void)rt.frame({seconds(0.01), {PointerEvent{.position = {30, 150}}}});
        const int before = seen->drawn;
        for (int x = 40; x < 110; x += 10) (void)rt.frame({seconds(0.01), {PointerEvent{.position = {static_cast<float>(x), 150}}}});
        expect(seen->told == 8 && seen->drawn == before) << seen->told << seen->drawn - before;
        (void)rt.frame({seconds(0.01), {PointerEvent{.position = {200, 150}}}});
        (void)rt.frame({seconds(0.01), {}});
        expect(seen->right && seen->drawn > before);
    };
}};
