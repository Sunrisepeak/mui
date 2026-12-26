// mlibs.statechart's budget: a run's writes and time, and a recording's seeks, allocate nothing once made (a program
// of its own: it counts every allocation through operator new).
import std;
import mcpplibs.mtest;
import mlibs.statechart;
import mlibs.statechart.json;

using namespace mcpplibs::mtest;
namespace sc = mlibs::statechart;

namespace {
std::atomic<std::size_t> allocations{0};
}
void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    if (auto* p = std::malloc(size ? size : 1)) return p;
    std::abort();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {

// Two regions (a gait and a stance), a trigger, an event, dwells and conditions over a number.
struct Machine {
    sc::Chart chart;
    sc::InputId speed, jump;
    sc::EventId land;
};

Machine machine() {
    sc::Builder b;
    Machine out{};
    out.speed = b.number("speed");
    out.jump = b.trigger("jump");
    out.land = b.event("land");
    const auto body = b.parallel("body");
    const auto gait = b.state("gait", body), stance = b.state("stance", body);
    const auto idle = b.state("idle", gait), walk = b.state("walk", gait), run = b.state("run", gait);
    const auto ground = b.state("ground", stance), air = b.state("air", stance);
    using sc::Compare;
    using sc::Condition;
    b.transition({.from = idle, .to = walk, .when = Condition::compare(out.speed, Compare::greater, 0.1)});
    b.transition({.from = walk, .to = run, .when = Condition::compare(out.speed, Compare::greater_equal, 3), .after = sc::flicks(0.1)});
    b.transition({.from = walk, .to = idle, .when = Condition::compare(out.speed, Compare::less_equal, 0.1)});
    b.transition({.from = run, .to = idle, .when = Condition::compare(out.speed, Compare::less_equal, 0.1)});
    b.transition({.from = ground, .to = air, .when = Condition::fired(out.jump)});
    b.transition({.from = air, .to = ground, .on = out.land});
    b.transition({.from = air, .to = ground, .after = sc::flicks(1.5)});
    auto chart = b.build();
    expect(chart.has_value()) << (chart ? "" : chart.error().text());
    out.chart = std::move(*chart);
    return out;
}

}  // namespace

UTest cases{"statechart allocation", [] {
    "a run's writes and time allocate nothing"_test = [] {
        const Machine m = machine();
        sc::Run run(m.chart);
        const std::size_t before = allocations.load();
        for (int frame = 0; frame < 2000; ++frame) {
            run.advance(sc::flicks(frame / 120.0));
            run.set(m.speed, (frame % 240) / 40.0);
            if (frame % 90 == 0) run.fire(m.jump);
            if (frame % 90 == 30) run.send(m.land);
            if (frame % 60 == 0) run.clear_taken();
        }
        const std::size_t made = allocations.load() - before;
        expect(eq(made, std::size_t{0}));
        expect(!run.stalled() && run.lost() == 0u);
    };

    "a host's batches with their effects allocate nothing (CV1.1)"_test = [] {
        const Machine m = machine();
        sc::Run run(m.chart, 0, {.effects = 128});
        const std::size_t before = allocations.load();
        std::size_t effects = 0;
        for (int frame = 0; frame < 2000; ++frame) {
            run.advance(sc::flicks(frame / 120.0));
            const std::array<sc::Write, 2> writes{{{m.speed, (frame % 240) / 40.0}, {m.jump, frame % 90 == 0 ? 1.0 : 0.0}}};
            (void)run.apply(writes, frame % 90 == 30 ? std::optional<sc::EventId>(m.land) : std::nullopt);
            effects += run.effects().size();
            run.clear_effects();
            run.clear_taken();
        }
        const std::size_t made = allocations.load() - before;
        expect(eq(made, std::size_t{0}));
        expect(effects > 0u && run.effects_lost() == 0u && !run.stalled());
    };

    "a predicate's condition allocates nothing as it runs (CV1.2)"_test = [] {
        auto chart = sc::read(R"json({"inputs":[{"name":"speed","type":"number"},{"name":"limit","type":"number","initial":2}],"states":[{"name":"slow"},{"name":"fast"}],)json"
                              R"json("transitions":[{"from":"slow","to":"fast","when":"speed > limit * 1.5 + min(1, limit)"},)json"
                              R"json({"from":"fast","to":"slow","when":"speed * 2 < limit"}]})json",
                              "predicate.json");
        expect(fatal(chart.has_value())) << (chart ? "" : chart.error().text());
        sc::Run run(*chart);
        const auto speed = *chart->input("speed");
        const std::size_t before = allocations.load();
        std::size_t fast = 0;
        for (int frame = 0; frame < 2000; ++frame) {
            run.set(speed, (frame % 100) / 10.0);
            fast += run.active(*chart->state("fast")) ? 1 : 0;
            run.clear_taken();
        }
        const std::size_t made = allocations.load() - before;
        expect(eq(made, std::size_t{0}));
        expect(fast > 0u && fast < 2000u);
    };

    "a recording's seeks allocate nothing once its checkpoints exist"_test = [] {
        const Machine m = machine();
        sc::Recording recording(m.chart, {.every = 16});
        for (int frame = 0; frame < 2000; ++frame) {
            if (frame % 7 == 0) expect(recording.set(sc::flicks(frame / 120.0), m.speed, (frame % 240) / 40.0).has_value());
            if (frame % 90 == 0) expect(recording.fire(sc::flicks(frame / 120.0), m.jump).has_value());
        }
        expect(recording.seek(sc::flicks(1)).has_value());  // the cursor's tables take their size once
        const std::size_t before = allocations.load();
        std::uint64_t mixed = 0;
        bool reached = true;
        for (int visit = 0; visit < 500; ++visit) {
            reached = recording.seek(sc::flicks(((visit * 37) % 2000) / 120.0)).has_value() && reached;
            mixed ^= recording.run().digest();
        }
        const std::size_t made = allocations.load() - before;
        expect(reached);
        expect(eq(made, std::size_t{0})) << mixed;
    };

    "a recording with room for what it keeps is written to every frame for minutes and allocates nothing"_test = [] {
        const Machine m = machine();
        sc::Recording recording(m.chart, {.keep = sc::flicks(0.25), .every = 16});
        recording.reserve(64);  // 0.25 s of two writes a frame, and a checkpoint's more
        const std::size_t before = allocations.load();
        std::size_t most = 0;
        bool reached = true;
        for (int frame = 0; frame < 20000; ++frame) {
            const sc::Flicks at = sc::flicks(frame / 60.0);
            const std::array<sc::Write, 1> writes{{{m.speed, (frame % 240) / 40.0}}};
            reached = recording.apply(at, writes).has_value() && recording.seek(at).has_value() && reached;
            most = std::max(most, recording.checkpoints());
        }
        const std::size_t made = allocations.load() - before;
        expect(reached);
        expect(eq(made, std::size_t{0}));
        expect(le(most, std::size_t{4})) << "what is older folds into one checkpoint";
    };
}};
