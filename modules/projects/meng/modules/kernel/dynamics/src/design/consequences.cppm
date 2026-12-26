// meng.dynamics.design:consequences — what a world's design leads to, asked and not played (the world plan §5.7;
// D-391). A world is a value and its kernel is deterministic, so a design has one future: its events (two entities
// beginning or ending to touch, how fast, where), the difference between two designs run from the same start (the
// first step they part, who is elsewhere, the events only one has), whether its expectations hold, and why an event
// happened (the events before it that set its entities moving). All are reads; a run is kept by the world's hash and
// asked again from where it stopped when a call's budget ends first.
export module meng.dynamics.design:consequences;

import std;
import mlibs.json;
import :world;

export namespace meng::dynamics::design {

// An event of a run: two bodies began (`touch`) or ended (`part`) touching at a step — their shapes within 2 cm of
// each other, asleep or awake (rigid3's `touching`).
struct Mark {
    std::uint64_t step = 0;
    double time = 0;  // seconds
    std::string kind;  // "touch", "part"
    std::string one, other;
    double speed = 0;  // how fast they closed (a touch)
    std::array<double, 3> point{0, 0, 0};
};

// What is done to the world at a step of a run, in the kernel's words (a playtest's actions, translated by whoever
// plays): the entity's character told to walk (held until told otherwise) or to jump, or its body pushed (N·s).
struct Input {
    std::uint64_t step = 0;
    std::string entity;
    std::optional<std::array<double, 3>> walk, push;
    std::optional<double> jump;  // m/s
};
// Inputs read from a request's `inputs` ([{step, entity, walk?, jump?, push?}]). Error: each problem at its pointer.
[[nodiscard]] std::expected<std::vector<Input>, std::vector<std::string>> read_inputs(const mlibs::json::Node& inputs);

// A run of a world from its start: its events, each entity's place each `every` steps, the state's hash each step.
struct Run {
    std::uint64_t steps = 0;
    int hz = 60;
    std::vector<Mark> marks;
    std::vector<std::uint64_t> hashes;  // after each step
    std::vector<std::pair<std::string, std::vector<std::array<double, 3>>>> places;  // by entity: at step 0, every, 2·every …
    std::size_t every = 1;
    bool complete = true;               // false: the budget ended before `steps` (asked again, it goes on)
    std::vector<std::uint8_t> saved;    // the world where it stopped: what a run asked again goes on from
};

// The world run for `steps`, within `budget` (none: to the end), going on from `before` where it stopped (the same
// world and inputs), each input done before the step it names. Error: it does not build, or an input names no entity.
[[nodiscard]] std::expected<Run, std::string> run(const WorldSpec& world, std::uint64_t steps, std::size_t every = 1,
                                                  std::optional<std::chrono::milliseconds> budget = std::nullopt, const Run* before = nullptr,
                                                  std::span<const Input> inputs = {});

// Two designs run from the same start, side by side.
struct Difference {
    std::optional<std::uint64_t> parted;  // the first step whose state differs (none: the same to the end)
    std::vector<std::pair<std::string, double>> moved;  // at the end: who is elsewhere, and how far (m)
    std::vector<Mark> only_before, only_after;          // events one has and the other not (by kind and entities)
};
[[nodiscard]] Difference compare(const Run& before, const Run& after, double tolerance = 1e-3);

// An expectation as data: at `at` seconds, the entity `of`'s `value` (`x`, `y`, `z`, `speed`, or `touching`) `is`
// `above`, `below` or `near` `than` (a number, or for `touching` an entity's id that it `is` touching or not). Or as a
// predicate (`holds`, mlibs.expr's text over every entity's `x`, `y`, `z` and `speed` and the `time`:
// `crate.y < 0.6 && hero.x > 2`), at `at` — or by `by`: at some moment up to it. Either has its `owner` (who asked for
// it), said back with its verdict.
struct Expectation {
    std::string id, owner;
    double at = 0;
    std::optional<double> by;  // a predicate: it holds at some moment up to this
    std::string of, value, is;
    std::string than;  // a number or an id, as written
    std::string holds;  // a predicate, as written
};
struct Verdict {
    std::string id, owner;
    bool held = false;
    std::string actual, why;
};
// The world's expectations read from its value (`expectations`). Error: each problem at its pointer.
[[nodiscard]] std::expected<std::vector<Expectation>, std::vector<std::string>> read_expectations(const mlibs::json::Node& world);
// Each checked on a run long enough for it.
[[nodiscard]] std::vector<Verdict> check(const Run& run, const WorldSpec& world, std::span<const Expectation> expectations);

// Why an event happened: the events before it, back through each entity it involves, latest first.
[[nodiscard]] std::vector<Mark> why(const Run& run, std::size_t mark, std::size_t depth = 16);

}  // namespace meng::dynamics::design
