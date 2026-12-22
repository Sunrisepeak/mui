// Participants (D-419): each one's pointer and focus in a window — and, first, what one participant's input does:
// captures inside one another, a gesture taken away, focus under overlays that hold it.
import std;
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
