// An animation state machine driven by signals (OM7, D-358): an input follows its signal from the write on, a trigger
// fires as its count rises, a bound property's signal takes the machine's value after each write and advance, a
// two-way property written by a person writes its input back through the map's inverse, and a one-way one set by
// someone else is refused and published again.
import std;
import omui.hanim;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace hm = hanim::machine;
namespace sc = mlibs::statechart;

namespace {

struct Card {
    std::shared_ptr<hm::Description> description;
    sc::InputId hovered, speed, press;
    sc::StateId idle, hover, pressed;
};

// A card: idle ⇄ hover on `hovered`; a press from hover for 0.3 s; glow bound to hovered (one way), lean to speed
// (both ways, 0–10 onto −1–1).
Card card() {
    sc::Builder b;
    Card out;
    out.hovered = b.boolean("hovered");
    out.speed = b.number("speed");
    out.press = b.trigger("press");
    out.idle = b.state("idle");
    out.hover = b.state("hover");
    out.pressed = b.state("pressed");
    b.transition({.from = out.idle, .to = out.hover, .when = sc::Condition::is(out.hovered)});
    b.transition({.from = out.hover, .to = out.idle, .when = !sc::Condition::is(out.hovered)});
    b.transition({.from = out.hover, .to = out.pressed, .when = sc::Condition::fired(out.press)});
    b.transition({.from = out.pressed, .to = out.hover, .after = sc::flicks(0.3)});
    auto chart = b.build();
    expect(fatal(chart.has_value()));
    out.description = std::make_shared<hm::Description>();
    out.description->chart = std::move(*chart);
    out.description->plays = {std::nullopt, hm::Play{.source = 0}, hm::Play{.source = 1}, hm::Play{.source = 2, .length = hanim::seconds{0.3}, .loop = false}};
    out.description->bindings = {
        {.property = "glow", .input = out.hovered, .map = {.kind = hm::Map::Kind::range, .from0 = 0, .from1 = 1, .to0 = 0, .to1 = 8}},
        {.property = "lean", .input = out.speed, .map = {.kind = hm::Map::Kind::range, .from0 = 0, .from1 = 10, .to0 = -1, .to1 = 1}, .both_ways = true},
    };
    return out;
}

}  // namespace

static UTest cases{"omui.hanim machine", [] {
    "signals drive the inputs; the bound properties follow after each write and advance"_test = [] {
        const Card c = card();
        auto machine = hm::Machine::start(c.description);
        expect(fatal(machine.has_value()));
        auto hovered = omui::signal(false);
        auto presses = omui::signal(std::uint64_t{0});
        auto glow = omui::signal(-1.0);
        omui::animation::MachineSignals driven(*machine);
        driven.input(c.hovered, hovered);
        driven.trigger(c.press, presses);
        driven.property(0, glow);
        expect(glow.peek() == 0) << "published when bound: " << glow.peek();
        hovered.set(true);
        expect(machine->run().active(c.hover) && machine->run().value(c.hovered) == 1);
        expect(glow.peek() == 8) << "the write's value, at once";
        driven.advance(hanim::seconds{0.5});
        presses.set(1);
        expect(machine->run().active(c.pressed)) << "a press counted fires the trigger";
        driven.advance(hanim::seconds{0.35});
        expect(machine->run().active(c.hover)) << "its 0.3 s dwell";
        hovered.set(false);
        expect(machine->run().active(c.idle) && glow.peek() == 0);
        expect(!driven.refused().has_value());
    };

    "a two-way property written by a person writes its input back; a one-way one is refused and published again"_test = [] {
        const Card c = card();
        auto machine = hm::Machine::start(c.description);
        expect(fatal(machine.has_value()));
        auto speed = omui::signal(2.5);
        auto lean = omui::signal(0.0);
        auto glow = omui::signal(0.0);
        omui::animation::MachineSignals driven(*machine);
        driven.input(c.speed, speed);
        driven.property(1, lean);
        driven.property(0, glow);
        expect(std::abs(lean.peek() - (-0.5)) < 1e-12) << lean.peek();
        lean.set(0.6);  // a person's drag
        expect(std::abs(machine->run().value(c.speed) - 8) < 1e-9) << machine->run().value(c.speed);
        expect(std::abs(lean.peek() - 0.6) < 1e-12) << "the machine's value, the same";
        expect(std::abs(speed.peek() - 8) < 1e-9) << "the input's signal follows: " << speed.peek();
        expect(!driven.refused().has_value());
        glow.set(3);  // someone else, on a property the machine drives
        expect(driven.refused().has_value() && driven.refused()->contains("one way")) << driven.refused().value_or("");
        expect(glow.peek() == 0) << "published again";
    };
}};
