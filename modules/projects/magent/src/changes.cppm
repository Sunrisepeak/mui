// meng.agent:changes — what changed, by address, as a book every reader reads the same (the design 2026-12-20 §11.4,
// §13.2; the plan's K2, K3). A subject says, with its answer, which nodes and properties a request changed
// (Answer::changed); once the answer ends done, the session publishes them here as one batch — a safe point's — and
// each change takes the next cursor. A reader asks for the changes after its cursor, under an address if it likes;
// two readers with the same cursor read the same sequence, and one that went away goes on from its cursor:
//
//   → {"op":"changes","subject":"poster","at":"sky","since":12}
//   ← {"changes":[{"cursor":13,"subject":"poster","address":"sky/sun","property":"fill","kind":"set","value":"#3366ff",
//                   "by":"agent:helper","fact":7}],"cursor":13,"lost":false}
//
// Within one batch, a property set twice is one change (its last value). A book keeps the latest (4096 by default);
// a cursor older than the oldest kept is answered `lost` — read the tree again. Each change keeps who made it and the
// request that takes its batch back (`undo`), so a property's last writer is known (K3) and a participant takes back
// its own last change, refused when another has changed the same place since.
export module meng.agent:changes;

import std;
import openas;

export namespace meng::agent {

struct Delta {
    std::uint64_t cursor = 0;  // its place in the book: 1, 2, …
    std::string subject;
    std::string address;       // the node changed ("" the subject itself)
    std::string property;      // "" the node whole (inserted, removed, moved)
    std::string kind = "set";  // set insert remove move
    std::string value;         // the value set, JSON ("" not given)
    std::string undo;          // the request that takes its batch back ("" none known)
    openas::Actor actor{openas::Kind::agent, {}, {}};
    std::uint64_t fact = 0;    // the fact its request is on record as
    std::uint64_t batch = 0;   // the batch it came in: what one request (or one transaction) changed
    bool undone = false;       // taken back since
    bool reviewed = false;     // a person looked at it (an agent's change; a person's is reviewed as it is made)
    double at = 0;             // when it was published, on the host's clock (seconds)
};

// A change as JSON, what `changes` answers.
[[nodiscard]] std::string json_of(const Delta& delta);

// A transaction under way (`begin` … `commit`): its changes are applied as they come but held back from the book,
// published as one batch when committed, taken back in reverse when discarded — or when a person writes one of its
// places meanwhile (taken over: `taken_by` names them).
struct Pending {
    std::string actor;               // short form
    std::vector<Delta> deltas;
    std::vector<std::string> undos;  // each change's request that takes it back, in the order made
    std::uint64_t since = 0;         // the book's cursor when it began
    std::vector<std::uint64_t> marks;  // the review marks its requests named (`mark`)
    std::string taken_by;
    // Of what an operation's own requests changed (Request::delegate): the subjects that said a way back, and whether
    // the operation has ended — what comes later is published by itself.
    std::vector<std::string> answered;
    bool closed = false;
};

class Changes {
public:
    explicit Changes(std::size_t capacity = 4096) : capacity_(capacity) {}

    // One safe point's changes, published together: a property set twice in it is one change, its last value; each
    // takes the next cursor, all the same batch. The batch's number (0: nothing to publish).
    std::uint64_t publish(std::vector<Delta> batch);

    struct Asked {
        std::uint64_t    since = 0;  // those after this cursor
        std::string_view subject;    // of this subject alone ("" any)
        std::string_view at;         // under this address alone ("" all)
        std::size_t      limit = 200;
    };
    [[nodiscard]] std::vector<Delta> read(const Asked& asked) const;
    [[nodiscard]] std::uint64_t last() const noexcept { return last_; }
    // Whether the changes after `since` are all still kept (false: some were dropped; read the tree again).
    [[nodiscard]] bool kept_since(std::uint64_t since) const noexcept;

    // Told of each batch as it is made — published, or held in an open transaction (`held`: no cursor yet) — while what it
    // answers is held: how a window shows a change when it is made, whoever made it, instead of looking for one. It
    // publishes nothing itself.
    using Told = std::function<void(std::span<const Delta> batch)>;
    [[nodiscard]] std::shared_ptr<void> on_change(Told told);
    void held(std::span<const Delta> batch);  // (the session says so)

    // The latest batch of `actor`'s (by its short form) that is not taken back, nor itself a taking back: what
    // `undo` takes back. Empty: none.
    [[nodiscard]] std::vector<Delta> last_of(std::string_view actor) const;
    // A change after `batch` by another than `actor` at a place the batch changed (the same node and property, or
    // inside a node it changed whole): what refuses taking the batch back.
    [[nodiscard]] std::optional<Delta> since_by_other(std::uint64_t batch, std::string_view actor) const;
    // What `actor` last took back of theirs: its changes, and those of each batch that took it back, the latest first —
    // what `redo` takes back in turn. Empty: nothing was, or they have changed something since (a change begins anew:
    // what was taken back before it stays so).
    struct TakenBack {
        std::vector<Delta>              changes;
        std::vector<std::vector<Delta>> by;
    };
    [[nodiscard]] TakenBack last_taken_back(std::string_view actor) const;
    // The batch taken back: its changes marked, so `undo` goes to the one before.
    void mark_undone(std::uint64_t batch);
    // A batch that takes another back (0: none of the book, what a transaction held): not itself taken back by `undo`.
    void mark_reverting(std::uint64_t batch, std::uint64_t taken);
    // A batch by which `redo` did one again: `undo` takes it back as any, and what was taken back before it may be done
    // again after it.
    void mark_redone(std::uint64_t batch) { redone_.insert(batch); }
    // A transaction opened: kept (weakly) so that a person's write can take it over.
    void open(const std::shared_ptr<Pending>& pending);
    // A person's write at a place: every open transaction of another actor that changed it is taken over.
    void take_over(std::string_view subject, std::string_view address, std::string_view property, std::string_view by);
    // An agent's changes marked as looked at by a person: one batch, or all under an address of a subject. How many.
    std::size_t review(std::optional<std::uint64_t> batch, std::string_view subject, std::string_view at);
    // Every open transaction taken over (`stop`): each is dropped at its owner's next request.
    void take_over_all(std::string_view by);
    // A write under way: its answer may come later (a subject in another process, on another machine), and only then is
    // it in the book. What acts on an actor's writes — `undo`, `commit`, `discard` — waits until none of its is:
    // `when_settled` calls back at once when there is none, else as the last one ends.
    void begin(std::string_view actor);
    void end(std::string_view actor);
    void when_settled(std::string_view actor, std::function<void()> then);
    // Whether another than `actor` changed this place after `since` (what a transaction's rollback leaves alone).
    [[nodiscard]] bool changed_by_other_since(std::uint64_t since, std::string_view actor, std::string_view subject, std::string_view address, std::string_view property) const;

private:
    void tell(std::span<const Delta> batch);
    [[nodiscard]] std::vector<Delta> of_batch(std::uint64_t batch) const;

    std::size_t capacity_;
    std::uint64_t last_ = 0, batches_ = 0;
    std::deque<Delta> kept_;
    std::map<std::uint64_t, std::uint64_t> reverting_;  // each batch that took one back, and which
    std::set<std::uint64_t> redone_;
    std::vector<std::weak_ptr<Told>> told_;
    std::vector<std::weak_ptr<Pending>> open_;
    struct UnderWay {
        std::size_t writes = 0;
        std::vector<std::function<void()>> waiting;
    };
    std::map<std::string, UnderWay, std::less<>> under_way_;  // by actor, in its short form
};

}  // namespace meng::agent
