// mlibs.statechart: a chart's semantics (states, regions, events, triggers, dwells, conditions), its refusals, and a
// run as a function of its input timeline (replay, seek, branches, retention).
import std;
import mcpplibs.mtest;
import mlibs.statechart;
import mlibs.expr;

using namespace mcpplibs::mtest;
namespace sc = mlibs::statechart;
using sc::Condition;
using sc::flicks;

namespace {

// A button: idle ⇄ hover on `hovered`; hover → pressed on the trigger `press`; pressed → hover after 0.2 s.
struct Button {
    sc::Chart chart;
    sc::InputId hovered, press;
    sc::StateId idle, hover, pressed;
};

Button button() {
    sc::Builder b;
    Button out{};
    out.hovered = b.boolean("hovered");
    out.press = b.trigger("press");
    out.idle = b.state("idle");
    out.hover = b.state("hover");
    out.pressed = b.state("pressed");
    b.transition({.from = out.idle, .to = out.hover, .when = Condition::is(out.hovered)});
    b.transition({.from = out.hover, .to = out.idle, .when = !Condition::is(out.hovered)});
    b.transition({.from = out.hover, .to = out.pressed, .when = Condition::fired(out.press)});
    b.transition({.from = out.pressed, .to = out.hover, .after = flicks(0.2)});
    auto chart = b.build();
    expect(chart.has_value()) << (chart ? "" : chart.error().text());
    out.chart = std::move(*chart);
    return out;
}

}  // namespace

UTest cases{"statechart", [] {
    "a flat chart: a boolean moves it, a trigger fires once, a dwell is taken at its own instant"_test = [] {
        const Button m = button();
        sc::Run run(m.chart);
        expect(run.active(m.idle) && !run.active(m.hover));
        run.set(m.hovered, 1);
        expect(run.active(m.hover) && !run.active(m.idle));
        run.advance(flicks(1.0));
        run.fire(m.press);
        expect(run.active(m.pressed) && run.entered(m.pressed) == flicks(1.0));
        expect(eq(run.value(m.press), 0.0)) << "a trigger is 1 only during its write";
        run.advance(flicks(1.5));
        // Back to hover at 1.2 s exactly, though time jumped to 1.5 s.
        expect(run.active(m.hover) && run.entered(m.hover) == flicks(1.0) + flicks(0.2)) << run.entered(m.hover);
        expect(eq(run.taken().size(), std::size_t{3}));
        expect(run.taken()[2].at == flicks(1.2));
        // A trigger fired where nothing waits for it changes nothing.
        run.set(m.hovered, 0);
        run.fire(m.press);
        expect(run.active(m.idle));
    };

    "hierarchy: a compound state enters its initial child; an inner transition wins over its parent's"_test = [] {
        sc::Builder b;
        const auto go = b.event("go"), back = b.event("back");
        const auto on = b.state("on"), off = b.state("off");
        const auto low = b.state("low", on), high = b.state("high", on);
        b.initial(on, high);
        b.transition({.from = high, .to = low, .on = go});  // inner: taken first
        b.transition({.from = on, .to = off, .on = go});    // its parent's: preempted while high is active
        b.transition({.from = off, .to = on, .on = back});
        auto chart = b.build();
        expect(chart.has_value()) << (chart ? "" : chart.error().text());
        if (!chart) return;
        sc::Run run(*chart);
        expect(run.active(on) && run.active(high) && !run.active(low)) << "the initial child, as said";
        run.send(go);
        expect(run.active(on) && run.active(low));
        run.send(go);
        expect(run.active(off) && !run.active(on) && !run.active(low)) << "low has none for go: its parent's is taken";
        run.advance(flicks(2));
        run.send(back);
        expect(run.active(high) && run.entered(on) == flicks(2) && run.entered(high) == flicks(2));
    };

    "parallel regions: both active; a transition inside one leaves the other; one out of the state exits both"_test = [] {
        sc::Builder b;
        const auto x = b.boolean("x"), y = b.boolean("y");
        const auto quit = b.event("quit");
        const auto both = b.parallel("both"), done = b.state("done");
        const auto left = b.state("left", both), right = b.state("right", both);
        const auto l0 = b.state("l0", left), l1 = b.state("l1", left);
        const auto r0 = b.state("r0", right), r1 = b.state("r1", right);
        b.transition({.from = l0, .to = l1, .when = Condition::is(x)});
        b.transition({.from = r0, .to = r1, .when = Condition::is(y)});
        b.transition({.from = both, .to = done, .on = quit});
        auto chart = b.build();
        expect(chart.has_value()) << (chart ? "" : chart.error().text());
        if (!chart) return;
        sc::Run run(*chart);
        expect(run.active(l0) && run.active(r0));
        run.advance(flicks(1));
        run.set(x, 1);
        expect(run.active(l1) && run.active(r0) && run.entered(r0) == 0) << "the other region stays as it was";
        run.set(y, 1);
        expect(run.active(l1) && run.active(r1));
        run.send(quit);
        expect(run.active(done) && !run.active(both) && !run.active(l1) && !run.active(r1));
    };

    "a transition into a region enters the parallel state's other regions at their initial states"_test = [] {
        sc::Builder b;
        const auto jump = b.event("jump");
        const auto start = b.state("start"), both = b.parallel("both");
        const auto left = b.state("left", both), right = b.state("right", both);
        const auto l0 = b.state("l0", left), l1 = b.state("l1", left);
        const auto r0 = b.state("r0", right);
        (void)l0;
        b.transition({.from = start, .to = l1, .on = jump});
        auto chart = b.build();
        expect(chart.has_value()) << (chart ? "" : chart.error().text());
        if (!chart) return;
        sc::Run run(*chart);
        run.send(jump);
        expect(run.active(both) && run.active(left) && run.active(l1) && run.active(right) && run.active(r0) && !run.active(l0));
    };

    "a transition from the chart applies in every state; numbers compare; and, or and not combine"_test = [] {
        sc::Builder b;
        const auto speed = b.number("speed"), grounded = b.boolean("grounded", true);
        const auto reset = b.event("reset");
        const auto stand = b.state("stand"), walk = b.state("walk"), run_ = b.state("run"), fall = b.state("fall");
        b.transition({.from = stand, .to = walk, .when = Condition::compare(speed, sc::Compare::greater, 0.1) && Condition::is(grounded)});
        b.transition({.from = walk, .to = run_, .when = Condition::compare(speed, sc::Compare::greater_equal, 3)});
        b.transition({.from = sc::root, .to = fall, .when = !Condition::is(grounded) || Condition::compare(speed, sc::Compare::less, -100)});
        b.transition({.from = sc::root, .to = stand, .on = reset});
        auto chart = b.build();
        expect(chart.has_value()) << (chart ? "" : chart.error().text());
        if (!chart) return;
        sc::Run run(*chart);
        run.set(speed, 5);
        expect(run.active(run_)) << "stand → walk → run in one write: each enabled transition taken until none is";
        expect(eq(run.taken().size(), std::size_t{2}));
        run.set(grounded, 0);
        expect(run.active(fall) && !run.stalled()) << "from any other state: not again while it is active";
        run.set(speed, 0);
        run.set(grounded, 1);
        run.send(reset);
        expect(run.active(stand)) << "a reset to stand, which nothing then moves at speed 0";
    };

    "a condition that never holds, and always"_test = [] {
        sc::Builder b;
        const auto a = b.state("a"), c = b.state("c");
        b.transition({.from = a, .to = c, .when = !Condition{}});
        auto chart = b.build();
        expect(chart.has_value());
        if (!chart) return;
        sc::Run run(*chart);
        run.advance(flicks(10));
        expect(run.active(a)) << "not always is never";
    };

    "transitions that enable each other forever stop at the bound, said by stalled()"_test = [] {
        sc::Builder b;
        const auto a = b.state("a"), c = b.state("c");
        b.transition({.from = a, .to = c});
        b.transition({.from = c, .to = a});
        auto chart = b.build();
        expect(chart.has_value());
        if (!chart) return;
        sc::Run run(*chart, 0, {.taken = 8, .steps = 64});
        expect(run.stalled());
        expect(eq(run.taken().size(), std::size_t{8}) && run.lost() > 0) << "the taken list keeps its bound; the rest counted";
    };

    "every refusal names its code and its way out"_test = [] {
        const auto refused = [](auto&& make, sc::Errc code) {
            sc::Builder b;
            make(b);
            const auto chart = b.build();
            expect(!chart.has_value() && chart.error().code == code) << (chart ? "built" : chart.error().text());
            if (!chart) expect(!chart.error().way().empty() && chart.error().text().starts_with("statechart."));
        };
        refused([](sc::Builder& b) { (void)b.state("a"), (void)b.state("a"); }, sc::Errc::name_taken);
        refused([](sc::Builder& b) { (void)b.state(""); }, sc::Errc::unnamed);
        refused([](sc::Builder& b) { const auto p = b.state("p"), q = b.state("q"); b.initial(p, q); }, sc::Errc::initial);
        refused([](sc::Builder& b) { const auto p = b.parallel("p"); (void)b.state("r", p); b.initial(p, sc::StateId{2}); }, sc::Errc::initial);
        refused([](sc::Builder& b) { (void)b.parallel("p"); }, sc::Errc::empty);
        refused([](sc::Builder& b) {
            const auto t = b.trigger("t");
            const auto a = b.state("a"), c = b.state("c");
            b.transition({.from = a, .to = c, .when = Condition::compare(t, sc::Compare::greater, 0)});
        }, sc::Errc::condition);
        refused([](sc::Builder& b) {
            const auto on = b.boolean("on");
            const auto a = b.state("a"), c = b.state("c");
            b.transition({.from = a, .to = c, .when = Condition::compare(on, sc::Compare::less, 1)});
        }, sc::Errc::condition);
        refused([](sc::Builder& b) {
            const auto a = b.state("a"), c = b.state("c");
            b.transition({.from = a, .to = c, .after = -1});
        }, sc::Errc::dwell);
        refused([](sc::Builder& b) {
            const auto a = b.state("a");
            b.transition({.from = a, .to = sc::root});
        }, sc::Errc::unknown);
        refused([](sc::Builder& b) {
            // Nested on its right, each level holds one more truth on the stack: twenty levels pass the bound of 16.
            const auto n = b.number("n");
            const auto a = b.state("a"), c = b.state("c");
            Condition chain = Condition::compare(n, sc::Compare::equal, 0);
            for (int level = 1; level < 20; ++level) chain = Condition::compare(n, sc::Compare::equal, level) && chain;
            b.transition({.from = a, .to = c, .when = chain});
        }, sc::Errc::condition);
    };

    "a run is a function of its writes: the same writes at the same instants, the same bits"_test = [] {
        const Button m = button();
        const auto play = [&] {
            sc::Run run(m.chart);
            for (int turn = 0; turn < 200; ++turn) {
                run.advance(flicks(turn * 0.05));
                if (turn % 7 == 0) run.set(m.hovered, turn % 14 == 0 ? 1 : 0);
                if (turn % 5 == 0) run.fire(m.press);
            }
            return run.digest();
        };
        const auto first = play();
        expect(first == play());
    };

    "a recording: any kept instant reached again exactly, forward or back"_test = [] {
        const Button m = button();
        sc::Recording recording(m.chart, {.every = 4});
        sc::Run live(m.chart);
        std::vector<std::pair<sc::Flicks, std::uint64_t>> seen;
        for (int turn = 0; turn < 60; ++turn) {
            const sc::Flicks at = flicks(turn * 0.07);
            live.advance(at);
            if (turn % 3 == 0) {
                const bool on = turn % 6 == 0;
                live.set(m.hovered, on ? 1 : 0);
                expect(recording.set(at, m.hovered, on ? 1 : 0).has_value());
            }
            if (turn % 4 == 1) {
                live.fire(m.press);
                expect(recording.fire(at, m.press).has_value());
            }
            seen.emplace_back(at, live.digest());
        }
        expect(recording.checkpoints() > 4u);
        // Back, forward, at random: each instant's run as the live one was there.
        std::mt19937 order(7);
        std::vector<std::size_t> visits(seen.size());
        std::iota(visits.begin(), visits.end(), std::size_t{0});
        std::ranges::shuffle(visits, order);
        for (const std::size_t visit : visits) {
            expect(recording.seek(seen[visit].first).has_value());
            expect(recording.run().digest() == seen[visit].second) << "at turn " << visit;
        }
        // Played forward frame by frame, the taken list is each frame's transitions (those at the instant a seek
        // back lands on are its replay's, not a frame's).
        expect(recording.seek(0).has_value());
        std::size_t taken = 0;
        for (int frame = 1; frame <= 60; ++frame) {
            expect(recording.seek(flicks(frame * 0.07)).has_value());
            taken += recording.run().taken().size();
        }
        const auto after_zero = std::ranges::count_if(live.taken(), [](const sc::Taken& one) { return one.at > 0; });
        expect(eq(taken, static_cast<std::size_t>(after_zero)));
    };

    "a player writing at its present: the cursor stays, and its next seek's taken list holds what the write took"_test = [] {
        const Button m = button();
        sc::Recording recording(m.chart);
        expect(recording.seek(flicks(1)).has_value());
        expect(recording.set(flicks(1), m.hovered, 1).has_value());
        expect(recording.seek(flicks(1)).has_value());
        expect(eq(recording.run().taken().size(), std::size_t{1}) && recording.run().taken()[0].at == flicks(1)) << "idle → hover, at the write";
        expect(recording.fire(flicks(1), m.press).has_value());  // a second write at the same instant
        expect(recording.seek(flicks(1)).has_value());
        expect(eq(recording.run().taken().size(), std::size_t{1}) && recording.run().active(m.pressed));
    };

    "a write before the latest change starts a new branch there"_test = [] {
        const Button m = button();
        sc::Recording recording(m.chart, {.every = 2});
        expect(recording.set(flicks(1), m.hovered, 1).has_value());
        expect(recording.set(flicks(2), m.hovered, 0).has_value());
        expect(recording.set(flicks(3), m.hovered, 1).has_value());
        expect(recording.set(flicks(1.5), m.hovered, 0).has_value());  // the changes at 2 and 3 forgotten
        expect(eq(recording.changes().size(), std::size_t{2}) && recording.latest() == flicks(1.5));
        expect(recording.seek(flicks(4)).has_value());
        expect(recording.run().active(m.idle) && recording.run().entered(m.idle) == flicks(1.5));
    };

    "retention: what is older than `keep` folds into a checkpoint; a seek before it is refused with its way out"_test = [] {
        const Button m = button();
        sc::Recording recording(m.chart, {.keep = flicks(1), .every = 2});
        for (int turn = 0; turn < 400; ++turn) expect(recording.set(flicks(turn * 0.1), m.hovered, turn % 2).has_value());
        expect(recording.changes().size() < 20u) << recording.changes().size();
        expect(recording.earliest() >= flicks(38.9) - flicks(1) - flicks(0.2)) << recording.earliest();
        const auto refused = recording.seek(flicks(5));
        expect(!refused && refused.error().code == sc::Errc::not_kept && !refused.error().way().empty());
        expect(recording.seek(recording.latest()).has_value());
        expect(recording.run().active(m.idle) || recording.run().active(m.hover));
        const auto late = recording.set(flicks(1), m.hovered, 1);
        expect(!late && late.error().code == sc::Errc::not_kept);
    };

    "a gesture (CV1.1): a choice input, an internal transition, effects in SCXML's order, a batch that answers whether it was taken"_test = [] {
        sc::Builder b;
        const auto present = b.boolean("hit.present");
        const auto kind = b.choice("hit.kind", {"workspace", "note"});
        const auto down = b.event("pointer_down"), move = b.event("pointer_move"), up = b.event("pointer_up");
        const auto idle = b.state("idle"), dragging = b.state("dragging");
        b.transition({.from = idle, .to = dragging, .on = down, .when = Condition::is(present) && Condition::compare(kind, sc::Compare::equal, 1)});
        b.transition({.from = dragging, .to = dragging, .on = move, .internal = true});
        b.transition({.from = dragging, .to = idle, .on = up});
        auto chart = b.build();
        expect(fatal(chart.has_value())) << (chart ? "" : chart.error().text());
        expect(chart->choice(kind, "note") == 2.0 && chart->choice(kind, "other") == 0.0 && chart->choices(kind).size() == 2u);
        sc::Run run(*chart, 0, {.effects = 64});
        expect(run.effects().size() == 1u && run.effects()[0].kind == sc::Effect::Kind::enter && run.effects()[0].index == idle.index) << "the initial entry";
        run.clear_effects();
        // A press on a note: not taken (the claim passes); on the workspace: taken, idle exited, the transition, dragging entered.
        const std::array<sc::Write, 2> on_note{{{present, 1}, {kind, 2}}};
        expect(!run.apply(on_note, down) && run.active(idle) && run.effects().empty());
        const std::array<sc::Write, 2> on_workspace{{{present, 1}, {kind, 1}}};
        expect(run.apply(on_workspace, down) && run.active(dragging));
        const std::vector<sc::Effect> pressed(run.effects().begin(), run.effects().end());
        expect(fatal(pressed.size() == 3u));
        expect(pressed[0].kind == sc::Effect::Kind::exit && pressed[0].index == idle.index);
        expect(pressed[1].kind == sc::Effect::Kind::transition && pressed[1].index == 0);
        expect(pressed[2].kind == sc::Effect::Kind::enter && pressed[2].index == dragging.index);
        run.clear_effects();
        // A move: the internal transition alone — nothing exited or entered, the state entered when it was.
        const auto entered = run.entered(dragging);
        run.advance(flicks(0.1));
        expect(run.apply({}, move) && run.active(dragging) && run.entered(dragging) == entered);
        expect(run.effects().size() == 1u && run.effects()[0].kind == sc::Effect::Kind::transition && run.effects()[0].index == 1);
        expect(run.effects()[0].at == flicks(0.1) && pressed[0].at == 0) << "each effect at its step's instant";
        // A recording asked for effects: a seek forward holds what it passed, each at its instant; a seek back none.
        sc::Recording recording(*chart, {.every = 1}, 0, {.effects = 64});
        expect(recording.apply(flicks(0.2), on_workspace, down).has_value() && recording.apply(flicks(0.4), {}, move).has_value());
        expect(recording.seek(flicks(0.1)).has_value() && recording.run().effects().empty());
        expect(recording.seek(flicks(0.5)).has_value());
        const auto passed = recording.run().effects();
        expect(passed.size() == 4u && passed.front().at == flicks(0.2) && passed.back().kind == sc::Effect::Kind::transition && passed.back().at == flicks(0.4));
        expect(recording.seek(flicks(0.3)).has_value() && recording.run().effects().empty() && recording.run().active(dragging)) << "back: restored from its checkpoint";
        // A refused chart: an internal transition without an event; a choice compared with no name of its.
        sc::Builder wrong;
        const auto alone = wrong.state("alone");
        wrong.transition({.from = alone, .to = alone, .internal = true});
        expect(!wrong.build().has_value() && wrong.build().error().code == sc::Errc::internal);
        sc::Builder far;
        const auto picked = far.choice("picked", {"a", "b"});
        const auto one = far.state("one"), two = far.state("two");
        far.transition({.from = one, .to = two, .when = Condition::compare(picked, sc::Compare::equal, 3)});
        expect(!far.build().has_value() && far.build().error().code == sc::Errc::condition);
    };

    "a batch is recorded as one: replayed and sought, the same run as the one that wrote it"_test = [] {
        sc::Builder b;
        const auto x = b.number("pointer.x"), pressed = b.boolean("press");
        const auto down = b.event("down");
        const auto idle = b.state("idle"), far_right = b.state("far");
        b.transition({.from = idle, .to = far_right, .on = down, .when = Condition::is(pressed) && Condition::compare(x, sc::Compare::greater, 100)});
        b.transition({.from = far_right, .to = idle, .when = !Condition::is(pressed)});
        auto chart = b.build();
        expect(fatal(chart.has_value()));
        sc::Recording recording(*chart, {.every = 2});
        const std::array<sc::Write, 2> press{{{x, 140}, {pressed, 1}}};
        expect(recording.apply(flicks(0.5), press, down).has_value());
        const std::array<sc::Write, 1> release{{{pressed, 0}}};
        expect(recording.apply(flicks(1), release).has_value());
        sc::Run live(*chart);
        live.advance(flicks(0.5));
        (void)live.apply(press, down);
        expect(live.active(far_right));
        sc::Run later = live;
        later.advance(flicks(0.75));
        expect(recording.seek(flicks(0.75)).has_value() && recording.run().active(far_right) && recording.run().same(later)) << "a batch replayed whole";
        expect(recording.seek(flicks(2)).has_value() && recording.run().active(idle));
        sc::Run back = live;
        back.advance(flicks(0.6));
        expect(recording.seek(flicks(0.6)).has_value() && recording.run().same(back)) << "sought back to the batch, from a checkpoint";
    };

    "a run carried over to a changed chart (CV1.9): what kept its name goes on, what is new is entered"_test = [] {
        sc::Builder first;
        const auto held = first.boolean("held");
        const auto speed = first.number("speed", 1);
        const auto tool = first.choice("tool", {"pen", "brush"});
        const auto level = first.number("level", 5);
        const auto idle = first.state("idle"), drag = first.state("drag");
        const auto near = first.state("near", drag), far = first.state("far", drag);
        first.transition({.from = idle, .to = drag, .when = Condition::is(held)});
        first.transition({.from = near, .to = far, .when = Condition::compare(speed, sc::Compare::greater, 2)});
        const auto before = first.build();
        expect(fatal(before.has_value())) << (before ? "" : before.error().text());
        sc::Run run(*before);
        run.advance(flicks(0.5));
        run.set(held, 1);
        run.set(tool, 2);
        run.set(level, 9);
        run.advance(flicks(0.75));
        run.set(speed, 3);
        run.advance(flicks(1));
        expect(fatal(run.active(far) && run.entered(drag) == flicks(0.5) && run.entered(far) == flicks(0.75)));

        // The same states in another order, one more beside them; `tool`'s names in another order; `level` now a truth.
        const auto changed = [&](bool with_far, auto&& check) {
            sc::Builder next;
            const auto names = next.choice("tool", {"brush", "eraser", "pen"});
            const auto truth = next.boolean("level");
            const auto fast = next.number("speed", 1);
            const auto added = next.number("added", 7);
            const auto root_drag = next.state("drag");
            const auto rest = next.state("idle");
            const auto start = next.state("near", root_drag);
            const auto away = with_far ? next.state("far", root_drag) : next.state("gone", root_drag);
            next.transition({.from = root_drag, .to = rest, .on = next.event("up")});
            const auto after = next.build();
            expect(fatal(after.has_value())) << (after ? "" : after.error().text());
            sc::Run carried(*after, run, {.effects = 16});
            expect(eq(carried.now(), run.now()) && eq(carried.value(fast), 3.0) && eq(carried.value(added), 7.0));
            expect(eq(carried.value(names), 1.0)) << "`brush`, by its name";
            expect(eq(carried.value(truth), 0.0)) << "another kind: its initial value";
            expect(carried.active(root_drag) && !carried.active(rest) && carried.entered(root_drag) == flicks(0.5));
            check(carried, start, away);
        };
        changed(true, [](const sc::Run& carried, sc::StateId start, sc::StateId away) {
            expect(carried.active(away) && !carried.active(start) && carried.entered(away) == flicks(0.75));
            expect(carried.effects().empty()) << "nothing entered: nothing to do again";
        });
        changed(false, [](const sc::Run& carried, sc::StateId start, sc::StateId away) {
            expect(carried.active(start) && !carried.active(away) && carried.entered(start) == flicks(1)) << "its state is gone: the initial one, entered now";
            expect(eq(carried.effects().size(), std::size_t{1}) && carried.effects()[0].kind == sc::Effect::Kind::enter && carried.effects()[0].index == start.index);
        });
        // What the new chart enables at once is taken: a state `drag` leaves while `speed` is above 2.
        sc::Builder leaving;
        const auto pace = leaving.number("speed", 0);
        const auto still = leaving.state("idle"), dragging = leaving.state("drag");
        leaving.transition({.from = dragging, .to = still, .when = Condition::compare(pace, sc::Compare::greater, 2)});
        const auto left = leaving.build();
        expect(fatal(left.has_value()));
        expect(sc::Run(*left, run).active(still));
    };

    "a condition from a tree (CV1.4): dotted names, choices by name, truths beside arithmetic, refusals with the nearest"_test = [] {
        sc::Builder b;
        const auto alt = b.boolean("mods.alt");
        const auto x = b.number("pointer.x"), from = b.number("press.x");
        const auto kind = b.choice("hit.kind", {"workspace", "note"});
        const auto down = b.event("down");
        const auto idle = b.state("idle"), dragging = b.state("dragging");
        const auto tree = [&](std::string_view text) {
            auto parsed = mlibs::expr::parse(text);
            expect(fatal(parsed.has_value()));
            return b.condition(*parsed, std::string(text));
        };
        // Lowered: comparisons and truths only, a choice by its name.
        auto simple = tree("hit.kind == 'note' && !mods.alt");
        expect(fatal(simple.has_value())) << (simple ? "" : simple.error().text());
        expect(simple->programs().empty() && simple->source() == "hit.kind == 'note' && !mods.alt");
        // Compiled: a truth beside arithmetic (a boolean read as its truth in the predicate).
        auto travelled = tree("mods.alt && pointer.x > press.x + 4");
        expect(fatal(travelled.has_value())) << (travelled ? "" : travelled.error().text());
        expect(travelled->programs().size() == 1u);
        b.transition({.from = idle, .to = dragging, .on = down, .when = std::move(*travelled)});
        auto chart = b.build();
        expect(fatal(chart.has_value())) << (chart ? "" : chart.error().text());
        sc::Run run(*chart);
        const std::array<sc::Write, 3> near{{{alt, 1}, {x, 103}, {from, 100}}};
        expect(!run.apply(near, down) && run.active(idle)) << "3 is not past 4";
        const std::array<sc::Write, 3> far{{{alt, 1}, {x, 105}, {from, 100}}};
        expect(run.apply(far, down) && run.active(dragging));
        (void)kind;
        // Refused: a name that is no input, a name the choice lacks, a text where a number is wanted.
        const auto unknown = tree("pointr.x > 3");
        expect(!unknown && unknown.error().code == sc::Errc::condition && unknown.error().message.contains("did you mean `pointer.x`?")) << (unknown ? "" : unknown.error().message);
        const auto lacking = tree("hit.kind == 'notes'");
        expect(!lacking && lacking.error().message.contains("did you mean `note`?"));
        const auto text = tree("pointer.x > 'far'");
        expect(!text.has_value());
    };
}};
