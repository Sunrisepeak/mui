// A run's input timeline (mlibs.statechart:recording).
module mlibs.statechart;

import std;

namespace mlibs::statechart {

Recording::Recording(const Chart& chart, Retention retention, Flicks start, RunOptions options)
    : chart_(&chart), retention_(retention), head_(chart, start, options), cursor_(head_) {
    retention_.every = std::max<std::uint32_t>(1, retention_.every);
    checkpoints_.push_back({start, 0, head_.image()});
}

Recording::Recording(const Chart& chart, Retention retention, const Run& from) : chart_(&chart), retention_(retention), head_(from), cursor_(head_) {
    retention_.every = std::max<std::uint32_t>(1, retention_.every);
    head_.clear_taken();
    head_.clear_effects();
    cursor_.clear_taken();
    cursor_.clear_effects();
    checkpoints_.push_back({head_.now(), 0, head_.image()});
}

void Recording::reserve(std::size_t changes) {
    const std::size_t made = changes / retention_.every + 2;
    changes_.reserve(changes_.size() + changes);
    batch_.reserve(std::min(changes, chart_->inputs() + std::size_t{1}));
    checkpoints_.reserve(checkpoints_.size() + made);
    spare_.reserve(checkpoints_.size() + made);
    while (spare_.size() < made) spare_.push_back({0, 0, head_.image()});
}

void Recording::checkpoint(Flicks at, std::size_t next) {
    if (spare_.empty()) {
        checkpoints_.push_back({at, next, head_.image()});
        return;
    }
    checkpoints_.push_back(std::move(spare_.back()));
    spare_.pop_back();
    Checkpoint& made = checkpoints_.back();
    made.at = at;
    made.next = next;
    head_.image(made.state);
}

void Recording::apply(Run& run, const Change& change) noexcept {
    run.advance(change.at);
    switch (change.kind) {
        case Change::Kind::set: run.set(InputId{change.index}, change.value); break;
        case Change::Kind::fire: run.fire(InputId{change.index}); break;
        case Change::Kind::send: run.send(EventId{change.index}); break;
        case Change::Kind::stage: run.stage(InputId{change.index}, change.value); break;
        case Change::Kind::commit: (void)run.commit(change.value == 1 ? std::optional<EventId>(EventId{change.index}) : std::nullopt); break;
    }
}

std::expected<void, Error> Recording::set(Flicks at, InputId input, double value) {
    if (input.index >= chart_->inputs()) return std::unexpected(Error{Errc::unknown, "an input this chart does not have"});
    const Change change{.at = at, .kind = Change::Kind::set, .index = input.index, .value = value};
    return write(std::span(&change, 1));
}

std::expected<void, Error> Recording::fire(Flicks at, InputId trigger) {
    if (trigger.index >= chart_->inputs()) return std::unexpected(Error{Errc::unknown, "an input this chart does not have"});
    const Change change{.at = at, .kind = Change::Kind::fire, .index = trigger.index};
    return write(std::span(&change, 1));
}

std::expected<void, Error> Recording::send(Flicks at, EventId event) {
    if (event.index >= chart_->events()) return std::unexpected(Error{Errc::unknown, "an event this chart does not have"});
    const Change change{.at = at, .kind = Change::Kind::send, .index = event.index};
    return write(std::span(&change, 1));
}

std::expected<void, Error> Recording::apply(Flicks at, std::span<const Write> writes, std::optional<EventId> event) {
    for (const Write& one : writes)
        if (one.input.index >= chart_->inputs()) return std::unexpected(Error{Errc::unknown, "an input this chart does not have"});
    if (event && event->index >= chart_->events()) return std::unexpected(Error{Errc::unknown, "an event this chart does not have"});
    // The batch's changes are made where they are kept: a write appends without a scratch list.
    batch_.clear();
    for (const Write& one : writes) batch_.push_back({.at = at, .kind = Change::Kind::stage, .index = one.input.index, .value = one.value});
    batch_.push_back({.at = at, .kind = Change::Kind::commit, .index = event ? event->index : std::uint16_t{0}, .value = event ? 1.0 : 0.0});
    return write(batch_);
}

std::expected<void, Error> Recording::write(std::span<const Change> batch) {
    // One write: a change, or a batch's changes, all at one instant.
    const Flicks at = batch.front().at;
    if (at < earliest()) return std::unexpected(Error{Errc::not_kept, std::format("a change at {} flicks; the earliest kept is {}", at, earliest())});
    if (at < latest()) {
        // A new branch at `at`: the changes after it forgotten, the head replayed from the last checkpoint left.
        std::size_t kept = changes_.size();
        while (kept > 0 && changes_[kept - 1].at > at) --kept;
        changes_.resize(kept);
        const std::size_t total = dropped_ + kept;
        while (checkpoints_.size() > 1 && checkpoints_.back().next > total) {
            spare_.push_back(std::move(checkpoints_.back()));
            checkpoints_.pop_back();
        }
        (void)head_.restore(checkpoints_.back().state);
        for (std::size_t index = checkpoints_.back().next; index < total; ++index) apply(head_, this->change(index));
        cursor_valid_ = false;
    }
    const std::size_t first = dropped_ + changes_.size();
    for (const Change& change : batch) {
        changes_.push_back(change);
        apply(head_, changes_.back());
        const std::size_t total = dropped_ + changes_.size();
        if (total % retention_.every == 0) checkpoint(change.at, total);
    }
    head_.clear_taken();  // the head is not read for its transitions or effects: kept from growing
    head_.clear_effects();
    // A cursor past this instant lacks the write; one at it stays good when it has every change before the write's
    // first (its next seek applies the write, and its taken list and effects then hold what it did: a player writing
    // at its present).
    if (cursor_valid_ && (cursor_.now() > at || (cursor_.now() == at && cursor_next_ != first))) cursor_valid_ = false;
    forget_older();
    return {};
}

void Recording::forget_older() {
    if (!retention_.keep) return;
    // The latest checkpoint at or before the limit becomes the first: what is older is folded into it.
    const Flicks limit = latest() - *retention_.keep;
    std::size_t first = 0;
    for (std::size_t index = 1; index < checkpoints_.size() && checkpoints_[index].at <= limit; ++index) first = index;
    if (first == 0) return;
    const auto folded = checkpoints_.begin() + static_cast<std::ptrdiff_t>(first);
    std::move(checkpoints_.begin(), folded, std::back_inserter(spare_));
    checkpoints_.erase(checkpoints_.begin(), folded);
    const std::size_t drop = checkpoints_.front().next - dropped_;
    changes_.erase(changes_.begin(), changes_.begin() + static_cast<std::ptrdiff_t>(drop));
    dropped_ += drop;
    if (cursor_next_ < dropped_ || cursor_.now() < earliest()) cursor_valid_ = false;
}

std::expected<void, Error> Recording::seek(Flicks at) noexcept {
    if (at < earliest()) return std::unexpected(Error{Errc::not_kept, std::format("{} flicks; the earliest kept is {}", at, earliest())});
    bool restored = false;
    if (!cursor_valid_ || at < cursor_.now()) {
        // The nearest checkpoint at or before `at`, its changes after it replayed.
        const Checkpoint* from = &checkpoints_.front();
        for (const Checkpoint& checkpoint : checkpoints_) {
            if (checkpoint.at > at) break;
            from = &checkpoint;
        }
        (void)cursor_.restore(from->state);
        cursor_next_ = from->next;
        cursor_valid_ = true;
        restored = true;
    }
    cursor_.clear_taken();
    cursor_.clear_effects();
    const std::size_t total = dropped_ + changes_.size();
    while (cursor_next_ < total && change(cursor_next_).at <= at) apply(cursor_, change(cursor_next_++));
    cursor_.advance(at);
    if (restored) {
        cursor_.clear_taken();
        cursor_.clear_effects();
    }
    return {};
}

}  // namespace mlibs::statechart
