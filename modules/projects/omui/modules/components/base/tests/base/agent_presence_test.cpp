// Another actor at work, seen (the site plan §9.5, C2): the model from the
// journal — who, the node it acts on now and its box, the steps before, its
// request waiting for the person — and the marks drawn from it over the
// page, taking no pointer, saying in the tree what it shows, answering
// nothing for the person.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mlibs.hash;
import mlibs.testing;
import meng.agent;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

std::int64_t act(Headless& h, std::string_view id, std::string_view action, Value args = {}, std::string answer = {}) {
    Invocation call;
    call.args = std::move(args);
    call.actor = {"agent", "guide", {}};
    call.answer = std::move(answer);
    auto e = h.tree().act(id, action, call);
    h.settle();
    return e.exit_code().value_or(-1);
}

std::uint64_t hash_of(const mrender::raster::Surface& pixels) {
    Hash hash;
    for (int y = 0; y < pixels.height(); ++y) hash.bytes(std::as_bytes(std::span(pixels.row(y), static_cast<std::size_t>(pixels.width()))));
    return hash.value();
}

}  // namespace

static UTest cases{"ui.base.agent_presence", [] {
    register_base_components();

    "the model and the marks: where the agent acts now, the steps before, what it waits for; over the page, taking no pointer"_test = [] {
        Headless h(HeadlessOptions{.size = {480, 260}, .fonts = &fonts()});
        int saved = 0, deleted = 0;
        (void)h.runtime().verbs().add({"doc.delete", "Delete", Effect::irreversible, "delete", {}}, [&](const Value&) -> VerbResult {
            ++deleted;
            return Value{};
        });
        auto volume = signal(40.0);
        h.mount("main", stack({.id = "page", .width = 480.0f, .height = 260.0f},
                              {column({.id = "body", .padding = 24, .gap = 16},
                                      {row({.id = "actions", .gap = 12},
                                           {button({.id = "save", .text = "Save", .variant = ButtonVariant::primary, .on_activated = [&] { ++saved; }}),
                                            button({.id = "delete", .text = "Delete", .variant = ButtonVariant::danger, .verb = "doc.delete"})}),
                                       slider({.id = "volume", .label = "Volume", .value = volume, .width = 200})}),
                               agent_presence({.id = "presence", .asking = "delete the document"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const NodeId presence = rt.find("main/presence");
        expect(rt.valid(presence)) << "it is there";
        expect(h.tree().node("main/presence")->role == Role::status && h.tree().node("main/presence")->name.empty()) << "no one has acted: it says nothing";
        const auto no_one = agent_presence_state(rt, "agent:");
        expect(!no_one.now && no_one.actor.empty());

        // The agent saves: the frame round Save, its name and the action.
        expect(act(h, "main/body/actions/save", "activate") == 0 && saved == 1);
        auto now = agent_presence_state(rt, "agent:");
        expect(now.actor == "agent:guide" && now.now && now.now->path == "main/body/actions/save" && !now.asking);
        expect(now.now->bounds == rt.screen_bounds(rt.find("main/body/actions/save"))) << "its box, in window coordinates";
        expect(eq(h.tree().node("main/presence")->name, std::string("guide activate …/actions/save")));
        // Over the page and taking no pointer: a click there reaches the button.
        const Rect save = rt.screen_bounds(rt.find("main/body/actions/save"));
        expect(rt.hit_test(save.center()) == rt.find("main/body/actions/save")) << "the pointer goes through it";

        // Then the volume, dragged in several writes: one step a node.
        for (const double v : {50.0, 60.0, 70.0}) expect(act(h, "main/body/volume", "set_value", Value{}.set("value", v)) == 0);
        now = agent_presence_state(rt, "agent:");
        expect(now.now && now.now->path == "main/body/volume" && now.trail.size() == 1 && now.trail[0].path == "main/body/actions/save") << std::format("the slider now, Save before ({} steps)", now.trail.size());
        expect(eq(h.tree().node("main/presence")->value.get("trail")->list()->size(), std::size_t{1}));

        // It asks: deleting is irreversible. The card says so; nothing on it answers.
        expect(act(h, "main/body/actions/delete", "activate") == spec::exit_code::needs_answer && deleted == 0);
        now = agent_presence_state(rt, "agent:");
        expect(now.asking && now.now->path == "main/body/actions/delete" && now.trail.size() == 2);
        expect(eq(h.tree().node("main/presence")->name, std::string("guide asks you: delete the document")));
        expect(h.tree().node("main/presence")->actions.empty()) << "it offers no action: the answer is the person's (S-10)";
        // What it draws: a frame round Delete and the card, within the page.
        bool framed = false;
        for (const auto& command : rt.display_list().commands())
            if (std::holds_alternative<mrender::StrokePath>(command)) framed = true;
        expect(framed) << "the frame's corners drawn";
        (void)h.save_png(scratch_dir("agent-presence-asking") / "asking.png");
        // Answered by the person's own way (the application's control): it acts on.
        expect(act(h, "main/body/actions/delete", "activate", {}, "delete") == 0 && deleted == 1);
        expect(!agent_presence_state(rt, "agent:").asking) << "no longer waiting";

        // Another skin draws the same model: with none, nothing drawn, the same said.
        rt.set(presence, "skin", Value("none"));
        h.settle();
        expect(eq(h.tree().node("main/presence")->name, std::string("guide activate …/actions/delete")));
        // The person's own actions are not the agent's.
        expect(h.click("main/body/actions/save") && saved == 2);
        h.settle();
        expect(agent_presence_state(rt, "agent:").now->path == "main/body/actions/delete") << "the person's click is not shown as the agent's";
        // The person takes over (S-14): it says so; handed back, it no longer does.
        expect(rt.invoke("agents.take_over").exit_code() == 0);
        h.settle();
        expect(agent_presence_state(rt, "agent:").taken_over) << "taken over";
        expect(eq(h.tree().node("main/presence")->name, std::string("You have taken over from guide")));
        expect(act(h, "main/body/actions/save", "activate") != 0 && saved == 2) << "the agent waits";
        expect(rt.invoke("agents.hand_back").exit_code() == 0);
        h.settle();
        expect(!agent_presence_state(rt, "agent:").taken_over && act(h, "main/body/actions/save", "activate") == 0 && saved == 3) << "handed back";
        // What it says it is about to do, then hands back with (openas §4.4, §5.3): shown, as its own; another agent's not.
        rt.set(presence, "skin", Value("marks"));
        rt.note({.actor = "agent:other", .text = "Not mine to show"});
        rt.note({.actor = "agent:guide", .text = "Save, then close the report", .node = "main/body/actions/save"});
        h.settle();
        expect(eq(h.tree().node("main/presence")->name, std::string("guide: Save, then close the report")));
        rt.note({.actor = "agent:guide", .text = "Saved twice; the report is still open: close it?", .hands_back = true});
        h.settle();
        expect(eq(h.tree().node("main/presence")->name, std::string("guide hands back: Saved twice; the report is still open: close it?")));
        (void)h.save_png(scratch_dir("agent-presence") / "hands-back.png");
        rt.note({.actor = "agent:guide"});
        h.settle();
        expect(eq(h.tree().node("main/presence")->name, std::string("guide activate …/actions/save")));
    };

    "what one is about to do is under way until they do the next thing (D-470): at its node, breathing, how long it has been; then for a moment what they did; one note a participant"_test = [] {
        Headless h(HeadlessOptions{.size = {420, 220}, .fonts = &fonts()});
        h.mount("main", stack({.id = "page", .width = 420.0f, .height = 220.0f},
                              {column({.id = "body", .padding = 60, .gap = 18}, {button({.id = "save", .text = "Save", .variant = ButtonVariant::primary})}),
                               agent_presence({.id = "presence"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const std::uint64_t empty = hash_of(h.pixels());
        rt.note({.actor = "agent:designer", .text = "A warmer Save", .node = "main/body/save", .under_way = true});
        const auto looks = [&](double later) {
            (void)h.step({}, rt.now() + seconds(later));
            return hash_of(h.pixels());
        };
        const std::uint64_t first = looks(1), then = looks(0.4);
        expect(first != empty && then != first) << "it breathes while the work goes on";
        expect(h.runtime().next_timer().has_value()) << "and wakes the window for it, not every refresh";
        const std::uint64_t counted = looks(6);
        expect(counted != then) << "after a while, for how long";
        // Its step, said through what carried it: the same participant's one note, not a second.
        rt.note({.actor = "agent:designer;via=service:development", .text = "Save is warmer", .node = "main/body/save"});
        expect(eq(rt.agent_notes().size(), std::size_t{1}));
        const std::uint64_t did = looks(0.5), rested = looks(10), later = looks(5);
        expect(did != counted && rested != did) << "what they did, for a moment";
        expect(rested != empty && later == rested) << "then they are there, at rest, and nothing moves";
        rt.note({.actor = "agent:designer"});
        h.settle();
        expect(rt.agent_notes().empty() && hash_of(h.pixels()) == empty) << "withdrawn, whoever carried it";
    };

    "a note naming a node, its actor not having acted here (a replay's step): the frame at that node, what it says beside it"_test = [] {
        Headless h(HeadlessOptions{.size = {420, 220}, .fonts = &fonts()});
        h.mount("main", stack({.id = "page", .width = 420.0f, .height = 220.0f},
                              {column({.id = "body", .padding = 24, .gap = 18}, {button({.id = "save", .text = "Save", .variant = ButtonVariant::primary})}),
                               agent_presence({.id = "presence"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const std::uint64_t empty = hash_of(h.pixels());
        rt.note({.actor = "agent:designer", .text = "the Save button", .node = "main/body/save"});
        h.settle();
        const AgentPresenceState now = agent_presence_state(rt, "agent:");
        expect(fatal(now.now.has_value())) << "where it points";
        expect(now.now->path == "main/body/save" && now.now->action.empty() && !now.now->bounds.empty() && now.actor == "agent:designer");
        expect(eq(h.tree().node("main/presence")->name, std::string("designer: the Save button")));
        expect(hash_of(h.pixels()) != empty) << "its frame drawn round the node";
        rt.note({.actor = "agent:designer"});
        h.settle();
        expect(agent_presence_state(rt, "agent:").actor.empty()) << "withdrawn: no one shown";
    };

    "marks by address (the design 2026-12-20, O2): beside what shows any address, a dot an actor in its ink — filled where it holds, a ring where it looks — the words of the first, every mark said in the tree"_test = [] {
        Headless h(HeadlessOptions{.size = {320, 60}, .fonts = &fonts()});
        const std::vector<ParticipantMark> marks{
            {.kind = MarkKind::claim, .participant = "agent:helper", .role = {}, .hue = 1, .box = {}, .address = "bounce/objects/ball", .property = "fill", .subtree = false, .doing = "warmer"},
            {.kind = MarkKind::selection, .participant = "agent:critic", .role = {}, .hue = 2, .box = {}, .address = "bounce/objects/ball", .property = {}, .subtree = false, .doing = {}}};
        expect(eq(mark_said(marks[0]), std::string("helper holds fill · warmer")) && eq(mark_said(marks[1]), std::string("critic has this selected")));
        h.mount("main", column({.id = "page", .padding = 12, .background = "surface"}, {presence_marks(marks, "ball.marks"), presence_marks({}, "none")}));
        h.settle();
        const auto node = h.tree().node("main/ball.marks");  // the page a plain column: not a node of the tree
        expect(fatal(node.has_value())) << "the marks are a node of the tree";
        expect(eq(node->name, std::string("helper holds fill · warmer; critic has this selected"))) << node->name;
        // Each actor's ink is on the page, the second's as a ring (its middle the surface's colour).
        const auto& pixels = h.pixels();
        const Theme& theme = h.runtime().theme();
        const auto seen = [&](Color wanted) {
            const auto bytes = wanted.premultiplied8();
            const auto near = [](std::uint8_t one, std::uint8_t other) { return std::abs(int(one) - int(other)) <= 3; };
            for (int y = 0; y < pixels.height(); ++y)
                for (int x = 0; x < pixels.width(); ++x) {
                    const auto at = pixels.at(x, y);
                    if (near(at.r, bytes[0]) && near(at.g, bytes[1]) && near(at.b, bytes[2])) return true;
                }
            return false;
        };
        expect(seen(agent_ink(theme, 1)) && seen(agent_ink(theme, 2))) << "both inks drawn";
        expect(!h.tree().node("main/none").has_value() || h.tree().node("main/none")->name.empty()) << "no marks: nothing said";
    };

    "a participant with its own devices (D-419): the arrow where its pointer is, the ring where it types, its name once; the book says where, and no pointer is nowhere"_test = [] {
        Headless h(HeadlessOptions{.size = {420, 220}, .fonts = &fonts()});
        std::string words;
        h.mount("main", stack({.id = "page", .width = 420.0f, .height = 220.0f},
                              {column({.id = "body", .padding = 24, .gap = 18}, {text_box({.id = "name", .label = "Name", .on_changed = [&](std::string typed) { words = typed; }, .width = 240}),
                                                                               button({.id = "save", .text = "Save", .variant = ButtonVariant::primary})}),
                               agent_presence({.id = "presence"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const std::uint64_t empty = hash_of(h.pixels());
        const Actor ada{"agent", "ada", {}};
        const auto from = [&](std::vector<InputEvent> events) {
            const std::array<InputAttribution, 1> theirs{{{0, events.size(), ada, {}, InputFrom::virtual_devices}}};
            FrameInput in;
            in.events = std::move(events);
            in.attribution = theirs;
            (void)rt.frame(in);
            h.settle();
        };
        const auto pointer = [](PointerKind kind, Point at) {
            PointerEvent e;
            e.kind = kind;
            e.position = at;
            return InputEvent{e};
        };
        const auto marked = [](const AgentPresenceState& state, MarkKind kind) -> const ParticipantMark* {
            const auto found = std::ranges::find(state.marks, kind, &ParticipantMark::kind);
            return found == state.marks.end() ? nullptr : &*found;
        };
        const Rect field = rt.bounds(rt.find("main/body/name"));
        const Point at{field.x + 40, field.y + field.height / 2};
        from({pointer(PointerKind::move, at), pointer(PointerKind::down, at), pointer(PointerKind::up, at), InputEvent{TextEvent{"Ada"}}});
        expect(eq(words, std::string("Ada")));
        AgentPresenceState now = agent_presence_state(rt);
        expect(fatal(now.actor == "agent:ada" && now.now.has_value())) << now.actor;
        expect(now.now->path == "main/body/name") << now.now->path;
        const ParticipantMark* arrow = marked(now, MarkKind::pointer);
        expect(fatal(arrow != nullptr));
        expect(arrow->box.width == 0 && std::abs(arrow->box.x - at.x) < 0.5f && std::abs(arrow->box.y - at.y) < 0.5f) << "the point, not the field";
        const ParticipantMark* ring = marked(now, MarkKind::focus);
        expect(fatal(ring != nullptr));
        expect(ring->box == field && !ring->named) << "a ring round the field, its name said by the pointer";
        expect(hash_of(h.pixels()) != empty);
        (void)h.save_png(scratch_dir("agent-presence-typing") / "typing.png");

        // Pointing at nothing now: no arrow, and not back at what the journal remembers.
        from({pointer(PointerKind::leave, {-10, -10})});
        now = agent_presence_state(rt);
        expect(!now.now && !marked(now, MarkKind::pointer)) << "nowhere";
        expect(marked(now, MarkKind::focus) != nullptr) << "still typing there";

        // Another at a whole thing (a request naming it, as the kernel writes it): corners round it.
        rt.kernel_books().presence->point("agent:bo", meng::agent::Pointed{.target = {"ui", "main/body/save"}, .place = {}, .time = {}, .doing = "ui.act"}, rt.now().count());
        const std::vector<AgentPresenceState> both = agent_presence_states(rt);
        expect(fatal(both.size() == 2u && both[1].actor == "agent:bo" && both[1].now.has_value())) << both.size();
        const ParticipantMark* corners = marked(both[1], MarkKind::pointer);
        expect(corners != nullptr && corners->box == rt.bounds(rt.find("main/body/save")) && corners->doing.empty());
        expect(both[0].hue != both[1].hue);
    };

    "mounted before the view it shows, as a window's host does: still over it"_test = [] {
        Headless h(HeadlessOptions{.size = {200, 100}, .fonts = &fonts()});
        h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
        h.mount("main", column({.id = "page", .padding = 24, .background = "surface"}, {button({.id = "save", .text = "Save"})}));
        h.settle();
        const std::uint64_t before = hash_of(h.pixels());
        Invocation call;
        call.actor = {"agent", "guide", {}};
        (void)h.tree().act("main/save", "activate", call);
        h.settle();
        expect(hash_of(h.pixels()) != before) << "its corners and name over the page's own background";
    };

    "the window's own layer: over a dialog opened after it, taking no pointer and no focus; its marks in the picture at their place"_test = [] {
        const auto pictured = [](bool there, const std::function<void(Headless&)>& look) {
            Headless h(HeadlessOptions{.size = {420, 260}, .fonts = &fonts()});
            h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
            h.mount("main", column({.id = "page", .padding = 24, .background = "surface"},
                                   {button({.id = "save", .text = "Save"}), dialog({.id = "ask", .open = true, .title = "Sure?", .width = 300, .height = 160},
                                                                                  {button({.id = "yes", .text = "Yes"})})}));
            h.settle();
            if (there) {
                h.runtime().kernel_books().presence->point("agent:ada", meng::agent::Pointed{.target = {"ui", "main/ask/yes"}, .place = {}, .time = {}, .doing = {}},
                                                           h.runtime().now().count());
                h.runtime().invalidate_paint(h.runtime().find(agent_presence_slot));
                h.settle();
            }
            look(h);
        };
        Rect yes;
        std::uint64_t without = 0;
        const auto around = [&](Headless& h) {
            // The corner of the button's frame, 5 outside it: the mark's place.
            Hash hash;
            const auto& pixels = h.pixels();
            for (int y = static_cast<int>(yes.y) - 8; y < static_cast<int>(yes.y) + 8; ++y)
                for (int x = static_cast<int>(yes.x) - 8; x < static_cast<int>(yes.x) + 8; ++x)
                    hash.bytes(std::as_bytes(std::span(pixels.row(y) + x, 1)));
            return hash.value();
        };
        pictured(false, [&](Headless& h) {
            yes = h.runtime().bounds(h.runtime().find("main/ask/yes"));
            expect(fatal(!yes.empty())) << "the dialog is open";
            without = around(h);
        });
        pictured(true, [&](Headless& h) {
            expect(around(h) != without) << "the frame's corner drawn over the dialog";
            expect(h.runtime().hit_test(yes.center()) == h.runtime().find("main/ask/yes")) << "the pointer goes to the dialog";
            expect(h.click("main/ask/yes"));
            (void)h.save_png(scratch_dir("agent-presence-dialog") / "dialog.png");
        });
    };

    "at a button in the window's corner, its name stands clear of the button's words"_test = [] {
        // The same press with nobody shown and with the agent's pointer and name: inside the button only the pointer differs.
        const auto pressed = [](bool shown) {
            auto h = std::make_unique<Headless>(HeadlessOptions{.size = {360, 140}, .fonts = &fonts()});
            if (shown) h->mount(agent_presence_slot, agent_presence({.id = "presence"}));
            h->mount("main", column({.id = "page", .justify = "end", .align = "end", .background = "surface"}, {button({.id = "stop", .text = "Stop agents", .width = 110})}));
            h->settle();
            expect(act(*h, "main/stop", "activate") == 0);
            h->settle(seconds(1));
            return h;
        };
        const auto alone = pressed(false), marked = pressed(true);
        const Rect button = marked->runtime().bounds(marked->runtime().find("main/stop"));
        expect(fatal(button.bottom() == 140 && button.right() == 360)) << button.y << button.bottom();
        std::size_t inside = 0, above = 0;
        const Rect pointer{button.center().x - 4, button.center().y - 4, 24, 26};
        for (int y = 0; y < 140; ++y)
            for (int x = 0; x < 360; ++x) {
                const auto &one = alone->pixels().row(y)[x], &other = marked->pixels().row(y)[x];
                if (std::memcmp(&one, &other, sizeof one) == 0) continue;
                const Point at{static_cast<float>(x), static_cast<float>(y)};
                if (button.contains(at) && !pointer.contains(at)) ++inside;
                if (y < static_cast<int>(button.y)) ++above;
            }
        (void)marked->save_png(scratch_dir("agent-presence-corner") / "corner.png");
        expect(eq(inside, std::size_t{0})) << "the name covers the button's words";
        expect(above > 200u) << "it stands over the button: " << above << " pixels";
    };

    "words a node draws itself (Element::written): a name stands clear of them, as of a text's"_test = [] {
        // The pixels that differ over a button at the window's foot, where a name would rather stand: some, and none once words
        // are there.
        const auto differ = [](bool written) {
            const auto pressed = [&](bool shown) {
                auto h = std::make_unique<Headless>(HeadlessOptions{.size = {360, 140}, .fonts = &fonts()});
                if (shown) h->mount(agent_presence_slot, agent_presence({.id = "presence"}));
                Element page = column({.id = "page", .justify = "end", .align = "end", .background = "surface"}, {button({.id = "stop", .text = "Stop", .width = 110})});
                if (written) page.written = [](const NodeIn&) { return std::vector<Rect>{{0, 0, 360, 100}}; };
                h->mount("main", std::move(page));
                h->settle();
                expect(act(*h, "main/stop", "activate") == 0);
                h->settle(seconds(1));
                return h;
            };
            const auto alone = pressed(false), marked = pressed(true);
            std::size_t over = 0;
            (void)marked->save_png(scratch_dir("agent-presence-written") / (written ? "written.png" : "plain.png"));
            for (int y = 0; y < 90; ++y)  // (the ring of a press reaches ten points over the button)
                for (int x = 0; x < 360; ++x) over += std::memcmp(&alone->pixels().row(y)[x], &marked->pixels().row(y)[x], sizeof(alone->pixels().row(y)[x])) != 0;
            return over;
        };
        const std::size_t before = differ(false), after = differ(true);
        expect(before > 100u) << "the name stands over the button: " << before;
        expect(eq(after, std::size_t{0})) << "it covers the words drawn there";
    };

    "one participant is named once, at its pointer, else where it types; what a dialog covers has no mark"_test = [] {
        Headless h(HeadlessOptions{.size = {420, 260}, .fonts = &fonts()});
        Signal<bool> open{false};
        h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
        h.mount("main", column({.id = "page", .padding = 24, .gap = 40, .background = "surface"},
                               {button({.id = "save", .text = "Save"}), button({.id = "share", .text = "Share"}), text_box({.id = "name", .label = "Name", .width = 200}),
                                dialog({.id = "ask", .open = open, .title = "Sure?", .width = 300, .height = 120}, {button({.id = "yes", .text = "Yes"})})}));
        h.settle();
        meng::agent::Presence& book = *h.runtime().kernel_books().presence;
        const auto drawn = [&] {
            h.runtime().invalidate_paint(h.runtime().find(agent_presence_slot));
            h.settle();
            const auto vectors = h.svg();
            return vectors ? vectors->svg : std::string();
        };
        const auto times = [](const std::string& in, std::string_view what) {
            std::size_t count = 0;
            for (auto at = in.find(what); at != std::string::npos; at = in.find(what, at + what.size())) ++count;
            return count;
        };
        book.select("agent:ada", {{"ui", "main/save"}}, 1);
        book.focus("agent:ada", meng::agent::Target{"ui", "main/name"}, 1);
        book.point("agent:ada", meng::agent::Pointed{.target = {"ui", "main/share"}, .place = {}, .time = {}, .doing = {}}, 1);
        std::string now = drawn();
        expect(eq(times(now, R"(data-part="label")"), std::size_t{1})) << "named once";
        expect(now.contains(R"(data-part-id="agent:ada|pointer")")) << "at its pointer";
        expect(now.contains(R"(data-part="selection")") && now.contains(R"(data-part="focus")")) << "the others are the colour alone";
        book.point("agent:ada", std::nullopt, 2);
        now = drawn();
        expect(eq(times(now, R"(data-part="label")"), std::size_t{1}) && now.contains(R"(data-part-id="agent:ada|focus")")) << "without a pointer, where it types";
        open.set(true);
        h.settle();
        book.focus("agent:ada", meng::agent::Target{"ui", "main/ask/yes"}, 3);
        now = drawn();
        expect(now.contains(R"(data-part="focus")")) << "what is in the dialog is marked";
        expect(!now.contains(R"(data-part="selection")")) << "what the dialog covers is not";
    };

    "a domain's place is marked where a node shows it, in the largest node that does"_test = [] {
        Headless h(HeadlessOptions{.size = {420, 280}, .fonts = &fonts()});
        h.mount(agent_presence_slot, agent_presence({.id = "presence"}));
        const auto crate = [](Rect within) {
            return [within](const Showing& asked) -> std::optional<Rect> {
                if (asked.target.subject != "world" || asked.target.at != "crate") return std::nullopt;
                const Rect box = asked.services.bounds(asked.node);
                return Rect{box.x + within.x, box.y + within.y, within.width, within.height};
            };
        };
        Element row = box({.id = "row", .width = 40.0f, .height = 20.0f});
        row.shows = crate({0, 0, 40, 20});
        Element view = box({.id = "view", .width = 300.0f, .height = 160.0f});
        view.shows = crate({100, 60, 60, 30});
        h.mount("main", column({.id = "page", .padding = 24, .gap = 16, .background = "surface"}, {std::move(row), std::move(view)}));
        h.settle();
        meng::agent::Presence& book = *h.runtime().kernel_books().presence;
        const meng::agent::Target target{"world", "crate"};
        expect(eq(h.runtime().shown(target, nullptr).size(), std::size_t{2}));
        expect(h.runtime().shown({"world", "barrel"}, nullptr).empty());
        book.select("agent:ada", {target}, 1);
        book.point("agent:ada", meng::agent::Pointed{.target = target, .place = {}, .time = {}, .doing = {}}, 1);
        h.runtime().invalidate_paint(h.runtime().find(agent_presence_slot));
        h.settle();
        const auto vectors = h.svg();
        expect(fatal(vectors.has_value()));
        expect(vectors->svg.contains(R"(data-part="selection")") && vectors->svg.contains(R"(data-part-id="agent:ada|pointer")"));
        const AgentPresenceState now = agent_presence_state(h.runtime(), "agent:", 0);
        expect(eq(now.marks.size(), std::size_t{2}));
        const Rect in = h.runtime().bounds(h.runtime().find("main/view"));
        for (const ParticipantMark& mark : now.marks) expect(mark.box.x == in.x + 100 && mark.box.y == in.y + 60) << "marked where the larger node shows it";
        expect(now.now.has_value() && now.now->path == "world/crate") << "said by its subject and address";
        (void)h.save_png(scratch_dir("agent-presence-domain") / "domain.png");
    };

    "several agents at once (D-160): each its own colour in the order they came, its steps and what it holds — a dashed outline with its name and what for — said in the tree"_test = [] {
        Headless h(HeadlessOptions{.size = {520, 300}, .fonts = &fonts()});
        h.mount("main", stack({.id = "page", .width = 520.0f, .height = 300.0f},
                              {column({.id = "body", .padding = 24, .gap = 18},
                                      {row({.id = "actions", .gap = 12},
                                           {button({.id = "save", .text = "Save", .variant = ButtonVariant::primary}), button({.id = "share", .text = "Share"})}),
                                       column({.id = "appearance", .width = 260, .gap = 8},
                                              {toggle({.id = "dark", .label = "Dark"}), slider({.id = "contrast", .label = "Contrast", .value = 50.0, .width = 220})})}),
                               agent_presence({.id = "presence"})}));
        h.settle();
        Runtime& rt = h.runtime();
        const auto as = [&](std::string_view name, std::string_view node, std::string_view action) {
            Invocation call;
            call.actor = {"agent", std::string(name), {}};
            (void)h.tree().act(node, action, call);
            h.settle();
        };
        as("guide", "main/body/actions/save", "focus");
        as("scout", "main/body/appearance/dark", "toggle");
        expect(rt.claim({.part = "main/body/appearance", .subtree = true, .intent = "a dark look"}, {"agent", "scout", {}}).has_value());
        h.settle();
        const auto node = h.tree().node("main/presence");
        expect(fatal(node.has_value()));
        const Value* agents = node->value.get("agents");
        expect(fatal(agents && agents->list() && agents->list()->size() == 2)) << node->value.json();
        const Value& first = agents->list()->at(0);
        const Value& second = agents->list()->at(1);
        expect(first.get("actor")->as_string() == "agent:guide" && first.get("hue")->as_int() == 0 && first.get("node")->as_string() == "main/body/actions/save");
        expect(second.get("actor")->as_string() == "agent:scout" && second.get("hue")->as_int() == 1 && second.get("claims")->list()->size() == 1 &&
               second.get("claims")->list()->at(0).get("intent")->as_string() == "a dark look")
            << second.json();
        expect(agent_ink(rt.theme(), 0) != agent_ink(rt.theme(), 1)) << "a colour each";
        // Drawn: the claim's outline in scout's colour, the two frames in theirs.
        const std::uint64_t both = hash_of(h.pixels());
        (void)h.save_png(scratch_dir("agent-presence-several") / "several.png");
        expect(rt.release_claim("main/body/appearance", "", {"agent", "scout", {}}));
        h.settle();
        const std::uint64_t released = hash_of(h.pixels());
        expect(both != released) << "the outline goes with the claim";
        expect(h.tree().node("main/presence")->value.get("agents")->list()->at(1).get("claims")->list()->empty());
    };

    "the agent's pointer comes to First, then goes on its way to Second, a line behind it (D-435); once it has rested, the drawing of one that never moved"_test = [] {
        const auto scene = [](Headless& h) {
            h.mount("main", stack({.id = "page", .width = 420.0f, .height = 220.0f},
                                  {column({.id = "body", .padding = 24, .gap = 60},
                                          {button({.id = "first", .text = "First"}), button({.id = "second", .text = "Second"})}),
                                   agent_presence({.id = "presence", .trail = 0})}));
            h.settle();
        };
        const auto by_agent = [](Headless& h, std::string_view path) {
            Invocation call;
            call.actor = {"agent", "guide", {}};
            expect(eq(h.tree().act(path, "activate", call).exit_code().value_or(-1), std::int64_t{0}));
        };
        const auto has = [](Headless& h, std::string_view part) {
            const auto vectors = h.svg();
            return vectors && vectors->svg.contains(std::format(R"(data-part="{}")", part));
        };
        Headless moving(HeadlessOptions{.size = {420, 220}, .fonts = &fonts(), .parallel_raster = false});
        Headless still(HeadlessOptions{.size = {420, 220}, .fonts = &fonts(), .parallel_raster = false});
        still.runtime().set_motion_level(MotionLevel::off);
        scene(moving), scene(still);
        const std::uint64_t empty = hash_of(moving.pixels());

        // It comes in where it is, and becomes the corners round the whole of First once it has rested.
        by_agent(moving, "main/body/first"), by_agent(still, "main/body/first");
        moving.advance(seconds(0.05)), still.settle();
        const std::uint64_t coming = hash_of(moving.pixels()), at_first = hash_of(still.pixels());
        expect(coming != empty && coming != at_first) << "part-way in: neither nothing nor the drawing at rest";
        (void)moving.save_png(scratch_dir("agent-presence") / "entering.png");
        expect(!has(moving, "trail")) << "it has gone nowhere yet";
        // (Both past the few seconds their words stand.)
        still.advance(seconds(5));
        moving.advance(seconds(5));
        expect(hash_of(moving.pixels()) == hash_of(still.pixels())) << "rested: exactly the drawing without motion";

        by_agent(moving, "main/body/second"), by_agent(still, "main/body/second");
        still.settle();
        const std::uint64_t at_second = hash_of(still.pixels());
        std::set<std::uint64_t> way;
        bool line = false;
        for (int frame = 0; frame < 20; ++frame) moving.step(), way.insert(hash_of(moving.pixels())), line = line || has(moving, "trail");
        expect(way.size() > 15 && !way.contains(at_second) && line) << std::format("{} pictures of its way, a line behind it", way.size());
        (void)moving.save_png(scratch_dir("agent-presence") / "going.png");
        still.advance(seconds(5));
        moving.advance(seconds(5));
        expect(hash_of(moving.pixels()) == hash_of(still.pixels())) << "rested at Second, nothing left moving";
        expect(!has(moving, "trail"));
        const std::uint64_t rest = hash_of(moving.pixels());
        moving.advance(seconds(2));
        expect(hash_of(moving.pixels()) == rest);
    };
}};
