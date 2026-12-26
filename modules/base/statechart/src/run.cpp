// A chart running (mlibs.statechart:run).
module mlibs.statechart;

import std;
import mlibs.hash;

namespace mlibs::statechart {

Run::Run(const Chart& chart, Flicks start, RunOptions options)
    : chart_(&chart),
      options_(options),
      now_(start),
      active_(chart.states(), 0),
      entered_(chart.states(), start),
      values_(chart.inputs(), 0),
      record_(chart.inputs() + 1, 0),
      exiting_(chart.states(), 0) {
    for (std::size_t index = 0; index < chart.inputs(); ++index) values_[index] = chart.initial(InputId{static_cast<std::uint16_t>(index)});
    reserve();
    enter_default(root);
    settle();  // what the initial configuration enables at once
}

Run::Run(const Chart& chart, const Run& before, RunOptions options)
    : chart_(&chart),
      options_(options),
      now_(before.now_),
      active_(chart.states(), 0),
      entered_(chart.states(), before.now_),
      values_(chart.inputs(), 0),
      record_(chart.inputs() + 1, 0),
      exiting_(chart.states(), 0) {
    const Chart& was = *before.chart_;
    for (std::size_t index = 0; index < chart.inputs(); ++index) {
        const InputId input{static_cast<std::uint16_t>(index)};
        values_[index] = chart.initial(input);
        const auto old = was.input(chart.name(input));
        if (!old || was.kind(*old) != chart.kind(input)) continue;
        switch (chart.kind(input)) {
            case InputKind::trigger: break;
            case InputKind::choice: {
                // By the name it holds: 0 (none of the names) stays 0.
                const auto names = was.choices(*old);
                const auto held = static_cast<std::size_t>(before.values_[old->index]);
                if (held >= 1 && held <= names.size()) values_[index] = chart.choice(input, names[held - 1]);
                else values_[index] = 0;
                break;
            }
            default: values_[index] = before.values_[old->index]; break;
        }
    }
    reserve();
    carry(before);
    settle();
}

Run::Run(const Run& other)
    : chart_(other.chart_),
      options_(other.options_),
      now_(other.now_),
      active_(other.active_),
      entered_(other.entered_),
      values_(other.values_),
      record_(other.record_),
      taken_(other.taken_),
      effects_(other.effects_),
      lost_(other.lost_),
      effects_lost_(other.effects_lost_),
      moves_(other.moves_),
      stalled_(other.stalled_),
      exiting_(other.exiting_) {
    reserve();
}

Run& Run::operator=(const Run& other) {
    if (this == &other) return *this;
    // Element-wise: a table of the same size keeps its storage.
    chart_ = other.chart_;
    options_ = other.options_;
    now_ = other.now_;
    active_ = other.active_;
    entered_ = other.entered_;
    values_ = other.values_;
    record_ = other.record_;
    taken_ = other.taken_;
    effects_ = other.effects_;
    lost_ = other.lost_;
    effects_lost_ = other.effects_lost_;
    moves_ = other.moves_;
    stalled_ = other.stalled_;
    exiting_ = other.exiting_;
    reserve();
    return *this;
}

void Run::reserve() {
    taken_.reserve(options_.taken);
    effects_.reserve(options_.effects);
    selected_.reserve(chart_->transitions().size());
    pending_.reserve(chart_->states());
    path_.reserve(chart_->states());
}

bool Run::holds(const Condition& condition) const noexcept {
    // A postfix program over a fixed stack (the chart checked its depth): comparisons push, and, or and not combine.
    std::array<bool, 17> stack{};
    std::size_t depth = 0;
    for (const auto& term : condition.terms()) {
        switch (term.op) {
            case Condition::Term::Op::compare: {
                const double value = values_[term.input.index];
                bool truth = false;
                switch (term.how) {
                    case Compare::equal: truth = value == term.value; break;
                    case Compare::not_equal: truth = value != term.value; break;
                    case Compare::less: truth = value < term.value; break;
                    case Compare::less_equal: truth = value <= term.value; break;
                    case Compare::greater: truth = value > term.value; break;
                    case Compare::greater_equal: truth = value >= term.value; break;
                }
                stack[depth++] = truth;
                break;
            }
            case Condition::Term::Op::all:
                --depth;
                stack[depth - 1] = stack[depth - 1] && stack[depth];
                break;
            case Condition::Term::Op::any:
                --depth;
                stack[depth - 1] = stack[depth - 1] || stack[depth];
                break;
            case Condition::Term::Op::negate:
                if (depth == 0) stack[depth++] = false;  // the negation of always
                else stack[depth - 1] = !stack[depth - 1];
                break;
            case Condition::Term::Op::program: {
                // The inputs copied into the record, the predicate run over it, its truth read back.
                std::ranges::copy(values_, record_.begin());
                record_.back() = 0;
                condition.programs()[term.input.index]->run(std::as_writable_bytes(std::span<double>(record_)), record_.size() * sizeof(double));
                stack[depth++] = *reinterpret_cast<const std::uint8_t*>(&record_.back()) != 0;
                break;
            }
        }
    }
    return depth == 0 || stack[depth - 1];
}

bool Run::enabled(std::size_t index, std::optional<EventId> event) const noexcept {
    const Transition& transition = chart_->transitions()[index];
    if (transition.on != event) return false;
    if (transition.from == root && !transition.internal && active_[transition.to.index]) return false;  // from every other state
    if (transition.after && now_ - entered_[transition.from.index] < *transition.after) return false;
    return holds(transition.when);
}

void Run::effect(Effect::Kind kind, std::uint16_t index) noexcept {
    if (options_.effects == 0) return;
    if (effects_.size() < options_.effects) effects_.push_back({kind, index, now_});
    else ++effects_lost_;
}

void Run::enter(StateId state) noexcept {
    active_[state.index] = 1;
    entered_[state.index] = now_;
    if (state != root) effect(Effect::Kind::enter, state.index);
}

void Run::enter_default(StateId state) noexcept {
    // The state and its initial descendants: a compound state's initial child, a parallel state's every region.
    pending_.clear();
    pending_.push_back(state);
    while (!pending_.empty()) {
        const StateId next = pending_.back();
        pending_.pop_back();
        enter(next);
        switch (chart_->kind(next)) {
            case StateKind::atomic: break;
            case StateKind::compound: pending_.push_back(chart_->initial(next)); break;
            case StateKind::parallel: {
                const auto children = chart_->children(next);
                for (auto child = children.rbegin(); child != children.rend(); ++child) pending_.push_back(*child);
                break;
            }
        }
    }
}

void Run::carry(const Run& before) noexcept {
    // From the root down: a state kept where `before` had its name active, else entered; a compound state's child the
    // one kept, else its initial; a parallel state's every region.
    const Chart& was = *before.chart_;
    const auto kept = [&](StateId state) -> std::optional<StateId> {
        if (state == root) return root;
        const auto old = was.state(chart_->name(state));
        if (old && before.active(*old)) return old;
        return std::nullopt;
    };
    pending_.clear();
    pending_.push_back(root);
    while (!pending_.empty()) {
        const StateId next = pending_.back();
        pending_.pop_back();
        if (const auto old = kept(next)) {
            active_[next.index] = 1;
            entered_[next.index] = before.entered(*old);
        } else {
            enter(next);
        }
        switch (chart_->kind(next)) {
            case StateKind::atomic: break;
            case StateKind::compound: {
                const auto children = chart_->children(next);
                const auto held = std::ranges::find_if(children, [&](StateId child) { return kept(child).has_value(); });
                pending_.push_back(held != children.end() ? *held : chart_->initial(next));
                break;
            }
            case StateKind::parallel: {
                const auto children = chart_->children(next);
                for (auto child = children.rbegin(); child != children.rend(); ++child) pending_.push_back(*child);
                break;
            }
        }
    }
}

bool Run::step(std::optional<EventId> event) noexcept {
    const Chart& chart = *chart_;
    const auto order = chart.order();
    selected_.clear();
    // For each active atomic state in document order: the first enabled transition leaving it or its nearest ancestor
    // that has one; one that would exit a state an earlier choice exits is preempted.
    for (const StateId state : order) {
        if (!active_[state.index] || chart.kind(state) != StateKind::atomic) continue;
        std::optional<std::uint16_t> chosen;
        for (StateId at = state;; at = chart.parent(at)) {
            for (const std::uint16_t index : chart.leaving(at))
                if (enabled(index, event)) {
                    chosen = index;
                    break;
                }
            if (chosen || at == root) break;
        }
        if (!chosen || std::ranges::contains(selected_, *chosen)) continue;
        // An internal transition exits and enters nothing: it never clashes.
        if (chart.transitions()[*chosen].internal) {
            selected_.push_back(*chosen);
            continue;
        }
        // Its exit set: the active states below its domain (a run of the document order).
        const StateId domain = chart.domain(*chosen);
        const std::size_t first = chart.place(domain) + 1u, end = static_cast<std::size_t>(chart.place(domain)) + chart.extent(domain);
        bool clash = false;
        for (std::size_t at = first; at < end && !clash; ++at) clash = exiting_[order[at].index] != 0 && active_[order[at].index] != 0;
        if (clash) continue;
        for (std::size_t at = first; at < end; ++at)
            if (active_[order[at].index]) exiting_[order[at].index] = 1;
        selected_.push_back(*chosen);
    }
    if (selected_.empty()) return false;
    // Exit, deepest and last first; then the transitions, in order (SCXML's: exits, transitions, entries).
    for (auto at = order.rbegin(); at != order.rend(); ++at)
        if (exiting_[at->index]) {
            active_[at->index] = 0;
            exiting_[at->index] = 0;
            effect(Effect::Kind::exit, at->index);
        }
    for (const std::uint16_t index : selected_) effect(Effect::Kind::transition, index);
    moves_ += selected_.size();
    // Enter each target's path below its domain, shallowest first (a parallel state on it with its other regions),
    // then the target's initial descendants.
    for (const std::uint16_t index : selected_) {
        const Transition& transition = chart.transitions()[index];
        if (transition.internal) {
            if (taken_.size() < options_.taken) taken_.push_back({index, now_});
            else ++lost_;
            continue;
        }
        const StateId domain = chart.domain(index);
        // The path from the target up to just below the domain, then walked down from the top.
        path_.clear();
        for (StateId at = transition.to; at != domain; at = chart.parent(at)) path_.push_back(at);
        for (std::size_t level = path_.size(); level > 1; --level) {
            const StateId at = path_[level - 1], below = path_[level - 2];
            if (!active_[at.index]) enter(at);
            if (chart.kind(at) == StateKind::parallel)
                for (const StateId region : chart.children(at))
                    if (region != below && !active_[region.index]) enter_default(region);
        }
        enter_default(transition.to);
        if (taken_.size() < options_.taken) taken_.push_back({index, now_});
        else ++lost_;
    }
    return true;
}

void Run::settle() noexcept {
    std::size_t steps = 0;
    while (step(std::nullopt))
        if (++steps >= options_.steps) {
            stalled_ = true;
            break;
        }
}

void Run::set(InputId input, double value) noexcept {
    values_[input.index] = value;
    settle();
}

void Run::fire(InputId trigger) noexcept {
    values_[trigger.index] = 1;
    settle();
    values_[trigger.index] = 0;
}

void Run::send(EventId event) noexcept {
    (void)step(event);
    settle();
}

void Run::stage(InputId input, double value) noexcept { values_[input.index] = value; }

bool Run::commit(std::optional<EventId> event) noexcept {
    const std::uint64_t before = moves_;
    if (event) (void)step(event);
    settle();
    // A trigger is 1 for the steps of the write that fired it.
    for (std::size_t index = 0; index < values_.size(); ++index)
        if (chart_->kind(InputId{static_cast<std::uint16_t>(index)}) == InputKind::trigger) values_[index] = 0;
    return moves_ != before;
}

bool Run::apply(std::span<const Write> writes, std::optional<EventId> event) noexcept {
    for (const Write& write : writes) stage(write.input, write.value);
    return commit(event);
}

void Run::advance(Flicks to) noexcept {
    // The dwells due in (now, to], earliest first: the run at each instant steps as a write would.
    while (true) {
        std::optional<Flicks> due;
        for (const std::uint16_t index : chart_->timed()) {
            const Transition& transition = chart_->transitions()[index];
            if (transition.on || !active_[transition.from.index] || !holds(transition.when)) continue;
            const Flicks at = entered_[transition.from.index] + *transition.after;
            if (at > now_ && at <= to && (!due || at < *due)) due = at;
        }
        if (!due) break;
        now_ = *due;
        settle();
    }
    if (to > now_) now_ = to;
}

std::uint64_t Run::digest() const noexcept {
    mlibs::hash::Fnv1a hash;
    hash.i64(now_);
    for (std::size_t index = 0; index < active_.size(); ++index) {
        hash.byte(active_[index]);
        if (active_[index]) hash.i64(entered_[index]);
    }
    for (const double value : values_) hash.f64(value);
    return hash.value();
}

Run::Image Run::image() const { return {now_, active_, entered_, values_}; }

void Run::image(Image& out) const {
    out.now = now_;
    out.active = active_;
    out.entered = entered_;
    out.values = values_;
}

bool Run::restore(const Image& image) noexcept {
    if (image.active.size() != active_.size() || image.entered.size() != entered_.size() || image.values.size() != values_.size()) return false;
    now_ = image.now;
    std::ranges::copy(image.active, active_.begin());
    std::ranges::copy(image.entered, entered_.begin());
    std::ranges::copy(image.values, values_.begin());
    taken_.clear();
    effects_.clear();
    lost_ = 0;
    effects_lost_ = 0;
    stalled_ = false;
    return true;
}

bool Run::same(const Run& other) const noexcept {
    if (chart_ != other.chart_ || now_ != other.now_ || active_ != other.active_ || values_.size() != other.values_.size()) return false;
    for (std::size_t index = 0; index < active_.size(); ++index)
        if (active_[index] && entered_[index] != other.entered_[index]) return false;
    for (std::size_t index = 0; index < values_.size(); ++index)
        if (std::bit_cast<std::uint64_t>(values_[index]) != std::bit_cast<std::uint64_t>(other.values_[index])) return false;
    return true;
}

}  // namespace mlibs::statechart
