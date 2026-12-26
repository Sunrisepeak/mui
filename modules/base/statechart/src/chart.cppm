// mlibs.statechart:chart — a chart's structure: states in a tree (a compound state has one active child, a parallel
// state all of its children), typed inputs, events, and transitions between states. Built by `Builder` and checked
// once; a `Chart` is immutable after.
//
//     mlibs::statechart::Builder b;
//     const auto hovered = b.boolean("hovered");
//     const auto idle = b.state("idle"), hover = b.state("hover");
//     b.transition({.from = idle, .to = hover, .when = Condition::is(hovered)});
//     b.transition({.from = hover, .to = idle, .when = !Condition::is(hovered), .after = flicks(0.1)});
//     auto chart = b.build();   // std::expected<Chart, Error>
export module mlibs.statechart:chart;

import std;
import mlibs.expr;
import mlibs.time;
import mlibs.error;

export namespace mlibs::statechart {

// Instants and durations are exact (mlibs.time's flicks): a run is a function of them, the same on every machine.
using Flicks = mlibs::time::Flicks;

// Indices into a chart's tables, valid for the chart that made them.
struct StateId {
    std::uint16_t index = 0;
    bool operator==(const StateId&) const = default;
};
struct InputId {
    std::uint16_t index = 0;
    bool operator==(const InputId&) const = default;
};
struct EventId {
    std::uint16_t index = 0;
    bool operator==(const EventId&) const = default;
};

// The chart itself: the root of every state, a compound state whose initial child is its first unless said.
// A transition from it applies in every state.
inline constexpr StateId root{0};

enum class StateKind : std::uint8_t { atomic, compound, parallel };
// A boolean is 0 or 1; a number any finite value; a trigger is 1 for the step it was fired in and 0 otherwise; a
// choice one of its names by place — 1 the first, 2 the second … — and 0 none of them.
enum class InputKind : std::uint8_t { boolean, number, trigger, choice };
enum class Compare : std::uint8_t { equal, not_equal, less, less_equal, greater, greater_equal };

enum class Errc : std::uint8_t {
    unnamed,       // a state, an input or an event without a name
    name_taken,    // two of one table with one name
    unknown,       // an id that is not this chart's, or a name it does not have
    initial,       // an initial child that is not a child, or one given to a parallel state
    empty,         // a parallel state without regions
    condition,     // a comparison that cannot hold for its input's kind, or a condition nested too deep
    dwell,         // a negative dwell
    too_large,     // more than 65,535 states, inputs or events
    not_kept,      // an instant before what a recording keeps
    format,        // a chart's JSON that does not read (the feature `json`)
    internal,      // an internal transition without an event
};

constexpr mlibs::error::Description describe(Errc code) noexcept {
    using Kind = mlibs::error::Kind;
    switch (code) {
        case Errc::unnamed: return {"statechart.unnamed", Kind::invalid_argument, "a state, an input or an event without a name", "give it a name, unique in its table"};
        case Errc::name_taken:
            return {"statechart.name-taken", Kind::invalid_argument, "two states, inputs or events with one name", "rename one: a name is unique among the states, the inputs and the events each"};
        case Errc::unknown: return {"statechart.unknown", Kind::not_found, "not a state, input or event of this chart", "use an id this chart's builder made, or a name the chart lists"};
        case Errc::initial:
            return {"statechart.initial", Kind::invalid_argument, "an initial child that is not one of the state's children, or one given to a parallel state",
                    "name one of the compound state's children; a parallel state enters all of them"};
        case Errc::empty: return {"statechart.empty", Kind::invalid_argument, "a parallel state without regions", "give it the regions it runs side by side, or make it an atomic state"};
        case Errc::condition:
            return {"statechart.condition", Kind::invalid_argument, "a comparison that cannot hold for its input's kind, or a condition nested deeper than 16",
                    "compare a number with any comparison, a boolean with equal or not-equal, a trigger only with `fired`; split a deep condition"};
        case Errc::dwell: return {"statechart.dwell", Kind::invalid_argument, "a negative dwell", "give the time the source must have been active, zero or more"};
        case Errc::too_large: return {"statechart.too-large", Kind::refused, "more than 65,535 states, inputs or events", "split the chart; a run indexes each table with 16 bits"};
        case Errc::not_kept:
            return {"statechart.not-kept", Kind::refused, "an instant before the earliest one the recording keeps",
                    "seek at or after `earliest()`, or keep more (a longer `Retention::keep`)"};
        case Errc::format: return {"statechart.format", Kind::invalid_argument, "a chart's JSON that does not read", "correct it at the pointer the message names"};
        case Errc::internal:
            return {"statechart.internal", Kind::invalid_argument, "an internal transition without an event",
                    "give it the event it answers: without one it would be taken again at once, forever"};
    }
    return {"statechart.?", Kind::internal};
}

using Error = mlibs::error::Error<Errc>;

// A condition over the inputs: comparisons combined with and, or and not, and — what comparisons cannot say
// (arithmetic, two inputs compared, min and max) — a predicate compiled by mlibs.expr over the chart's inputs
// (`Builder::fields`), evaluated without allocation (D-398). Text is not read here: a reader of text (the feature
// `json`, a domain's own reader) parses it and hands the tree to `Builder::condition`, which lowers what it can to
// comparisons and compiles the rest; the condition keeps the text it came from.
class Condition {
public:
    // A term of its postfix program: comparisons and predicates push a truth, `all`, `any` and `negate` combine the
    // ones before. A predicate's term names its program by place (`input.index`).
    struct Term {
        enum class Op : std::uint8_t { compare, all, any, negate, program };
        Op      op = Op::compare;
        Compare how = Compare::equal;
        InputId input{};
        double  value = 0;
    };

    Condition() = default;  // always true
    [[nodiscard]] static Condition compare(InputId input, Compare how, double value);
    // A boolean's value.
    [[nodiscard]] static Condition is(InputId input, bool value = true);
    // A trigger fired in this step.
    [[nodiscard]] static Condition fired(InputId trigger);
    // A predicate: a program compiled against the chart's fields (`Builder::fields`) that writes the field `$truth`.
    [[nodiscard]] static Condition program(mlibs::expr::Program program);

    friend Condition operator&&(Condition a, Condition b);
    friend Condition operator||(Condition a, Condition b);
    friend Condition operator!(Condition a);

    [[nodiscard]] bool always() const noexcept { return terms_.empty(); }
    [[nodiscard]] std::span<const Term> terms() const noexcept { return terms_; }
    [[nodiscard]] std::span<const std::shared_ptr<const mlibs::expr::Program>> programs() const noexcept { return programs_; }
    // The text it was read from (a reader of text keeps it, and writes it back as it was); empty for one built in code.
    [[nodiscard]] const std::string& source() const noexcept { return source_; }
    Condition& from_text(std::string text) {
        source_ = std::move(text);
        return *this;
    }

private:
    [[nodiscard]] static Condition join(Condition a, Condition b, Term::Op op);
    std::vector<Term> terms_;
    std::vector<std::shared_ptr<const mlibs::expr::Program>> programs_;
    std::string source_;
};

// The field a predicate writes its truth to, after the inputs' fields.
inline constexpr std::string_view truth_field = "$truth";

// A transition: from a state (the chart's root: from every state) to another, taken when its event is sent (none:
// as soon as it is enabled), its condition holds and its source has been active for `after`.
// An internal transition (`internal`) is taken without leaving its source: no state is exited or entered, its `to`
// is its `from`, and it has an event (one without would be taken again at once).
struct Transition {
    StateId                from{};
    StateId                to{};
    std::optional<EventId> on;
    Condition              when;
    std::optional<Flicks>  after;
    bool                   internal = false;
};

// A duration in seconds as flicks (the nearest).
[[nodiscard]] inline Flicks flicks(double seconds) noexcept { return mlibs::time::from_seconds(seconds); }

class Builder;

class Chart {
public:
    [[nodiscard]] std::size_t states() const noexcept { return states_.size(); }  // the root included
    [[nodiscard]] std::size_t inputs() const noexcept { return inputs_.size(); }
    [[nodiscard]] std::size_t events() const noexcept { return events_.size(); }
    [[nodiscard]] std::span<const Transition> transitions() const noexcept { return transitions_; }

    [[nodiscard]] std::string_view name(StateId state) const noexcept { return states_[state.index].name; }
    [[nodiscard]] std::string_view name(InputId input) const noexcept { return inputs_[input.index].name; }
    [[nodiscard]] std::string_view name(EventId event) const noexcept { return events_[event.index]; }
    [[nodiscard]] std::optional<StateId> state(std::string_view name) const noexcept;
    [[nodiscard]] std::optional<InputId> input(std::string_view name) const noexcept;
    [[nodiscard]] std::optional<EventId> event(std::string_view name) const noexcept;

    [[nodiscard]] StateKind kind(StateId state) const noexcept { return states_[state.index].kind; }
    [[nodiscard]] StateId parent(StateId state) const noexcept { return states_[state.index].parent; }
    [[nodiscard]] std::span<const StateId> children(StateId state) const noexcept;
    // A compound state's initial child (the root's included); itself for any other state.
    [[nodiscard]] StateId initial(StateId state) const noexcept { return states_[state.index].initial; }
    [[nodiscard]] InputKind kind(InputId input) const noexcept { return inputs_[input.index].kind; }
    [[nodiscard]] double initial(InputId input) const noexcept { return inputs_[input.index].initial; }
    // A choice's names, in place order (its value is a name's place plus one; 0 none of them); empty for another kind.
    [[nodiscard]] std::span<const std::string> choices(InputId input) const noexcept { return inputs_[input.index].choices; }
    // The value a choice has for `name` (0 for a name it does not have).
    [[nodiscard]] double choice(InputId input, std::string_view name) const noexcept;
    // The inputs as a predicate reads them — each a 64-bit double by its name, in the inputs' order — and `$truth`
    // (a boolean) after them: what a condition's program is compiled against.
    [[nodiscard]] std::vector<mlibs::expr::Field> fields() const;

    // The states in document order (depth first, children in the order they were made), the root first; a state's
    // subtree is the run that starts at it and is `extent(state)` long.
    [[nodiscard]] std::span<const StateId> order() const noexcept { return order_; }
    [[nodiscard]] std::uint16_t place(StateId state) const noexcept { return states_[state.index].place; }
    [[nodiscard]] std::uint16_t extent(StateId state) const noexcept { return states_[state.index].extent; }
    // Whether `state` is `ancestor` or below it.
    [[nodiscard]] bool within(StateId state, StateId ancestor) const noexcept {
        const auto& a = states_[ancestor.index];
        const std::uint16_t at = states_[state.index].place;
        return at >= a.place && at < a.place + a.extent;
    }
    // The transitions leaving a state, in the order they were given.
    [[nodiscard]] std::span<const std::uint16_t> leaving(StateId state) const noexcept;
    // Where a transition's exit and entry stop: the nearest compound ancestor holding both its ends, above its source.
    [[nodiscard]] StateId domain(std::size_t transition) const noexcept { return domains_[transition]; }
    // The transitions with a dwell (`after`), in the order they were given.
    [[nodiscard]] std::span<const std::uint16_t> timed() const noexcept { return timed_; }

private:
    friend class Builder;
    struct StateData {
        std::string   name;
        StateId       parent{};
        StateKind     kind = StateKind::atomic;
        StateId       initial{};
        std::uint32_t first_child = 0, children = 0;
        std::uint32_t first_leaving = 0, leaving = 0;
        std::uint16_t place = 0, extent = 1;
    };
    struct InputData {
        std::string              name;
        InputKind                kind = InputKind::number;
        double                   initial = 0;
        std::vector<std::string> choices;  // a choice's names
    };
    std::vector<StateData>     states_;
    std::vector<StateId>       child_list_;
    [[nodiscard]] static std::vector<mlibs::expr::Field> fields_of(std::span<const InputData> inputs);
    std::vector<InputData>     inputs_;
    std::vector<std::string>   events_;
    std::vector<Transition>    transitions_;
    std::vector<std::uint16_t> leaving_list_;
    std::vector<StateId>       domains_;
    std::vector<std::uint16_t> timed_;
    std::vector<StateId>       order_;
};

// What makes a chart. Every call is recorded as given; `build` checks the whole and answers the chart or the first
// problem with its way out.
class Builder {
public:
    Builder();
    InputId boolean(std::string_view name, bool initial = false);
    InputId number(std::string_view name, double initial = 0);
    InputId trigger(std::string_view name);
    // A choice among `names` (its value 0 when none is chosen, the place of `initial` plus one when one is).
    InputId choice(std::string_view name, std::vector<std::string> names, std::string_view initial = {});
    EventId event(std::string_view name);
    // A state under `parent`: atomic until it has children, then compound.
    StateId state(std::string_view name, StateId parent = root);
    // A state whose children are regions, all active while it is.
    StateId parallel(std::string_view name, StateId parent = root);
    // A compound state's initial child (its first child when not said).
    void initial(StateId compound, StateId child);
    // The fields a predicate over these inputs is compiled against (`Chart::fields`, the same).
    [[nodiscard]] std::vector<mlibs::expr::Field> fields() const;
    // The input made with this name; an input's kind; a state's parent (as given).
    [[nodiscard]] std::optional<InputId> input(std::string_view name) const noexcept;
    [[nodiscard]] InputKind kind(InputId input) const noexcept { return inputs_[input.index].kind; }
    [[nodiscard]] StateId parent(StateId state) const noexcept { return states_[state.index].parent; }
    // A condition from an mlibs.expr tree over the inputs made so far (D-398), each named as made (a dotted name,
    // `hit.kind`, is one input however the tree spells it). Comparisons of an input with a constant combined with `&&`,
    // `||` and `!` lower to terms; anything else compiles once to a predicate over `fields()` that runs without
    // allocating. A choice is compared with its names; a boolean or a trigger alone is its truth. Refused
    // (`statechart.condition`) for a name that is no input (the nearest named), a name a choice lacks, or a tree that
    // does not compile; `source`, the text it was written as, is kept.
    [[nodiscard]] std::expected<Condition, Error> condition(const mlibs::expr::Expr& tree, std::string source = {}) const;
    void transition(Transition transition);

    [[nodiscard]] std::expected<Chart, Error> build() const;

private:
    [[nodiscard]] std::expected<mlibs::expr::Expr, std::string> checked(const mlibs::expr::Expr& expr) const;
    [[nodiscard]] std::optional<Condition> lowered(const mlibs::expr::Node& node) const;
    [[nodiscard]] mlibs::expr::Expr truths(const mlibs::expr::Expr& expr, bool truth) const;
    struct PendingState {
        std::string            name;
        StateId                parent{};
        bool                   parallel = false;
        std::optional<StateId> initial;
    };
    std::vector<PendingState>       states_;
    std::vector<Chart::InputData>   inputs_;
    std::vector<std::string>        events_;
    std::vector<Transition>         transitions_;
};

}  // namespace mlibs::statechart
