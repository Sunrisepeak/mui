// A chart built and checked (mlibs.statechart:chart).
module mlibs.statechart;

import std;
import mlibs.expr;
import mlibs.names;

namespace mlibs::statechart {

namespace {

constexpr std::size_t most = std::numeric_limits<std::uint16_t>::max();
// The deepest a condition may nest: a run evaluates it on a stack of this many truths, with no allocation.
constexpr std::size_t condition_depth = 16;

Error refused(Errc code, std::string message, std::string where = {}) { return Error{code, std::move(message), std::move(where)}; }

}  // namespace

// ── conditions ──────────────────────────────────────────────────────────────────────────────────────────────────

Condition Condition::compare(InputId input, Compare how, double value) {
    Condition out;
    out.terms_.push_back({.op = Term::Op::compare, .how = how, .input = input, .value = value});
    return out;
}

Condition Condition::is(InputId input, bool value) { return compare(input, Compare::equal, value ? 1 : 0); }

Condition Condition::fired(InputId trigger) { return compare(trigger, Compare::equal, 1); }

Condition Condition::program(mlibs::expr::Program program) {
    Condition out;
    out.programs_.push_back(std::make_shared<const mlibs::expr::Program>(std::move(program)));
    out.terms_.push_back({.op = Term::Op::program, .input = InputId{0}});
    return out;
}

Condition Condition::join(Condition a, Condition b, Term::Op op) {
    // `always` and anything is that thing; `always` or anything is always.
    if (a.always() || b.always()) return op == Term::Op::any ? Condition{} : (a.always() ? std::move(b) : std::move(a));
    // b's predicates after a's: its program terms renumbered.
    const auto offset = static_cast<std::uint16_t>(a.programs_.size());
    for (Term term : b.terms_) {
        if (term.op == Term::Op::program) term.input.index = static_cast<std::uint16_t>(term.input.index + offset);
        a.terms_.push_back(term);
    }
    a.programs_.insert(a.programs_.end(), b.programs_.begin(), b.programs_.end());
    a.terms_.push_back({.op = op});
    a.source_.clear();
    return a;
}

Condition operator&&(Condition a, Condition b) { return Condition::join(std::move(a), std::move(b), Condition::Term::Op::all); }

Condition operator||(Condition a, Condition b) { return Condition::join(std::move(a), std::move(b), Condition::Term::Op::any); }

Condition operator!(Condition a) {
    // Not always is never: the program [negate] alone, which a run reads as the negation of always.
    a.terms_.push_back({.op = Condition::Term::Op::negate});
    a.source_.clear();
    return a;
}

// ── the chart ───────────────────────────────────────────────────────────────────────────────────────────────────

std::optional<StateId> Chart::state(std::string_view name) const noexcept {
    for (std::size_t index = 1; index < states_.size(); ++index)
        if (states_[index].name == name) return StateId{static_cast<std::uint16_t>(index)};
    return std::nullopt;
}

std::optional<InputId> Chart::input(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < inputs_.size(); ++index)
        if (inputs_[index].name == name) return InputId{static_cast<std::uint16_t>(index)};
    return std::nullopt;
}

std::optional<EventId> Chart::event(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < events_.size(); ++index)
        if (events_[index] == name) return EventId{static_cast<std::uint16_t>(index)};
    return std::nullopt;
}

double Chart::choice(InputId input, std::string_view name) const noexcept {
    const auto& names = inputs_[input.index].choices;
    const auto at = std::ranges::find(names, name);
    return at == names.end() ? 0.0 : static_cast<double>(at - names.begin() + 1);
}

std::vector<mlibs::expr::Field> Chart::fields_of(std::span<const InputData> inputs) {
    std::vector<mlibs::expr::Field> out;
    for (std::size_t index = 0; index < inputs.size(); ++index) out.push_back({inputs[index].name, mlibs::expr::Kind::f64, index * sizeof(double)});
    out.push_back({std::string(truth_field), mlibs::expr::Kind::boolean, inputs.size() * sizeof(double)});
    return out;
}

std::vector<mlibs::expr::Field> Chart::fields() const { return fields_of(inputs_); }
std::vector<mlibs::expr::Field> Builder::fields() const { return Chart::fields_of(inputs_); }

std::optional<InputId> Builder::input(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < inputs_.size(); ++index)
        if (inputs_[index].name == name) return InputId{static_cast<std::uint16_t>(index)};
    return std::nullopt;
}

namespace {

// The input a name or a dotted member chain reads (`hit.kind`); none for anything else.
std::optional<std::string> dotted(const mlibs::expr::Node& node) {
    if (node.op == mlibs::expr::Op::ref) return node.name;
    if (node.op == mlibs::expr::Op::member)
        if (auto base = dotted(*node.args[0])) return *base + "." + node.name;
    return std::nullopt;
}

bool comparison(mlibs::expr::Op op) {
    using mlibs::expr::Op;
    return op == Op::eq || op == Op::ne || op == Op::lt || op == Op::le || op == Op::gt || op == Op::ge;
}

}  // namespace

std::expected<mlibs::expr::Expr, std::string> Builder::checked(const mlibs::expr::Expr& expr) const {
    using mlibs::expr::Op;
    const mlibs::expr::Node& node = expr.node();
    if (const auto name = dotted(node)) {
        if (!input(*name)) {
            std::vector<std::string_view> known;
            for (const auto& one : inputs_) known.push_back(one.name);
            return std::unexpected(std::format("`{}` is no input of the chart ({})", *name, mlibs::names::nearest(*name, known)));
        }
        return mlibs::expr::ref(*name);  // one name, however it was written
    }
    if (node.op == Op::literal) return expr;
    std::vector<mlibs::expr::Expr> args;
    for (const auto& argument : node.args) {
        auto one = checked(mlibs::expr::Expr(argument));
        if (!one) return one;
        args.push_back(std::move(*one));
    }
    // A choice compared with one of its names is compared with its place.
    if ((node.op == Op::eq || node.op == Op::ne) && args.size() == 2)
        for (std::size_t side = 0; side < 2; ++side) {
            const mlibs::expr::Node& named = args[side].node();
            const mlibs::expr::Node& other = args[1 - side].node();
            if (named.op != Op::ref || other.op != Op::literal || other.value.type() != mlibs::expr::Scalar::Type::text) continue;
            const Chart::InputData& data = inputs_[input(named.name)->index];
            if (data.kind != InputKind::choice) return std::unexpected(std::format("`{}` is no choice: it is not compared with a name", named.name));
            const auto at = std::ranges::find(data.choices, other.value.as_string());
            if (at == data.choices.end()) {
                std::vector<std::string_view> known(data.choices.begin(), data.choices.end());
                return std::unexpected(std::format("`{}` is none of `{}`'s names ({})", other.value.as_string(), named.name, mlibs::names::nearest(other.value.as_string(), known)));
            }
            args[1 - side] = mlibs::expr::Expr(static_cast<std::int64_t>(at - data.choices.begin() + 1));
        }
    return mlibs::expr::make(node.op, std::move(args), node.name);
}

std::optional<Condition> Builder::lowered(const mlibs::expr::Node& node) const {
    using mlibs::expr::Op;
    using Type = mlibs::expr::Scalar::Type;
    switch (node.op) {
        case Op::and_:
        case Op::or_: {
            auto left = lowered(*node.args[0]), right = lowered(*node.args[1]);
            if (!left || !right) return std::nullopt;
            return node.op == Op::and_ ? std::move(*left) && std::move(*right) : std::move(*left) || std::move(*right);
        }
        case Op::not_: {
            auto inner = lowered(*node.args[0]);
            if (!inner) return std::nullopt;
            return !std::move(*inner);
        }
        case Op::literal:
            if (node.value.type() == Type::boolean) return node.value.as_bool() ? Condition{} : !Condition{};
            return std::nullopt;
        case Op::ref: {
            const InputId id = *input(node.name);
            if (inputs_[id.index].kind == InputKind::boolean) return Condition::is(id);
            if (inputs_[id.index].kind == InputKind::trigger) return Condition::fired(id);
            return std::nullopt;
        }
        default: break;
    }
    if (!comparison(node.op)) return std::nullopt;
    // An input on one side, a literal on the other (the comparison turned around when the literal is first).
    bool turned = false;
    const mlibs::expr::Node* named = node.args[0].get();
    const mlibs::expr::Node* literal = node.args[1].get();
    if (named->op != Op::ref) {
        std::swap(named, literal);
        turned = true;
    }
    if (named->op != Op::ref || literal->op != Op::literal) return std::nullopt;
    Compare how = node.op == Op::eq ? Compare::equal
                : node.op == Op::ne ? Compare::not_equal
                : node.op == Op::lt ? Compare::less
                : node.op == Op::le ? Compare::less_equal
                : node.op == Op::gt ? Compare::greater
                                    : Compare::greater_equal;
    if (turned)
        how = how == Compare::less ? Compare::greater
            : how == Compare::greater ? Compare::less
            : how == Compare::less_equal ? Compare::greater_equal
            : how == Compare::greater_equal ? Compare::less_equal
                                            : how;
    const InputId id = *input(named->name);
    const InputKind kind = inputs_[id.index].kind;
    const bool equality = how == Compare::equal || how == Compare::not_equal;
    if (kind == InputKind::boolean && literal->value.type() == Type::boolean && equality) return Condition::compare(id, how, literal->value.as_bool() ? 1 : 0);
    if ((kind == InputKind::number || (kind == InputKind::choice && equality)) && literal->value.is_number())
        return Condition::compare(id, how, literal->value.type() == Type::integer ? static_cast<double>(literal->value.as_int()) : literal->value.as_double());
    return std::nullopt;
}

mlibs::expr::Expr Builder::truths(const mlibs::expr::Expr& expr, bool truth) const {
    // What a predicate reads: an input is a number in its record, so a boolean or a trigger where a truth is wanted
    // is compared with 0, and `true` or `false` compared with one is 1 or 0.
    using mlibs::expr::Op;
    const mlibs::expr::Node& node = expr.node();
    if (node.op == Op::ref) {
        const InputKind kind = inputs_[input(node.name)->index].kind;
        if (truth && (kind == InputKind::boolean || kind == InputKind::trigger)) return mlibs::expr::make(Op::ne, {expr, mlibs::expr::Expr(std::int64_t{0})});
        return expr;
    }
    if (node.op == Op::literal) return expr;
    const bool operands_are_truths = node.op == Op::and_ || node.op == Op::or_ || node.op == Op::not_;
    std::vector<mlibs::expr::Expr> args;
    for (std::size_t index = 0; index < node.args.size(); ++index) {
        mlibs::expr::Expr one(node.args[index]);
        if (comparison(node.op) && one.node().op == Op::literal && one.node().value.type() == mlibs::expr::Scalar::Type::boolean)
            one = mlibs::expr::Expr(std::int64_t{one.node().value.as_bool() ? 1 : 0});
        args.push_back(truths(one, operands_are_truths || (node.op == Op::select && index == 0)));
    }
    return mlibs::expr::make(node.op, std::move(args), node.name);
}

std::expected<Condition, Error> Builder::condition(const mlibs::expr::Expr& tree, std::string source) const {
    auto names = checked(tree);
    if (!names) return std::unexpected(Error{Errc::condition, std::move(names.error())});
    if (auto simple = lowered(names->node())) return std::move(simple->from_text(std::move(source)));
    const std::array writes{mlibs::expr::Assignment{std::string(truth_field), truths(*names, true)}};
    auto program = mlibs::expr::Program::compile(fields(), writes, "$self");
    if (!program) return std::unexpected(Error{Errc::condition, program.error().text()});
    return std::move(Condition::program(std::move(*program)).from_text(std::move(source)));
}

std::span<const StateId> Chart::children(StateId state) const noexcept {
    const auto& data = states_[state.index];
    return std::span<const StateId>(child_list_).subspan(data.first_child, data.children);
}

std::span<const std::uint16_t> Chart::leaving(StateId state) const noexcept {
    const auto& data = states_[state.index];
    return std::span<const std::uint16_t>(leaving_list_).subspan(data.first_leaving, data.leaving);
}

// ── the builder ─────────────────────────────────────────────────────────────────────────────────────────────────

Builder::Builder() { states_.push_back({.name = {}, .parent = root}); }

InputId Builder::boolean(std::string_view name, bool initial) {
    inputs_.push_back({std::string(name), InputKind::boolean, initial ? 1.0 : 0.0});
    return InputId{static_cast<std::uint16_t>(std::min(inputs_.size() - 1, most))};
}

InputId Builder::number(std::string_view name, double initial) {
    inputs_.push_back({std::string(name), InputKind::number, initial});
    return InputId{static_cast<std::uint16_t>(std::min(inputs_.size() - 1, most))};
}

InputId Builder::trigger(std::string_view name) {
    inputs_.push_back({std::string(name), InputKind::trigger, 0});
    return InputId{static_cast<std::uint16_t>(std::min(inputs_.size() - 1, most))};
}

InputId Builder::choice(std::string_view name, std::vector<std::string> names, std::string_view initial) {
    const auto at = std::ranges::find(names, initial);
    const double value = initial.empty() || at == names.end() ? 0.0 : static_cast<double>(at - names.begin() + 1);
    inputs_.push_back({std::string(name), InputKind::choice, value, std::move(names)});
    return InputId{static_cast<std::uint16_t>(std::min(inputs_.size() - 1, most))};
}

EventId Builder::event(std::string_view name) {
    events_.emplace_back(name);
    return EventId{static_cast<std::uint16_t>(std::min(events_.size() - 1, most))};
}

StateId Builder::state(std::string_view name, StateId parent) {
    states_.push_back({.name = std::string(name), .parent = parent});
    return StateId{static_cast<std::uint16_t>(std::min(states_.size() - 1, most))};
}

StateId Builder::parallel(std::string_view name, StateId parent) {
    states_.push_back({.name = std::string(name), .parent = parent, .parallel = true});
    return StateId{static_cast<std::uint16_t>(std::min(states_.size() - 1, most))};
}

void Builder::initial(StateId compound, StateId child) {
    if (compound.index < states_.size()) states_[compound.index].initial = child;
}

void Builder::transition(Transition transition) { transitions_.push_back(std::move(transition)); }

std::expected<Chart, Error> Builder::build() const {
    if (states_.size() > most || inputs_.size() > most || events_.size() > most || transitions_.size() > most)
        return std::unexpected(refused(Errc::too_large, std::format("{} states, {} inputs, {} events, {} transitions", states_.size() - 1, inputs_.size(),
                                                                    events_.size(), transitions_.size())));
    const auto unique = [](auto&& names, std::string_view table) -> std::optional<Error> {
        std::set<std::string_view> seen;
        for (const std::string_view name : names) {
            if (name.empty()) return refused(Errc::unnamed, std::format("one of the {}", table));
            if (!seen.insert(name).second) return refused(Errc::name_taken, std::format("the {} `{}`", table, name), std::string(name));
        }
        return std::nullopt;
    };
    if (auto problem = unique(states_ | std::views::drop(1) | std::views::transform([](const PendingState& s) -> std::string_view { return s.name; }), "states"))
        return std::unexpected(std::move(*problem));
    if (auto problem = unique(inputs_ | std::views::transform([](const Chart::InputData& i) -> std::string_view { return i.name; }), "inputs"))
        return std::unexpected(std::move(*problem));
    if (auto problem = unique(events_ | std::views::transform([](const std::string& e) -> std::string_view { return e; }), "events"))
        return std::unexpected(std::move(*problem));

    Chart chart;
    const std::size_t count = states_.size();
    chart.states_.resize(count);
    // The tree: each state's parent made before it, so there is no cycle; children in the order they were made.
    std::vector<std::vector<StateId>> children(count);
    for (std::size_t index = 1; index < count; ++index) {
        const auto& state = states_[index];
        if (state.parent.index >= index)
            return std::unexpected(refused(Errc::unknown, std::format("the parent of `{}` is not a state made before it", state.name), state.name));
        children[state.parent.index].push_back(StateId{static_cast<std::uint16_t>(index)});
    }
    for (std::size_t index = 0; index < count; ++index) {
        const auto& state = states_[index];
        auto& data = chart.states_[index];
        data.name = state.name;
        data.parent = state.parent;
        data.first_child = static_cast<std::uint32_t>(chart.child_list_.size());
        data.children = static_cast<std::uint32_t>(children[index].size());
        chart.child_list_.insert(chart.child_list_.end(), children[index].begin(), children[index].end());
        const StateId self{static_cast<std::uint16_t>(index)};
        const std::string where = index == 0 ? std::string("the chart") : state.name;
        if (state.parallel) {
            if (children[index].empty()) return std::unexpected(refused(Errc::empty, std::format("`{}` has no regions", where), where));
            if (state.initial) return std::unexpected(refused(Errc::initial, std::format("`{}` is parallel: every region is entered", where), where));
            data.kind = StateKind::parallel;
            data.initial = self;
        } else if (children[index].empty()) {
            if (state.initial) return std::unexpected(refused(Errc::initial, std::format("`{}` has no children", where), where));
            data.kind = StateKind::atomic;
            data.initial = self;
        } else {
            data.kind = StateKind::compound;
            data.initial = state.initial.value_or(children[index].front());
            if (!std::ranges::contains(children[index], data.initial))
                return std::unexpected(refused(Errc::initial, std::format("the initial state of `{}` is not one of its children", where), where));
        }
    }
    // Document order: depth first from the root; a subtree is a run of it.
    chart.order_.reserve(count);
    const auto visit = [&](this const auto& self, StateId state) -> void {
        auto& data = chart.states_[state.index];
        data.place = static_cast<std::uint16_t>(chart.order_.size());
        chart.order_.push_back(state);
        for (const StateId child : children[state.index]) self(child);
        data.extent = static_cast<std::uint16_t>(chart.order_.size() - data.place);
    };
    visit(root);

    const auto known_input = [&](InputId input) { return input.index < inputs_.size(); };
    for (std::size_t index = 0; index < transitions_.size(); ++index) {
        Transition transition = transitions_[index];
        const std::string where = std::format("transition {}", index);
        if (transition.internal) {
            if (!transition.on) return std::unexpected(refused(Errc::internal, "an internal transition answers an event", where));
            transition.to = transition.from;
        }
        if (transition.from.index >= count || transition.to.index >= count)
            return std::unexpected(refused(Errc::unknown, "a transition between states this chart does not have", where));
        if (transition.to == root && !transition.internal) return std::unexpected(refused(Errc::unknown, "a transition goes to a state, not to the chart", where));
        if (transition.on && transition.on->index >= events_.size()) return std::unexpected(refused(Errc::unknown, "an event this chart does not have", where));
        if (transition.after && *transition.after < 0) return std::unexpected(refused(Errc::dwell, std::format("after {} flicks", *transition.after), where));
        std::size_t depth = 0;
        for (const auto& term : transition.when.terms()) {
            if (term.op == Condition::Term::Op::program) {
                // A predicate reads the inputs alone and writes its truth.
                const auto& program = *transition.when.programs()[term.input.index];
                for (const std::string& read : program.reads())
                    if (std::ranges::none_of(inputs_, [&](const Chart::InputData& input) { return input.name == read; }))
                        return std::unexpected(refused(Errc::condition, std::format("a predicate reads `{}`, which is no input of the chart", read), where));
                if (program.writes() != std::vector<std::string>{std::string(truth_field)})
                    return std::unexpected(refused(Errc::condition, "a predicate writes its truth (`$truth`) alone", where));
                if (++depth > condition_depth) return std::unexpected(refused(Errc::condition, "nested deeper than 16", where));
                continue;
            }
            if (term.op != Condition::Term::Op::compare) {
                if (term.op != Condition::Term::Op::negate) --depth;
                continue;
            }
            if (!known_input(term.input)) return std::unexpected(refused(Errc::unknown, "a condition over an input this chart does not have", where));
            const auto kind = inputs_[term.input.index].kind;
            const std::string_view input = inputs_[term.input.index].name;
            if (kind == InputKind::trigger && !(term.how == Compare::equal && term.value == 1))
                return std::unexpected(refused(Errc::condition, std::format("the trigger `{}` is compared; a trigger is only `fired`", input), where));
            if (kind == InputKind::boolean && (!(term.how == Compare::equal || term.how == Compare::not_equal) || !(term.value == 0 || term.value == 1)))
                return std::unexpected(refused(Errc::condition, std::format("the boolean `{}` is compared with other than true or false", input), where));
            if (kind == InputKind::choice) {
                const double most_value = static_cast<double>(inputs_[term.input.index].choices.size());
                if (!(term.how == Compare::equal || term.how == Compare::not_equal) || term.value != std::floor(term.value) || term.value < 0 || term.value > most_value)
                    return std::unexpected(refused(Errc::condition, std::format("the choice `{}` is compared with other than one of its names", input), where));
            }
            if (!std::isfinite(term.value)) return std::unexpected(refused(Errc::condition, std::format("`{}` is compared with {}", input, term.value), where));
            if (++depth > condition_depth) return std::unexpected(refused(Errc::condition, "nested deeper than 16", where));
        }
        chart.transitions_.push_back(transition);
    }
    // Each state's leaving transitions, and each transition's domain: the nearest compound state above the source
    // that holds the target too (the chart for a transition from it).
    std::vector<std::vector<std::uint16_t>> leaving(count);
    chart.domains_.resize(chart.transitions_.size());
    for (std::size_t index = 0; index < chart.transitions_.size(); ++index) {
        const Transition& transition = chart.transitions_[index];
        leaving[transition.from.index].push_back(static_cast<std::uint16_t>(index));
        if (transition.internal) {
            chart.domains_[index] = transition.from;  // nothing exited or entered
            continue;
        }
        StateId domain = transition.from == root ? root : chart.parent(transition.from);
        while (domain != root && !(chart.within(transition.to, domain) && chart.kind(domain) != StateKind::parallel)) domain = chart.parent(domain);
        chart.domains_[index] = domain;
        if (transition.after) chart.timed_.push_back(static_cast<std::uint16_t>(index));
    }
    for (std::size_t index = 0; index < count; ++index) {
        chart.states_[index].first_leaving = static_cast<std::uint32_t>(chart.leaving_list_.size());
        chart.states_[index].leaving = static_cast<std::uint32_t>(leaving[index].size());
        chart.leaving_list_.insert(chart.leaving_list_.end(), leaving[index].begin(), leaving[index].end());
    }
    chart.inputs_ = inputs_;
    chart.events_ = events_;
    return chart;
}

}  // namespace mlibs::statechart
