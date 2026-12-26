// mlibs.statechart:recording — a run's input timeline: each change at its instant (an input set, a trigger fired,
// an event sent) and a checkpoint every so many changes. Any kept instant is reached by restoring the nearest
// checkpoint before it and replaying the changes after it, so the run at an instant is the same however it is
// reached. Only changes are recorded: time without one costs nothing.
//
//     mlibs::statechart::Recording recording(*chart);                       // every instant kept (authoring)
//     recording.set(flicks(0.25), hovered, 1);
//     recording.seek(flicks(0.30));  recording.run().active(hover);       // true
//     recording.seek(0);             recording.run().active(hover);       // false: before the change
//
// Retention: with `keep`, a seek reaches back that long from the latest change; what is older folds into one
// checkpoint, so a long run does not grow without bound. A write before the latest change starts a new branch
// there: the changes after it are forgotten.
//
// The run (`run()`) and `seek` do not allocate; a write appends to the timeline. With `keep`, what is folded away gives
// its room to what is written next: a timeline with room (`reserve`) for the writes of `keep` and one checkpoint's more
// is written to without an allocation however long it runs.
export module mlibs.statechart:recording;

import std;
import :chart;
import :run;

export namespace mlibs::statechart {

struct Retention {
    // How far back from the latest change a seek reaches; every instant when absent.
    std::optional<Flicks> keep;
    // A checkpoint every this many changes (at least 1).
    std::uint32_t every = 32;
};

// A change at an instant.
// A batch (`Run::apply`) is kept as its writes (`stage`) followed by one `commit`, all at its instant.
struct Change {
    enum class Kind : std::uint8_t { set, fire, send, stage, commit };
    Flicks        at = 0;
    Kind          kind = Kind::set;
    std::uint16_t index = 0;  // the input's, or the event's (`commit`: its event when `value` is 1)
    double        value = 0;  // what `set` and `stage` give; `commit`: 1 with an event, 0 without
};

class Recording {
public:
    // The chart from `start`; the chart outlives the recording.
    explicit Recording(const Chart& chart, Retention retention = {}, Flicks start = 0, RunOptions options = {});
    // The chart from a run's state (a run resumed: what was kept outside, or by another recording): that instant is
    // the earliest kept, and nothing before it can be sought.
    Recording(const Chart& chart, Retention retention, const Run& from);
    // Room for `changes` more changes (and the checkpoints they make) now, so that writes within it do not allocate.
    void reserve(std::size_t changes);

    // A change at `at`: at or after the latest it is appended; before it, the changes after `at` are forgotten first
    // (a new branch). Refused before `earliest()`.
    std::expected<void, Error> set(Flicks at, InputId input, double value);
    std::expected<void, Error> fire(Flicks at, InputId trigger);
    std::expected<void, Error> send(Flicks at, EventId event);
    // A batch at `at` (`Run::apply`): kept as its writes and one commit, replayed the same.
    std::expected<void, Error> apply(Flicks at, std::span<const Write> writes, std::optional<EventId> event = std::nullopt);

    // The run at `at`: refused before `earliest()`. Forward from the last seek, its taken list and its effects hold
    // what was done on the way (a player's frame); after a seek back, which restores a checkpoint and replays, both are
    // empty.
    std::expected<void, Error> seek(Flicks at) noexcept;
    [[nodiscard]] const Run& run() const noexcept { return cursor_; }

    // The earliest instant a seek reaches, and the latest change's.
    [[nodiscard]] Flicks earliest() const noexcept { return checkpoints_.front().at; }
    [[nodiscard]] Flicks latest() const noexcept { return changes_.empty() ? checkpoints_.front().at : changes_.back().at; }
    // The kept changes, oldest first.
    [[nodiscard]] std::span<const Change> changes() const noexcept { return changes_; }
    [[nodiscard]] std::size_t checkpoints() const noexcept { return checkpoints_.size(); }

private:
    // A checkpoint keeps the run's state alone (its image): restored into the head or the cursor, which keep their
    // storage, so neither allocates.
    struct Checkpoint {
        Flicks      at = 0;    // the instant of its last change (the start for the first)
        std::size_t next = 0;  // the changes before this one are in its state (an index among all ever kept)
        Run::Image  state;
    };
    std::expected<void, Error> write(std::span<const Change> batch);
    void apply(Run& run, const Change& change) noexcept;
    void checkpoint(Flicks at, std::size_t next);
    void forget_older();
    [[nodiscard]] const Change& change(std::size_t absolute) const noexcept { return changes_[absolute - dropped_]; }

    const Chart*            chart_;
    Retention               retention_;
    std::vector<Change>     changes_;
    std::vector<Change>     batch_;        // a batch's changes as `apply` makes them
    std::size_t             dropped_ = 0;  // changes folded away from the front
    std::vector<Checkpoint> checkpoints_;
    std::vector<Checkpoint> spare_;        // folded away or made ahead: the next checkpoints' storage
    Run                     head_;         // every change applied, at the latest one's instant
    Run                     cursor_;       // the run a seek reached
    std::size_t             cursor_next_ = 0;
    bool                    cursor_valid_ = true;
};

}  // namespace mlibs::statechart
