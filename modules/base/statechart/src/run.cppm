// mlibs.statechart:run — a chart running: its active states, its inputs' values and when each state was entered, at
// an instant. Writes (an input set, a trigger fired, an event sent) happen at the run's present; `advance` moves the
// present on, taking each dwell that falls due on the way at its own instant. The same writes at the same instants
// give the same run, bit for bit; nothing allocates once it is made.
//
//     mlibs::statechart::Run run(*chart);
//     run.set(hovered, 1);                   // at the present: enabled transitions taken until none is
//     run.advance(flicks(0.5));              // half a second on; a dwell due at 0.1 s taken at 0.1 s
//     run.active(hover);                     // and when: run.entered(hover)
//
// Semantics (the statechart's, as SCXML has them): a step takes, for each active atomic state in document order, the
// first enabled transition leaving it or its nearest ancestor that has one, unless an earlier one exits a state it
// would; it exits the states below each transition's domain, deepest first, and enters the target's path and its
// initial descendants (a parallel state's regions all). A transition from the chart (from every state) is not taken
// while its target is active. An event is taken in one step; after it, and after an input
// changes, steps without an event follow until none is enabled. A trigger is 1 during the steps of the write that
// fired it.
export module mlibs.statechart:run;

import std;
import :chart;

export namespace mlibs::statechart {

// A transition taken, and when.
struct Taken {
    std::uint16_t transition = 0;
    Flicks        at = 0;
};

// What a step did, in SCXML's order: the states it exited (deepest first), the transitions it took (in order), then
// the states it entered (shallowest first). A host runs its own actions for each — a state's exit and entry, a
// transition's — in this order; the run knows nothing of them. A step's effects share its instant.
struct Effect {
    enum class Kind : std::uint8_t { exit, transition, enter };
    Kind          kind = Kind::enter;
    std::uint16_t index = 0;  // the state's, or the transition's
    Flicks        at = 0;
};

// An input written in a batch (`Run::apply`).
struct Write {
    InputId input{};
    double  value = 0;
};

struct RunOptions {
    // How many taken transitions are kept until `clear_taken`; further ones are counted in `lost()`.
    std::size_t taken = 256;
    // How many effects are kept until `clear_effects` (further ones counted in `effects_lost()`); 0: none kept — a host
    // that runs no actions of its own.
    std::size_t effects = 0;
    // The most steps one write takes (a chart whose transitions enable each other forever stops there: `stalled()`).
    std::size_t steps = 1024;
};

class Run {
public:
    // The chart entered at `start`: its initial configuration, every input at its initial value. The chart outlives
    // the run.
    explicit Run(const Chart& chart, Flicks start = 0, RunOptions options = {});
    // The chart carried on from `before`, a run of another chart (the file it was read from changed under it), at its
    // present: each state `before` has active by a name this chart has stays active, entered when it was; a compound
    // state none of whose children was active enters its initial one, a parallel state all of its regions (these
    // entries are effects). An input takes the value of `before`'s by the same name and kind (a choice by the name it
    // holds; a trigger 0); any other its initial value. Then the steps the configuration enables at once. `before`'s
    // chart is read only while this is made.
    Run(const Chart& chart, const Run& before, RunOptions options = {});
    // A copy keeps the capacities a run reserves, so a copy (a checkpoint restored) steps without allocating.
    Run(const Run& other);
    Run& operator=(const Run& other);
    Run(Run&&) noexcept = default;
    Run& operator=(Run&&) noexcept = default;
    ~Run() = default;

    [[nodiscard]] const Chart& chart() const noexcept { return *chart_; }
    [[nodiscard]] Flicks now() const noexcept { return now_; }
    [[nodiscard]] bool active(StateId state) const noexcept { return active_[state.index] != 0; }
    // When an active state was last entered (for one not active, when it last was).
    [[nodiscard]] Flicks entered(StateId state) const noexcept { return entered_[state.index]; }
    [[nodiscard]] double value(InputId input) const noexcept { return values_[input.index]; }

    // An input's value (a boolean's 0 or 1) at the present, and the transitions it enables taken.
    void set(InputId input, double value) noexcept;
    // A trigger fired at the present: 1 for the steps this write takes, then 0.
    void fire(InputId trigger) noexcept;
    // An event sent at the present: one step that takes it, then the steps without one.
    void send(EventId event) noexcept;
    // A batch at the present: every input written first, then one step with the event (if any), then the steps without
    // one until none is enabled — what a host's one event with its data is. A trigger written 1 is 1 for these steps
    // only. Whether any transition was taken (the event answered: a host's claim).
    bool apply(std::span<const Write> writes, std::optional<EventId> event = std::nullopt) noexcept;
    // The two halves of `apply`, as a recording keeps a batch: an input written without a step, and the steps.
    void stage(InputId input, double value) noexcept;
    bool commit(std::optional<EventId> event) noexcept;
    // The present moved on to `to` (no earlier than now): every dwell that falls due before it taken at its instant.
    void advance(Flicks to) noexcept;

    // The transitions taken since the last `clear_taken`, in order; `lost()` counts those past the bound since then.
    [[nodiscard]] std::span<const Taken> taken() const noexcept { return taken_; }
    void clear_taken() noexcept {
        taken_.clear();
        lost_ = 0;
    }
    // What the steps since the last `clear_effects` did, in order: the initial configuration's entries first;
    // `effects_lost()` counts those past the bound since then (the newest are the ones lost).
    [[nodiscard]] std::span<const Effect> effects() const noexcept { return effects_; }
    void clear_effects() noexcept {
        effects_.clear();
        effects_lost_ = 0;
    }
    [[nodiscard]] std::size_t effects_lost() const noexcept { return effects_lost_; }
    [[nodiscard]] std::size_t lost() const noexcept { return lost_; }
    // Whether a write reached `RunOptions::steps` with a transition still enabled (a cycle of enabled transitions).
    [[nodiscard]] bool stalled() const noexcept { return stalled_; }

    // The run's state as one number (its active states, when each was entered, its values, its present): two runs
    // with the same writes at the same instants have the same.
    [[nodiscard]] std::uint64_t digest() const noexcept;
    // The same state (what `digest` covers), the taken list aside.
    [[nodiscard]] bool same(const Run& other) const noexcept;

    // The run's state as plain data (what `digest` covers): kept outside the process, and started again from. An
    // image of another chart's size is refused by `restore`; the taken list is not part of it.
    struct Image {
        Flicks                    now = 0;
        std::vector<std::uint8_t> active;   // by state
        std::vector<Flicks>       entered;  // by state
        std::vector<double>       values;   // by input
    };
    [[nodiscard]] Image image() const;
    // The same into an image kept: no allocation when it was one of this chart.
    void image(Image& out) const;
    // The run as `image` says: its tables the chart's size (else false and nothing changed). No allocation; the taken list is cleared.
    bool restore(const Image& image) noexcept;

private:
    void reserve();
    [[nodiscard]] bool holds(const Condition& condition) const noexcept;
    [[nodiscard]] bool enabled(std::size_t transition, std::optional<EventId> event) const noexcept;
    bool step(std::optional<EventId> event) noexcept;
    void settle() noexcept;
    void enter(StateId state) noexcept;
    void enter_default(StateId state) noexcept;
    void carry(const Run& before) noexcept;
    void effect(Effect::Kind kind, std::uint16_t index) noexcept;

    const Chart*                chart_;
    RunOptions                  options_;
    Flicks                      now_ = 0;
    std::vector<std::uint8_t>   active_;
    std::vector<Flicks>         entered_;
    std::vector<double>         values_;
    // A predicate's record: the inputs copied, then its truth (sized once; a condition is read on a const run).
    mutable std::vector<double> record_;
    std::vector<Taken>          taken_;
    std::vector<Effect>         effects_;
    std::size_t                 lost_ = 0;
    std::size_t                 effects_lost_ = 0;
    std::uint64_t               moves_ = 0;  // transitions taken, ever (what `commit` compares)
    bool                        stalled_ = false;
    // Scratch, sized once: a step's transitions, the states it exits, the states left to enter, a target's path.
    std::vector<std::uint16_t>  selected_;
    std::vector<std::uint8_t>   exiting_;
    std::vector<StateId>        pending_;
    std::vector<StateId>        path_;
};

}  // namespace mlibs::statechart
