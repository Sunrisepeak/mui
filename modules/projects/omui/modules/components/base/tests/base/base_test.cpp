// The Core components, driven as people and agents drive them: pointer,
// keys, actions; two-way bindings and events; semantics; input methods and
// the clipboard; immediate mode with the real components; and a gallery
// whose pixels are pinned for every platform.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mlibs.image;
import mlibs.testing;
import mlibs.trace;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

// This test program draws pixels, so it is its own root (mlibs.compose): the morphs, pixel effects and picture reader a
// window's program has, installed before any case runs — once, for every file of the directory (one program).
[[maybe_unused]] const bool pixel_parts = [] {
    (void)omui::install_morphs();
    (void)mrender::install_effects();
    (void)mlibs::image::install();
    return true;
}();

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

HeadlessOptions options(Size size = {360, 240}) {
    HeadlessOptions o;
    o.size = size;
    o.fonts = &fonts();
    return o;
}

Rect bounds(Headless& h, std::string_view id) { return h.runtime().bounds(h.runtime().find(id)); }

spec::SemanticNode sem(Headless& h, std::string_view id) { return *h.tree().node(id); }

std::int64_t act(Headless& h, std::string_view id, std::string_view action, Value args = {}, std::string answer = {}) {
    Invocation call;
    call.args = std::move(args);
    call.answer = std::move(answer);
    call.actor = {"agent", "test", {}};
    auto e = h.tree().act(id, action, call);
    h.step();
    return e.exit_code().value_or(-1);
}

void key(Headless& h, Key k, Modifiers m = {}) { h.key(k, m); }

}  // namespace

static UTest cases{"ui.base", [] {
    register_base_components();

    "button: pointer, keys and agents activate it alike; the verb classifies it (S-1)"_test = [] {
        Headless h(options());
        int activated = 0, deleted = 0;
        (void)h.runtime().verbs().add({"doc.delete", "Delete", Effect::irreversible, "delete", {}}, [&](const Value&) -> VerbResult {
            ++deleted;
            return Value{};
        });
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   button({.id = "save", .text = "Save", .variant = ButtonVariant::primary,
                                           .on_activated = [&] { ++activated; }}),
                                   button({.id = "delete", .text = "Delete", .variant = ButtonVariant::danger, .verb = "doc.delete"}),
                                   button({.id = "off", .disabled = true, .text = "Off"}),
                               }));
        h.step();
        auto save = sem(h, "main/save");
        expect(save.role == Role::button && save.name == "Save" && save.states.has(State::focusable));
        expect(spec::check(save).empty());
        expect(h.click("main/save"));
        expect(activated == 1) << "a click";
        expect(h.runtime().path(h.runtime().focused()) == "main/save") << "a press focuses (without the ring)";
        key(h, Key::enter);
        key(h, Key::space);
        expect(activated == 3) << "Enter and Space";
        expect(act(h, "main/save", "activate") == 0 && activated == 4) << "an agent";
        // The verb makes `activate` irreversible: asked for an answer, by pointer as by agent.
        auto del = sem(h, "main/delete");
        expect(del.action("activate")->effect == Effect::irreversible && del.action("activate")->answer == "delete");
        expect(h.click("main/delete") && deleted == 0);
        expect(act(h, "main/delete", "activate") == 2 && deleted == 0);
        expect(act(h, "main/delete", "activate", {}, "delete") == 0 && deleted == 1);
        expect(act(h, "main/off", "activate") == 1) << "disabled";
        expect(sem(h, "main/off").states.has(State::disabled));
        // Size: the label and its padding.
        const Rect b = bounds(h, "main/save");
        expect(b.height == 36 && b.width > 60) << std::format("{}x{}", b.width, b.height);
    };

    "button: an icon by its name, before its words or alone in a square; one that is no icon is written as it is"_test = [] {
        Headless h(options());
        h.runtime().set_theme([] {
            Theme theme = Theme::light();
            theme.icons["wave"] = {.path = "M3 12C7 4 17 20 21 12"};
            return theme;
        }());
        h.mount("main", row({.padding = 12, .gap = 8}, {
                                button({.id = "plain", .text = "Play"}),
                                button({.id = "play", .icon = "play", .text = "Play"}),
                                button({.id = "alone", .icon = "wave", .label = "Wave"}),
                                button({.id = "star", .icon = "★", .text = "Star"}),
                            }));
        h.settle();
        expect(eq(bounds(h, "main/play").width, bounds(h, "main/plain").width + 22.0f)) << "an icon of 16 and a gap of 6";
        expect(eq(bounds(h, "main/alone").width, 36.0f) && eq(bounds(h, "main/alone").height, 36.0f));
        expect(eq(sem(h, "main/alone").name, std::string("Wave")) && eq(sem(h, "main/play").name, std::string("Play")));
        expect(gt(bounds(h, "main/star").width, bounds(h, "main/plain").width)) << "a character stays one";
        const auto drawn = [&](auto kind) { return std::ranges::count_if(h.runtime().display_list().commands(), [](const auto& command) { return std::holds_alternative<decltype(kind)>(command); }); };
        const auto strokes = drawn(mrender::StrokePath{});
        expect(eq(strokes, std::ptrdiff_t{1})) << "the wave; play is filled";
        expect(h.save_png(scratch_dir("ui-base-icons") / "buttons@2x.png").has_value());
        // Dense: the square a fifth smaller, and the icon in it.
        Theme dense = Theme::light();
        dense.density = 0.8f;
        dense.icons["wave"] = {.path = "M3 12C7 4 17 20 21 12"};
        h.runtime().set_theme(dense);
        h.settle();
        expect(eq(bounds(h, "main/alone").width, 29.0f) && eq(bounds(h, "main/alone").height, 29.0f)) << bounds(h, "main/alone").width;
    };

    "toggle and checkbox: long labels wrap to their available width and keep their full accessible name"_test = [] {
        for (const std::string label : {std::string("Review the release notes with the design and accessibility teams"), std::string("与设计和无障碍团队一起检查这一轮发布说明和待办事项")}) {
            Headless h(options({220, 360}));
            auto check_box = checkbox({.id = "check", .label = label});
            auto switch_box = toggle({.id = "switch", .label = label});
            check_box.prop("width", Source(Value(180.0)));
            switch_box.prop("width", Source(Value(180.0)));
            h.mount("main", column({.padding = 20, .gap = 20}, {std::move(check_box), std::move(switch_box)})); h.settle();
            for (const auto id : {"main/check", "main/switch"}) {
                const auto box = bounds(h, id);
                expect(box.height > 40 && box.right() <= 200.5f) << std::format("{} wraps inside its width: {} x {}", id, box.width, box.height);
                expect(eq(sem(h, id).name, label));
                expect(h.click(id));
                expect(sem(h, id).states.has(State::checked));
            }
            expect(h.save_png(scratch_dir("choice-labels") / (label.starts_with("Review") ? "english.png" : "chinese.png")).has_value());
        }
    };

    "toggle and checkbox: two-way bindings, events, states"_test = [] {
        Headless h(options());
        auto wifi = signal(false);
        auto agree = signal(false);
        std::vector<bool> changes;
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   toggle({.id = "wifi", .checked = wifi, .label = "Wi-Fi",
                                           .on_changed = [&](bool v) { changes.push_back(v); }}),
                                   checkbox({.id = "agree", .checked = agree, .label = "I agree"}),
                                   checkbox({.id = "some", .indeterminate = true, .label = "Some"}),
                               }));
        h.step();
        expect(sem(h, "main/wifi").role == Role::switch_ && sem(h, "main/wifi").name == "Wi-Fi");
        expect(h.click("main/wifi"));
        expect(wifi.peek() && changes == std::vector<bool>{true}) << "the signal learns the click";
        expect(sem(h, "main/wifi").states.has(State::checked));
        wifi.set(false);
        h.step();
        expect(!sem(h, "main/wifi").states.has(State::checked)) << "and the switch follows the signal";
        expect(act(h, "main/agree", "toggle") == 0 && agree.peek());
        h.focus_next();  // from the switch (focused by its click) to the checkbox
        expect(h.runtime().path(h.runtime().focused()) == "main/agree");
        key(h, Key::space);
        expect(!agree.peek()) << "Space on the focused checkbox";
        auto some = sem(h, "main/some");
        expect(some.states.has(State::mixed) && some.value == Value("mixed"));
        expect(act(h, "main/some", "toggle") == 0);
        expect(sem(h, "main/some").states.has(State::checked) && !sem(h, "main/some").states.has(State::mixed)) << "indeterminate goes to checked";
        h.settle();
    };

    "slider: drag, keys, actions with symbols, steps, committed"_test = [] {
        Headless h(options());
        auto volume = signal(30.0);
        std::vector<double> committed;
        int changed = 0;
        h.mount("main", column({.padding = 12}, {
                                   slider({.id = "volume", .label = "Volume", .step = 5.0, .value = volume,
                                           .on_changed = [&](double) { ++changed; },
                                           .on_committed = [&](double v) { committed.push_back(v); },
                                           .width = 218}),
                               }));
        h.step();
        const Rect b = bounds(h, "main/volume");
        expect(b.width == 218 && b.height == 24);
        auto n = sem(h, "main/volume");
        expect(n.role == Role::slider && n.name == "Volume" && n.value.get("value")->as_double() == 30);
        // The track spans the width less a thumb: 9 .. 209.
        PointerEvent down;
        down.kind = PointerKind::down;
        down.button = MouseButton::left;
        down.position = {b.x + 9 + 200 * 0.5f, b.center().y};
        PointerEvent move = down;
        move.kind = PointerKind::move;
        move.position.x = b.x + 9 + 200 * 0.81f;
        PointerEvent up = move;
        up.kind = PointerKind::up;
        h.step({down});
        expect(volume.peek() == 50) << std::format("{}", volume.peek());
        h.step({move});
        expect(volume.peek() == 80) << "snapped to the step";
        h.step({up});
        expect(committed == std::vector<double>{80} && changed == 2);
        // The drag is one step of history (S-12): undone whole, redone whole.
        expect(eq(h.runtime().undo({}).exit_code().value_or(-1), std::int64_t{0}));
        expect(volume.peek() == 30) << std::format("undone: {}", volume.peek());
        expect(eq(h.runtime().redo({}).exit_code().value_or(-1), std::int64_t{0}));
        expect(volume.peek() == 80) << std::format("redone: {}", volume.peek());
        changed = 2;
        committed = {80};
        h.focus_next();
        key(h, Key::right);
        expect(volume.peek() == 85);
        key(h, Key::home);
        expect(volume.peek() == 0);
        expect(act(h, "main/volume", "set_value", Value{}.set("value", "max")) == 0 && volume.peek() == 100);
        expect(act(h, "main/volume", "set_value", Value{}.set("value", 42.0)) == 0 && volume.peek() == 40) << "snapped";
        expect(act(h, "main/volume", "decrement") == 0 && volume.peek() == 35);
        expect(act(h, "main/volume", "set_value", Value{}.set("value", "loud")) == 1);
        volume.set(1000.0);
        h.step();
        expect(sem(h, "main/volume").value.get("value")->as_double() == 1000) << "a binding sets what it sets";
    };

    "slider's drag drawn with care (B4): a rubber band past an end, a thumb held at its step between ticks"_test = [] {
        // The rubber band: 1 : 1 at first, damped, never a whole limit, the same either way.
        expect(parts::rubber_band(0, 18) == 0 && parts::rubber_band(5, 0) == 0);
        expect(parts::rubber_band(1, 18) > 0.9f && parts::rubber_band(1, 18) < 1);
        expect(parts::rubber_band(18, 18) == 9) << "a limit's drag shows half of it";
        expect(parts::rubber_band(1000, 18) < 18 && parts::rubber_band(1000, 18) > 17);
        expect(parts::rubber_band(-30, 18) == -parts::rubber_band(30, 18));
        // The magnet: held at the tick, the pointer reached at half a step, continuous between.
        expect(parts::magnetic(0.5, 0.5, 0.025) == 0.5);
        expect(std::abs(parts::magnetic(0.5 + 0.0025, 0.5, 0.025) - 0.5) < 0.0001) << "a tenth of half a step away: held";
        expect(std::abs(parts::magnetic(0.525, 0.5, 0.025) - 0.525) < 1e-12) << "half a step away: where the pointer is";
        expect(parts::magnetic(0.51, 0.5, 0.025) < 0.51 && parts::magnetic(0.51, 0.5, 0.025) > 0.5);
        expect(parts::magnetic(0.3, 0.5, 0) == 0.3) << "no steps: where the pointer is";

        // Dragged past the end, the value is the end's and stays there; let go, it is still the end's.
        Headless h(options());
        auto volume = signal(30.0);
        h.mount("main", column({.padding = 12}, {slider({.id = "volume", .label = "Volume", .step = 5.0, .value = volume, .width = 218})}));
        h.step();
        const Rect b = bounds(h, "main/volume");
        PointerEvent down;
        down.kind = PointerKind::down;
        down.button = MouseButton::left;
        down.position = {b.x + 9 + 200 * 0.9f, b.center().y};
        PointerEvent past = down;
        past.kind = PointerKind::move;
        past.position.x = b.right() + 120;
        PointerEvent up = past;
        up.kind = PointerKind::up;
        h.step({down});
        h.step({past});
        expect(volume.peek() == 100) << std::format("held at the end: {}", volume.peek());
        h.step({up});
        h.settle();
        expect(volume.peek() == 100 && sem(h, "main/volume").value.get("value")->as_double() == 100);
    };

    "text box: typing, editing keys, selection, clipboard, undo, submit"_test = [] {
        Headless h(options());
        auto name = signal(std::string("Ada"));
        std::vector<std::string> submitted;
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   text_box({.id = "name", .label = "Name", .text = name,
                                             .on_submitted = [&](std::string t) { submitted.push_back(std::move(t)); }}),
                                   text_box({.id = "notes", .multiline = true, .placeholder = "Notes"}),
                               }));
        h.step();
        auto n = sem(h, "main/name");
        expect(n.role == Role::text_box && n.name == "Name" && n.value == Value("Ada") && n.states.has(State::editable));
        expect(h.click("main/name"));
        expect(h.runtime().path(h.runtime().focused()) == "main/name");
        expect(h.runtime().text_input_rect().has_value()) << "the input method knows where the caret is";
        // The caret went where the click was: the end of "Ada" is past the middle.
        key(h, Key::end);
        h.type(" Lovelace");
        expect(name.peek() == "Ada Lovelace") << name.peek();
        key(h, Key::backspace, Modifiers(Modifier::ctrl));
        expect(name.peek() == "Ada ") << name.peek();
        key(h, Key::left, Modifier::shift);
        key(h, Key::left, Modifier::shift);
        h.type("-");
        expect(name.peek() == "Ad-") << name.peek();
        key(h, Key::z, Modifiers(primary_modifier()));
        expect(name.peek() == "Ada ") << "undo";
        key(h, Key::a, Modifiers(primary_modifier()));
        key(h, Key::c, Modifiers(primary_modifier()));
        expect(h.runtime().clipboard_text() == "Ada ");
        key(h, Key::end);
        key(h, Key::v, Modifiers(primary_modifier()));
        expect(name.peek() == "Ada Ada ") << name.peek();
        key(h, Key::enter);
        expect(submitted == std::vector<std::string>{"Ada Ada "}) << "Enter submits a single line";
        name.set("Grace");
        h.step();
        expect(sem(h, "main/name").value == Value("Grace")) << "the binding sets the field";
        // A multi-line field takes Enter as a new line.
        expect(h.click("main/notes"));
        h.type("one");
        key(h, Key::enter);
        h.type("two");
        expect(sem(h, "main/notes").value == Value("one\ntwo"));
        expect(sem(h, "main/notes").name == "Notes") << "the placeholder names an unlabelled field";
        expect(submitted.size() == 1);
    };

    "undo and redo of the real components; transactions and dry runs (S-12, S-13)"_test = [] {
        Headless h(options());
        auto wifi = signal(false);
        auto volume = signal(30.0);
        int toggled = 0;
        int deleted = 0;
        expect(h.runtime().verbs().add({"doc.delete", "Delete it", Effect::irreversible, "yes", {}}, [&](const Value&) -> VerbResult {
            ++deleted;
            return Value{};
        }).has_value());
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   toggle({.id = "wifi", .checked = wifi, .label = "Wi-Fi", .on_changed = [&](bool) { ++toggled; }}),
                                   slider({.id = "volume", .label = "Volume", .step = 5.0, .value = volume, .width = 200}),
                                   text_box({.id = "msg", .label = "Message"}),
                                   button({.id = "delete", .text = "Delete", .verb = "doc.delete"}),
                               }));
        h.step();
        semantic::Tree& tree = h.tree();
        auto text = [&] { return std::string(sem(h, "main/msg").value.as_string()); };
        auto undoes = [&](std::string_view action) { return act(h, "app", action); };
        // A toggle, a stepped value, a text box: each says how it is taken back.
        expect(act(h, "main/wifi", "toggle") == 0 && wifi.peek());
        expect(act(h, "main/volume", "increment") == 0 && volume.peek() == 35);
        expect(act(h, "main/msg", "set_value", Value{}.set("value", "hello world")) == 0);
        expect(act(h, "main/msg", "set_selection", Value{}.set("anchor", 6).set("focus", 11)) == 0);  // read: not recorded
        expect(act(h, "main/msg", "replace_selection", Value{}.set("text", "there")) == 0 && text() == "hello there");
        expect(eq(h.runtime().history(h.runtime().root()).undo.size(), std::size_t{4}));
        expect(undoes("undo") == 0 && text() == "hello world") << "the replaced text is back";
        const auto& ed = h.runtime().component<TextBox>(h.runtime().find("main/msg"))->editor();
        expect(ed.selection().begin() == 6 && ed.selection().end() == 11) << "and the selection there was";
        expect(undoes("undo") == 0 && text().empty());
        expect(undoes("undo") == 0 && volume.peek() == 30) << "the bound signal learns the undo";
        const int before = toggled;
        expect(undoes("undo") == 0 && !wifi.peek() && toggled == before + 1) << "the switch's own event follows";
        expect(undoes("undo") == 1) << "nothing left";
        // Redo puts each back, in order.
        for (int i = 0; i < 4; ++i) expect(undoes("redo") == 0);
        expect(wifi.peek() && volume.peek() == 35 && text() == "hello there");
        // Typed after an undo: the redo would write over it, so it is gone (what was undone stays undone).
        expect(undoes("undo") == 0 && text() == "hello world");
        expect(h.click("main/msg"));
        key(h, Key::end);
        h.type("!");
        (void)h.advance(seconds(1.1));  // the person's typing over (S-14): what follows is the agent's
        expect(text() == "hello world!") << text();
        expect(h.runtime().history(h.runtime().root()).redo.empty()) << "no redo over the typing";
        expect(undoes("redo") == 1 && text() == "hello world!") << "redo has nothing to put back";
        expect(act(h, "main/msg", "set_value", Value{}.set("value", "hello there")) == 0);  // as it was, for what follows

        // A dry run: what it would do, and nothing else.
        const std::uint64_t digest = tree.digest();
        const std::size_t journal = h.runtime().action_journal().size();
        Invocation dry;
        dry.actor = {"agent", "test", {}};
        dry.dry_run = true;
        dry.args = Value{}.set("value", 42.0);
        auto d = tree.act("main/volume", "set_value", dry);
        expect(d.data_value() && d.data_value()->get("value")->get("after")->as_double() == 40 && d.data_value()->get("undoable")->as_bool()) << d.ndjson();
        dry.args = Value{}.set("text", "!");
        auto t = tree.act("main/msg", "replace_selection", dry);
        expect(t.data_value()->get("value")->get("after")->as_string() == "hello there!") << t.ndjson();
        dry.args = {};
        auto w = tree.act("main/wifi", "toggle", dry);
        expect(w.data_value()->get("value")->get("after")->as_bool() == false && w.data_value()->get("value")->get("before")->as_bool()) << w.ndjson();
        auto del = tree.act("main/delete", "activate", dry);
        expect(del.data_value()->get("outcome")->as_string() == "needs-answer" && del.data_value()->get("effect")->as_string() == "irreversible") << del.ndjson();
        h.step();
        expect(tree.digest() == digest && h.runtime().action_journal().size() == journal && volume.peek() == 35 && wifi.peek() && deleted == 0) << "a dry run leaves no trace";

        // A transaction that fails midway is taken back, last first.
        Invocation agent;
        agent.actor = {"agent", "test", {}};
        const std::vector<semantic::Step> steps{
            {"main/wifi", "toggle", {}, {}},
            {"main/volume", "set_value", Value{}.set("value", 80.0), {}},
            {"main/msg", "set_value", Value{}.set("value", "draft"), {}},
            {"main/volume", "set_value", Value{}.set("value", "loud"), {}},  // refused: not a number
        };
        auto failed = tree.transaction(steps, agent, "settings");
        h.step();
        expect(failed.exit_code() == 1 && failed.ndjson().find("step 4") != std::string::npos &&
                  failed.ndjson().find("\"rolled_back\":3") != std::string::npos) << failed.ndjson();
        expect(wifi.peek() && volume.peek() == 35 && text() == "hello there") << "nothing of it stays";
        expect(eq(h.runtime().history(h.runtime().root()).undo.size(), std::size_t{4}));
        // The same without the bad step: one step of history, undone as one.
        auto done = tree.transaction(std::span(steps).first(3), agent, "settings");
        h.step();
        expect(done.exit_code() == 0 && !wifi.peek() && volume.peek() == 80 && text() == "draft") << done.ndjson();
        expect(eq(h.runtime().history(h.runtime().root()).undo.back().label, std::string("settings")));
        expect(undoes("undo") == 0 && wifi.peek() && volume.peek() == 35 && text() == "hello there") << "undone as one";
        // A dry run of a transaction states each step's outcome.
        Invocation plan = agent;
        plan.dry_run = true;
        const std::vector<semantic::Step> risky{{"main/wifi", "toggle", {}, {}}, {"main/delete", "activate", {}, "yes"}};
        auto p = tree.transaction(risky, plan);
        expect(p.data_value() && p.data_value()->get("outcome")->as_string() == "refused" &&
                  p.data_value()->get("steps")->list()->at(1).get("outcome")->as_string() == "refused") << p.ndjson();
        expect(tree.transaction(risky, agent).exit_code() == 1 && wifi.peek() && deleted == 0) << "an irreversible step is refused before it runs";

        // An irreversible action ends what can be undone: undo is refused there.
        expect(act(h, "main/delete", "activate", {}, "yes") == 0 && deleted == 1);
        auto refused = tree.act("app", "undo", agent);
        expect(refused.exit_code() == 1 && refused.ndjson().find("cannot be taken back") != std::string::npos) << refused.ndjson();
        expect(wifi.peek() && volume.peek() == 35) << "and changes nothing";
        h.settle();
    };

    "text box: empty values in a limited field remain reversible through semantic actions"_test = [] {
        Headless h(options()); auto value = signal(std::string("你好吗"));
        h.mount("main", text_box({.id = "field", .label = "Limited name", .max_length = 3, .text = value})); h.settle();
        expect(eq(act(h, "main", "set_value", Value{}.set("value", "")), std::int64_t{0}));
        expect(eq(value.peek(), std::string()));
        expect(eq(h.runtime().undo({}).exit_code().value_or(-1), std::int64_t{0})); h.settle();
        expect(eq(value.peek(), std::string("你好吗")));
        expect(eq(h.runtime().redo({}).exit_code().value_or(-1), std::int64_t{0})); h.settle();
        expect(eq(value.peek(), std::string()));
    };

    "text box: a line of 600 graphemes for assistive technology, cut where words begin, each part going on along the last"_test = [] {
        Headless h(options());
        std::string words;
        for (int i = 0; i < 100; ++i) words += "word5 ";  // 600 graphemes on one line (the field scrolls)
        h.mount("main", column({.padding = 12}, {text_box({.id = "long", .label = "Long", .text = signal(words)})}));
        h.step();
        const auto layout = h.runtime().text_layout(h.runtime().find("main/long"));
        expect(layout.has_value()) << "laid out";
        if (!layout) return;
        expect(layout->lines.size() == 3) << std::format("{} parts", layout->lines.size());
        std::size_t graphemes = 0, end = 0;
        for (std::size_t i = 0; i < layout->lines.size(); ++i) {
            const TextLine& l = layout->lines[i];
            expect(l.lengths.size() <= 255 && l.begin == end) << std::format("part {}: {} graphemes from {}", i, l.lengths.size(), l.begin);
            expect(l.continues == (i + 1 < layout->lines.size())) << "each goes on along the one before";
            expect(!l.word_starts.empty() && l.word_starts.front() == 0 && l.lengths.size() % 6 == 0) << "cut where a word begins";
            expect(l.word_starts.size() == l.lengths.size() / 6) << "every word's start, past the 256th grapheme too";
            graphemes += l.lengths.size();
            end = l.end;
        }
        expect(graphemes == 600 && end == words.size()) << std::format("{} graphemes to byte {}", graphemes, end);
    };

    "text box: input methods, passwords, limits, and actions in graphemes"_test = [] {
        Headless h(options());
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   text_box({.id = "msg"}),
                                   text_box({.id = "pin", .label = "PIN", .password = true}),
                                   text_box({.id = "code", .label = "Code", .max_length = 4}),
                               }));
        h.step();
        expect(h.click("main/msg"));
        PreeditEvent pre;
        pre.text = "ni";
        h.step({pre});
        expect(sem(h, "main/msg").value == Value("")) << "a preedit is not text yet";
        h.type("你");
        expect(sem(h, "main/msg").value == Value("你")) << "committed by the input method";
        h.type("好👋🏽!");
        (void)h.advance(seconds(1.1));  // the person's typing over (S-14): the agent's turn
        expect(act(h, "main/msg", "set_selection", Value{}.set("anchor", 1).set("focus", 3)) == 0);
        expect(act(h, "main/msg", "replace_selection", Value{}.set("text", "们")) == 0);
        expect(sem(h, "main/msg").value == Value("你们!")) << "grapheme offsets: 👋🏽 is one";
        expect(act(h, "main/msg", "set_value", Value{}.set("value", "hi")) == 0 && sem(h, "main/msg").value == Value("hi"));
        expect(h.click("main/pin"));
        h.type("1234");
        auto pin = sem(h, "main/pin");
        expect(pin.value == Value("••••")) << "a password is not read out";
        key(h, Key::a, Modifiers(primary_modifier()));
        h.runtime().set_clipboard_text("before");
        key(h, Key::c, Modifiers(primary_modifier()));
        expect(h.runtime().clipboard_text() == "before") << "nor copied";
        expect(h.click("main/code"));
        h.type("123456");
        expect(sem(h, "main/code").value == Value("1234")) << "max_length counts graphemes";
        expect(act(h, "main/code", "focus") == 0);
    };

    "progress and radio groups"_test = [] {
        Headless h(options());
        auto done = signal(0.25);
        auto size = signal(std::string("m"));
        std::vector<std::string> picked;
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   progress({.id = "upload", .label = "Upload", .value = done}),
                                   progress({.id = "busy", .label = "Working"}),
                                   column({.id = "size", .gap = 4}, {
                                       radio({.id = "s", .group = size, .label = "Small", .value = "s"}),
                                       radio({.id = "m", .group = size, .label = "Medium", .value = "m"}),
                                       radio({.id = "l", .group = size, .label = "Large", .value = "l",
                                              .on_selected = [&](std::string v) { picked.push_back(v); }}),
                                   }),
                               }));
        h.settle();
        expect(sem(h, "main/upload").value == Value(0.25) && sem(h, "main/upload").role == Role::progress);
        expect(sem(h, "main/busy").states.has(State::busy)) << "indeterminate is busy";
        expect(sem(h, "main/size/m").states.has(State::checked) && !sem(h, "main/size/s").states.has(State::checked));
        expect(h.click("main/size/l"));
        expect(size.peek() == "l" && picked == std::vector<std::string>{"l"});
        expect(!sem(h, "main/size/m").states.has(State::checked)) << "the group's other radios follow its signal";
        expect(act(h, "main/size/s", "select") == 0 && size.peek() == "s");
        done.set(0.75);
        h.step();
        expect(sem(h, "main/upload").value == Value(0.75));
    };

    "tabs: click, arrows, and the panel that follows"_test = [] {
        Headless h(options());
        auto page = signal(std::string("general"));
        std::vector<std::string> changes;
        h.mount("main", column({.padding = 12}, {
                                   tabs({.id = "tabs", .selected = page, .on_changed = [&](std::string t) { changes.push_back(t); }}, {
                                       tab({.id = "general", .text = "General"}),
                                       tab({.id = "privacy", .text = "Privacy"}),
                                       tab({.id = "about", .disabled = true, .text = "About"}),
                                       tab({.id = "advanced", .text = "Advanced"}),
                                   }),
                                   when([page] { return page.get() == "privacy"; }, [] { return text({.id = "panel", .text = "Privacy settings"}); },
                                        [] { return text({.id = "panel", .text = "General settings"}); }),
                               }));
        h.settle();
        expect(sem(h, "main/tabs").role == Role::tab_list && sem(h, "main/tabs/general").states.has(State::selected));
        expect(h.click("main/tabs/privacy"));
        expect(page.peek() == "privacy" && changes == std::vector<std::string>{"privacy"});
        expect(sem(h, "main/panel").name == "Privacy settings");
        key(h, Key::right);
        expect(page.peek() == "advanced") << std::format("Right skips the disabled tab: {}", page.peek());
        expect(h.runtime().path(h.runtime().focused()) == "main/tabs/advanced");
        key(h, Key::right);
        expect(page.peek() == "general") << "and wraps";
        expect(act(h, "main/tabs/privacy", "select") == 0 && page.peek() == "privacy");
        expect(act(h, "main/tabs", "next") == 1) << "next is a command of the keys, not an action";
    };

    "menu: opens below its button, keys and choices close it, focus comes back"_test = [] {
        Headless h(options({360, 300}));
        auto open = signal(false);
        int closed = 0;
        std::vector<std::string> chosen;
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   row({.id = "file"}, {
                                       button({.id = "open", .text = "File", .on_activated = [open] { open.set(!open.peek()); }}),
                                       menu({.id = "menu", .open = open, .on_closed = [&] { ++closed; }}, {
                                           menu_item({.id = "new", .shortcut = "Ctrl+N", .text = "New", .on_activated = [&] { chosen.push_back("new"); }}),
                                           menu_item({.id = "save", .disabled = true, .text = "Save"}),
                                           menu_item({.id = "quit", .text = "Quit", .on_activated = [&] { chosen.push_back("quit"); }}),
                                       }),
                                   }),
                                   text({.id = "below", .text = "Content"}),
                               }));
        h.settle();
        expect(!h.tree().node("main/file/menu") || h.tree().find({.role = Role::menu_item}).empty()) << "a closed menu is not read";
        expect(h.click("main/file/open"));
        h.settle();
        expect(open.peek());
        const Rect button_b = bounds(h, "main/file/open"), menu_b = bounds(h, "main/file/menu");
        expect(menu_b.y >= button_b.bottom() && menu_b.x == button_b.x) << std::format("below: {} {}", menu_b.x, menu_b.y);
        expect(h.runtime().hit_test({menu_b.x + 20, menu_b.y + 20}) != h.runtime().find("main/below")) << "above the content";
        expect(h.runtime().path(h.runtime().focused()) == "main/file/menu/new") << "the first item takes focus";
        key(h, Key::down);
        expect(h.runtime().path(h.runtime().focused()) == "main/file/menu/quit") << "Down skips the disabled item";
        key(h, Key::enter);
        h.settle();
        expect(chosen == std::vector<std::string>{"quit"} && !open.peek() && closed == 1);
        expect(h.runtime().path(h.runtime().focused()) == "main/file/open") << "focus goes back to the button";
        open.set(true);
        h.settle();
        key(h, Key::escape);
        h.settle();
        expect(!open.peek() && closed == 2) << "Escape";
        open.set(true);
        h.settle();
        h.click(Point{340, 280});
        h.settle();
        expect(!open.peek() && closed == 3) << "a press outside";
    };

    "dialog: modal, focus kept inside and given back, dismissed by Escape or the scrim"_test = [] {
        Headless h(options({400, 300}));
        auto open = signal(false);
        std::vector<std::string> results;
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   button({.id = "ask", .text = "Delete…", .on_activated = [open] { open.set(true); }}),
                                   button({.id = "other", .text = "Other"}),
                                   dialog({.id = "confirm", .open = open, .title = "Delete the file?",
                                           .on_closed = [&](std::string r) { results.push_back(r); }}, {
                                       text({.id = "body", .text = "This cannot be undone."}),
                                       row({.id = "actions", .gap = 8}, {
                                           button({.id = "cancel", .text = "Cancel", .on_activated = [open] { open.set(false); }}),
                                           button({.id = "delete", .text = "Delete", .variant = ButtonVariant::danger}),
                                       }),
                                   }),
                               }));
        h.settle();
        h.focus_next();
        expect(h.runtime().path(h.runtime().focused()) == "main/ask");
        key(h, Key::enter);
        h.settle();
        expect(open.peek());
        auto d = sem(h, "main/confirm");
        expect(d.role == Role::dialog && d.name == "Delete the file?" && d.states.has(State::modal));
        expect(h.runtime().path(h.runtime().focused()) == "main/confirm/actions/cancel") << h.runtime().path(h.runtime().focused());
        key(h, Key::tab);
        key(h, Key::tab);
        expect(h.runtime().path(h.runtime().focused()) == "main/confirm/actions/cancel") << "Tab stays inside";
        expect(h.runtime().hit_test(bounds(h, "main/other").center()) == h.runtime().find("main/confirm")) << "the scrim blocks what is below";
        key(h, Key::escape);
        h.settle();
        expect(!open.peek() && results == std::vector<std::string>{"dismissed"});
        expect(h.runtime().path(h.runtime().focused()) == "main/ask") << "focus comes back";
        open.set(true);
        h.settle();
        h.click(Point{5, 295});
        h.settle();
        expect(!open.peek() && results.size() == 2) << "a press on the scrim";
        open.set(true);
        h.settle();
        expect(h.click("main/confirm/actions/cancel"));
        h.settle();
        expect(!open.peek() && results.size() == 3);
    };

    "tooltip: the person's alone — an agent's own pointer on the button shows none, and takes the person's away from no one"_test = [] {
        Headless h(options());
        h.mount("main", column({.padding = 40, .gap = 8}, {
                                   row({.id = "bar"}, {
                                       button({.id = "save", .text = "Save"}),
                                       tooltip({.id = "tip", .delay = 0.5, .text = "Save the document (Ctrl+S)"}),
                                   }),
                               }));
        h.settle();
        const Point save = bounds(h, "main/bar/save").center();
        const auto agent = [&](Point at) {
            std::vector<InputEvent> events{PointerEvent{.position = at}};
            const std::array<InputAttribution, 1> mine{{{0, 1, {"agent", "ada", {}}, {}, InputFrom::virtual_devices}}};
            (void)h.runtime().frame({.events = events, .attribution = mine});
        };
        agent(save);
        h.advance(seconds(1));
        expect(h.tree().find({.role = Role::tooltip}).empty()) << "no tooltip for an agent's pointer";
        h.move(save);
        h.advance(seconds(1));
        expect(!h.tree().find({.role = Role::tooltip}).empty()) << "the person's";
        agent({1, 1});
        h.settle();
        expect(!h.tree().find({.role = Role::tooltip}).empty()) << "an agent's pointer leaving takes nothing away";
    };

    "tooltip: after a delay on hover, gone on leave"_test = [] {
        Headless h(options());
        h.mount("main", column({.padding = 40, .gap = 8}, {
                                   row({.id = "bar"}, {
                                       button({.id = "save", .text = "Save"}),
                                       tooltip({.id = "tip", .delay = 0.5, .text = "Save the document (Ctrl+S)"}),
                                   }),
                               }));
        h.settle();
        expect(h.tree().find({.role = Role::tooltip}).empty());
        h.move(bounds(h, "main/bar/save").center());
        h.advance(seconds(0.3));
        expect(h.tree().find({.role = Role::tooltip}).empty()) << "not before the delay";
        h.advance(seconds(0.3));
        h.settle();
        auto tips = h.tree().find({.role = Role::tooltip});
        expect(tips.size() == 1 && tips[0].name == "Save the document (Ctrl+S)");
        expect(bounds(h, "main/bar/tip").bottom() <= bounds(h, "main/bar/save").y) << "above its target";
        h.move({5, 230});
        h.settle();
        expect(h.tree().find({.role = Role::tooltip}).empty()) << "gone on leave";
    };

    "select: pointer, keys and agents choose; values are checked"_test = [] {
        Headless h(options({360, 320}));
        auto city = signal(std::string("paris"));
        std::vector<std::string> changes;
        h.mount("main", column({.padding = 12, .gap = 8}, {
                                   select({.id = "city", .label = "City", .labels = std::vector<std::string>{"Paris", "Tokyo", "Lima"},
                                           .options = std::vector<std::string>{"paris", "tokyo", "lima"}, .value = city,
                                           .on_changed = [&](std::string v) { changes.push_back(v); }}),
                               }));
        h.settle();
        auto n = sem(h, "main/city");
        expect(n.role == Role::combo_box && n.name == "City" && n.value.get("value")->as_string() == "paris");
        expect(n.value.get("options")->list()->size() == 3);
        expect(h.click("main/city"));
        h.settle();
        expect(sem(h, "main/city").states.has(State::expanded));
        auto options = h.tree().find({.role = Role::option});
        expect(options.size() == 3 && options[1].name == "Tokyo");
        expect(bounds(h, "main/city/popup").width >= bounds(h, "main/city").width) << "at least as wide as the field";
        expect(h.click(options[2].id));
        h.settle();
        expect(city.peek() == "lima" && changes == std::vector<std::string>{"lima"} && !sem(h, "main/city").states.has(State::expanded));
        expect(h.runtime().path(h.runtime().focused()) == "main/city");
        key(h, Key::enter);
        h.settle();
        key(h, Key::up);
        key(h, Key::enter);
        h.settle();
        expect(city.peek() == "tokyo") << city.peek();
        key(h, Key::enter);h.settle();key(h, Key::end);
        expect(city.peek()=="tokyo") << "End moves option focus without committing a value";
        key(h, Key::enter);h.settle();expect(city.peek()=="lima") << "Enter commits the final option";
        key(h, Key::enter);h.settle();key(h, Key::home);
        expect(city.peek()=="lima") << "Home moves option focus without committing a value";
        key(h, Key::enter);h.settle();expect(city.peek()=="paris") << "Enter commits the first option";
        expect(act(h, "main/city", "set_value", Value{}.set("value", "tokyo")) == 0 && city.peek() == "tokyo");
        expect(act(h, "main/city", "set_value", Value{}.set("value", "berlin")) == 1) << "not an option";
        h.settle();
    };

    "select: a label longer than the field ends in \"…\" before the chevron, never under it"_test = [] {
        Headless h(options({360, 120}));
        h.mount("main", column({.padding = 12}, {
                                   select({.id = "drawn", .label = "Who draws", .labels = std::vector<std::string>{"Automatic (a GPU when there is one)", "The CPU"},
                                           .options = std::vector<std::string>{"automatic", "cpu"}, .value = std::string("automatic"), .width = Dim(180.0f)}),
                               }));
        h.settle();
        const Rect b = bounds(h, "main/drawn");
        expect(b.width == 180) << "the field as wide as it was told";
        // Between the text's room and the chevron: the field's own colour only, top to bottom.
        const auto& px = h.pixels();
        const int right = static_cast<int>(b.x + b.width);
        const auto ground = px.row(static_cast<int>(b.y) + 4)[right - 30];
        int inked = 0;
        for (int y = static_cast<int>(b.y) + 4; y < static_cast<int>(b.y + b.height) - 4; ++y)
            for (int x = right - 35; x < right - 24; ++x) {
                const auto p = px.row(y)[x];
                inked += p.r != ground.r || p.g != ground.g || p.b != ground.b;
            }
        expect(inked == 0) << std::format("{} pixels of text under the chevron's room", inked);
        expect(sem(h, "main/drawn").value.get("value")->as_string() == "automatic") << "its value whole";
    };

    "overlays in a picture: an open select and an open menu"_test = [] {
        mlibs::text::FontCollection own{mlibs::text::harfbuzz::shaper()};
        expect(own.add_defaults().has_value());
        HeadlessOptions o = options({360, 240});
        o.fonts = &own;
        o.scale = 2;
        Headless h(o);
        auto open = signal(true);
        h.mount("main", row({.padding = 16, .gap = 16, .align = "start"}, {
                                select({.id = "city", .labels = std::vector<std::string>{"Paris", "Tokyo", "Lima"},
                                        .options = std::vector<std::string>{"paris", "tokyo", "lima"}, .value = std::string("tokyo")}),
                                column({.id = "file"}, {
                                    button({.id = "open", .text = "File"}),
                                    menu({.id = "menu", .open = open}, {
                                        menu_item({.id = "new", .shortcut = "Ctrl+N", .text = "New"}),
                                        menu_item({.id = "quit", .text = "Quit"}),
                                    }),
                                }),
                            }));
        h.settle();
        expect(act(h, "main/city", "expand") == 0);
        h.settle();
        const Rect field = bounds(h, "main/city");
        for (const auto& opt : h.tree().find({.role = Role::option}))
            expect(bounds(h, opt.id).width >= field.width - 10) << std::format("{} is {} wide", opt.id, bounds(h, opt.id).width);
        Hash hash;
        const auto& px = h.pixels();
        for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        std::println("ui.base overlays {:016x}", hash.value());
        expect(h.save_png(scratch_dir("ui-base-overlays") / "overlays@2x.png").has_value());
        expect(hash.value() == 0x72c22151093a094cULL) << std::format("overlays {:016x}", hash.value());
    };

    "list: a thousand rows, the visible ones materialised, all of them queryable (S-7)"_test = [] {
        Headless h(options({320, 400}));
        Model& notes = h.runtime().model("notes");
        std::vector<Row> rows;
        for (int i = 0; i < 1000; ++i) rows.push_back({std::format("n{}", i), Value{}.set("title", std::format("Note {}", i))});
        expect(notes.push(std::move(rows)).has_value());
        expect(!notes.push({{"bad key!", {}}}).has_value()) << "keys are ids";
        expect(!notes.push({{"n3", {}}}).has_value()) << "and unique";
        auto selected = signal(std::vector<std::string>{});
        std::vector<std::string> activated;
        h.mount("main", column({.padding = 10}, {
                                   list_view({.id = "notes", .estimate = 32.0, .model = "notes", .selectable = ListSelectable::multiple,
                                              .selected = selected,
                                              .on_activated = [&](std::string k) { activated.push_back(k); },
                                              .height = 320},
                                             [](const Row& r, std::size_t i) {
                                                 return text({.text = std::format("{} — {}", Model::label_of(r), i % 7 == 0 ? "starred" : "plain")});
                                             }),
                               }));
        h.settle();
        const NodeId list = h.runtime().find("main/notes");
        const std::size_t materialised = h.runtime().children(list).size() - 2;  // less the two spacers
        expect(materialised > 5 && materialised < 30) << std::format("{} rows are nodes", materialised);
        expect(h.runtime().node_count() < 200) << std::format("{} nodes for a thousand rows", h.runtime().node_count());
        // The semantic tree states all of them, in order.
        auto snap = h.tree().snapshot({.root = "main/notes", .depth = 1});
        expect(snap.nodes.size() == 1001) << std::format("{}", snap.nodes.size());
        expect(snap.nodes.front().children.size() == 1000 && snap.nodes.front().children[999] == "main/notes/n999");
        auto far = h.tree().find({.name = "Note 750"});
        expect(far.size() == 1 && far[0].states.has(State::offscreen)) << "found though not materialised";
        // An action on it brings it into view first.
        expect(act(h, "main/notes/n750", "activate") == 0);
        h.settle();
        expect(activated == std::vector<std::string>{"n750"} && selected.peek() == std::vector<std::string>{"n750"});
        expect(h.runtime().valid(h.runtime().find("main/notes/n750"))) << "now a node";
        const Rect lb = bounds(h, "main/notes"), ib = bounds(h, "main/notes/n750");
        expect(ib.y >= lb.y - 0.5f && ib.bottom() <= lb.bottom() + 0.5f) << std::format("in view: {}..{} in {}..{}", ib.y, ib.bottom(), lb.y, lb.bottom());
        expect(!h.tree().node("main/notes/n750")->states.has(State::offscreen));
        // Keys walk the items from the one focused, scrolling as they go.
        h.runtime().focus(h.runtime().find("main/notes/n750"));  // the person's focus: an agent's `focus` is its own (D-419)
        for (int i = 0; i < 20; ++i) key(h, Key::down);
        h.settle();
        expect(h.runtime().path(h.runtime().focused()) == "main/notes/n770") << h.runtime().path(h.runtime().focused());
        expect(h.runtime().valid(h.runtime().find("main/notes/n770")));
        // The wheel moves the window.
        h.scroll(lb.center(), {0, -100000});
        h.settle();
        expect(h.runtime().valid(h.runtime().find("main/notes/n0")) && !h.runtime().valid(h.runtime().find("main/notes/n750")));
        // Rows measured taller than the estimate keep their place.
        expect(act(h, "main/notes", "scroll_to", Value{}.set("x", 0).set("y", "end")) == 0);
        h.settle();
        expect(h.runtime().valid(h.runtime().find("main/notes/n999")));
        // The model changes: the list follows.
        expect(notes.patch(999, {{"last", Value{}.set("title", "The last one")}}).has_value());
        h.settle();
        expect(!h.tree().find({.name = "The last one"}).empty());
        notes.remove(0, 990);
        h.settle();
        expect(h.tree().snapshot({.root = "main/notes", .depth = 1}).nodes.size() == 11);
        expect(h.tree().violations().empty()) << std::format("{}", h.tree().violations().size());
    };

    "list: a scroll builds only the rows that come into view, and the frame is the frame drawn whole"_test =
        [] {
            const Size window{320, 400};
            const auto tick = signal(0);  // read by every row's builder: a change rebuilds them all
            int built = 0, built_there = 0;  // the rows each window's builder was asked for
            // Rows of one height, which the estimate is: a list that jumps to an offset places them
            // where one that walked there does.
            const auto view = [tick](int& count) {
                return column({.id = "page", .background = "background"},
                              {list_view({.id = "notes",
                                          .estimate = 42.0,
                                          .model = "notes",
                                          .height = 400},
                                         [&count, tick](const Row& r, std::size_t i) {
                                             ++count;
                                             return row({.id = "line", .height = 30, .gap = 8},
                                                        {text({.text = Model::label_of(r)}),
                                                         text({.text = std::format("#{} {}", i,
                                                                                   tick.get()),
                                                               .style = "caption"})});
                                         })});
            };
            const auto mounted = [&](Headless& h, int& count) {
                std::vector<Row> rows;
                for (int i = 0; i < 1000; ++i)
                    rows.push_back(
                        {std::format("n{}", i), Value{}.set("title", std::format("Note {}", i))});
                expect(h.runtime().model("notes").push(std::move(rows)).has_value());
                h.mount("main", view(count));
                h.settle();
                (void)h.pixels();
            };
            Headless walked(options(window));
            mounted(walked, built);
            const Point at{window.width / 2, window.height / 2};
            float offset = 0;
            for (int notch = 0; notch < 12; ++notch) {
                const int before = built;
                walked.scroll(at, {0, 40});
                offset += 40;
                walked.step();
                (void)walked.pixels();
                expect(built - before <= 2)
                    << std::format("notch {}: {} rows built for the one that came into view", notch,
                                   built - before);
            }
            walked.settle();
            const std::uint64_t incrementally = walked.pixels().hash();
            // The same offset reached at once: every row there built anew.
            Headless jumped(options(window));
            mounted(jumped, built_there);
            jumped.scroll(at, {0, offset});
            jumped.settle();
            expect(incrementally == jumped.pixels().hash())
                << "a scrolled frame is the frame drawn whole";
            // What a row's builder reads, changed: every row in the window is built again, the kept
            // ones too.
            const int before = built;
            tick.set(1);
            walked.settle();
            const std::size_t shown =
                walked.runtime().children(walked.runtime().find("main/notes")).size() - 2;
            expect(built - before == static_cast<int>(shown))
                << std::format("{} built of {} rows", built - before, shown);
            jumped.settle();
            expect(walked.pixels().hash() == jumped.pixels().hash()) << "and drawn as whole";
            // A row kept by a scroll before the change is not left as it was after the next.
            walked.scroll(at, {0, 40});
            jumped.scroll(at, {0, 40});
            walked.settle();
            jumped.settle();
            expect(walked.pixels().hash() == jumped.pixels().hash());
        };

    "list: a row measured while it scrolls changes one term of the rows' tops, which are never summed again, and the frame is the one a jump draws"_test =
        [] {
            HeadlessOptions still = options({320, 400});
            still.reduce_motion = true;  // nothing glides: the frames are the scroll's
            const auto mounted = [](Headless& h) {
                std::vector<Row> rows;
                for (int i = 0; i < 10000; ++i) rows.push_back({std::format("n{}", i), Value{}.set("title", std::format("Note {}", i))});
                expect(h.runtime().model("notes").push(std::move(rows)).has_value());
                // Rows higher than the estimate: every row that comes into view measures otherwise.
                h.mount("main", column({.id = "page", .background = "background"},
                                       {list_view({.id = "notes", .estimate = 24.0, .model = "notes", .height = 400},
                                                  [](const Row& r, std::size_t) { return row({.id = "line", .height = 36}, {text({.text = Model::label_of(r)})}); })}));
                h.settle();
                (void)h.pixels();
            };
            Headless walked(still);
            mounted(walked);
            const Point at{160, 200};
            mlibs::trace::start();
            for (int notch = 0; notch < 20; ++notch) walked.scroll(at, {0, 40}), walked.step();
            const auto spans = mlibs::trace::stop().summary();
            expect(std::ranges::none_of(spans, [](const mlibs::trace::Stat& stat) { return stat.name == "list.tops"; }))
                << "the tops summed again for a row measured";
            walked.settle();
            Headless jumped(still);
            mounted(jumped);
            jumped.scroll(at, {0, 800});
            jumped.settle();
            expect(walked.pixels().hash() == jumped.pixels().hash()) << "a scrolled frame is the frame drawn whole";
        };

    "immediate mode uses the real components"_test = [] {
        Headless h(options());
        int saves = 0;
        bool dark = false;
        double level = 10;
        h.mount("main", immediate([&](Ui& ui) {
                    ui.column({.padding = 12, .gap = 8}, [&] {
                        if (ui.button("Save", {.id = "save"})) ++saves;
                        ui.toggle("Dark", dark, {.id = "dark"});
                        ui.slider("Level", level, {.id = "level", .min = 0, .max = 20, .step = 1});
                    });
                }));
        h.step();
        auto col = h.runtime().path(h.runtime().children(h.runtime().find("main"))[0]);
        expect(sem(h, col + "/save").role == Role::button) << "a real button, not a stand-in";
        expect(act(h, col + "/save", "activate") == 0 && saves == 1);
        expect(act(h, col + "/dark", "toggle") == 0 && dark);
        expect(act(h, col + "/level", "increment") == 0 && level == 11) << std::format("{}", level);
    };

    "the gallery is the same pixels on every platform"_test = [] {
        mlibs::text::FontCollection own{mlibs::text::harfbuzz::shaper()};
        expect(own.add_defaults().has_value());
        HeadlessOptions o = options({320, 260});
        o.fonts = &own;
        o.scale = 2;
        Headless h(o);
        h.mount("main", column({.padding = 16, .gap = 10}, {
                                   row({.gap = 8}, {
                                       button({.id = "p", .text = "Primary", .variant = ButtonVariant::primary}),
                                       button({.id = "s", .text = "Secondary"}),
                                       button({.id = "g", .text = "Ghost", .variant = ButtonVariant::ghost}),
                                   }),
                                   row({.gap = 16}, {
                                       toggle({.id = "t", .checked = true, .label = "On"}),
                                       checkbox({.id = "c", .checked = true, .label = "Checked"}),
                                       checkbox({.id = "m", .indeterminate = true}),
                                   }),
                                   slider({.id = "v", .value = 60.0, .width = 288}),
                                   text_box({.id = "name", .placeholder = "Your name", .width = 288}),
                                   text_box({.id = "filled", .text = "Hello, 世界", .width = 288}),
                               }));
        h.settle();
        Hash hash;
        const auto& px = h.pixels();
        for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
        std::println("ui.base gallery {:016x}", hash.value());
        expect(h.save_png(scratch_dir("ui-base") / "gallery@2x.png").has_value());
        // Pinned: GCC and LLVM, Linux, macOS and Windows draw these bytes.
        expect(hash.value() == 0x9ebc220003683659ULL) << std::format("gallery {:016x}", hash.value());
        // The same gallery as vectors: every control named, nothing left as pixels.
        const auto vectors = h.svg();
        expect(vectors.has_value()) << (vectors ? "" : vectors.error().text());
        if (vectors) {
            std::ofstream(scratch_dir("ui-base-svg") / "gallery.svg", std::ios::binary) << vectors->svg;
            for (const auto* id : {"main/row:1/c", "main/v", "main/name", "main/filled"})
                expect(vectors->svg.contains(std::format(R"(data-node="{}")", id))) << std::format("{} named in the SVG", id);
            expect(vectors->islands.empty()) << std::format("{} islands", vectors->islands.size());
        }
    };

    "universal motion's use cases 1, 2, 4, 7 on the real components: a switch, a label, a list's order, one switch's three motions — frames pinned"_test = [] {
        mlibs::text::FontCollection own{mlibs::text::harfbuzz::shaper()};
        expect(own.add_defaults().has_value());
        HeadlessOptions o = options({320, 260});
        o.fonts = &own;
        Headless h(o);
        auto on = signal(false), seven = signal(false);
        auto label = signal(std::string("Save"));
        auto order = signal(std::vector<std::string>{"one", "two", "three"});
        Element list = column({.id = "list", .gap = 4}, {dynamic([order] {
                                  std::vector<Element> rows;
                                  for (const std::string& k : order()) {
                                      Element b = button({.id = k, .text = k});
                                      b.key = k;
                                      rows.push_back(std::move(b));
                                  }
                                  return rows;
                              })});
        // 4: the list's order travels, each item a little after the one before.
        list.prop("motion", Source(Value(Value::Map{{"update", Value("none")},
                                                    {"reorder", Value{}.set("use", "morph").set("order", "document").set("stagger", 0.03)}})));
        // 7: one switch offering three motions; the person chose ink.
        Element three = toggle({.id = "seven", .checked = seven, .label = "Seven"});
        three.prop("motion", Source(Value(Value::List{Value("simple"), Value("liquid"), Value("ink")})));
        h.runtime().set_motion_choice("ink");
        h.mount("main", column({.padding = 12, .gap = 10}, {
                                   toggle({.id = "one", .checked = on, .label = "One"}),         // 1: the framework's own
                                   button({.id = "save", .text = label}),                        // 2: glyph by glyph
                                   std::move(list),
                                   std::move(three),
                               }));
        h.settle();
        auto hash_now = [&] {
            Hash hash;
            const auto& px = h.pixels();
            for (int y = 0; y < px.height(); ++y) hash.bytes(std::as_bytes(std::span(px.row(y), static_cast<std::size_t>(px.width()))));
            return hash.value();
        };
        const auto before = hash_now();
        const auto pictures = scratch_dir("ui-base-motion");
        on.set(true);
        label.set("Saved ✓");
        order.set({"two", "three", "one"});
        seven.set(true);
        h.step();
        for (int i = 0; i < 5; ++i) h.step();  // a twelfth of a second in
        const auto moving = h.runtime().motions();
        expect(moving.size() >= 4) << std::format("the four (and the list's buttons, each its own) moving: {}", moving.size());
        const auto mid = hash_now();
        expect(h.save_png(pictures / "motion-cases-mid.png").has_value());
        h.settle();
        expect(h.runtime().motions().empty()) << "at rest";
        const auto rest = hash_now();
        expect(h.save_png(pictures / "motion-cases-rest.png").has_value());
        std::println("ui.base motion cases {:016x} {:016x} {:016x}", before, mid, rest);
        expect(mid != before && mid != rest) << "mid-way is neither drawing";
        // Pinned: GCC and LLVM, Linux, macOS and Windows draw these bytes.
        // The explicit parent owns reorder placement/stagger; default child
        // controls retain their state motion and the readable-text policy.
        // selection_layout_test checks real bodies, full label ink and parent
        // timing. The reviewed middle frame agrees on GCC and LLVM; both
        // source and rest remain unchanged.
        expect(before == 0x4b96f196fc28423cULL) << std::format("before {:016x}", before);
        expect(mid == 0x35db1e7db2c348e1ULL) << std::format("mid {:016x}", mid);
        expect(rest == 0xbf27e7fc58818d4dULL) << std::format("rest {:016x}", rest);
    };
}};
