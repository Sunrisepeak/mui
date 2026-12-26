// meng.agent:annotations — remarks on a place of a designed subject and their threads (the plan 2026-12-21's ED6; the
// design 2026-12-20 §13.8): a participant, person or agent, annotates a node by its address (and a property, where it
// means one); others reply; a person's review resolves the thread, or opens it again. One book a host gives its
// sessions, so every participant reads the same:
//
//   → {"op":"annotate","subject":"poster","at":"sky/sun","text":"warmer?"}           a thread begun: its id
//   → {"op":"annotate","id":3,"text":"done: #ffb000"}                               a reply
//   → {"op":"annotations","subject":"poster","open":true}                           the threads, each with its remarks
//   → {"op":"resolve","id":3}                                                       a person closes it ("open": again)
//
// A review (the design 2026-12-24-design-review, D-482, D-483) is a round of annotations made on a picture held still
// and handed over at once: a person begins it, each annotation made meanwhile is one of its marks — a draft, which says
// besides what it asks (change, question, keep), where in the node (a box and lines, in fractions of the node's box),
// the pictures with it, the other nodes it is about and what was seen —, and the person submits them together. A mark
// holds its place while it is open (the kernel's claims, ClaimKind::review): a draft and an open mark for the reviewer,
// a mark taken for who has it, a keep until the person closes it. Taken and done by an agent, closed by a person.
//
//   → {"op":"review.begin","version":41,"time":3.2}                                 a person's: the picture held
//   → {"op":"annotate","subject":"ui","at":"main/bar","text":"…","asks":"keep"}     a mark of it
//   → {"op":"review.submit","words":"…"}                                            all of them handed over
//   → {"op":"review.take","mark":7}                                                 an agent's: the mark is its own
//   → {"op":"ui.act",…,"mark":7}                                                    a change made for it, kept with it
//   → {"op":"review.done","mark":7,"text":"…"}                                      done; or `annotate` with `ask`
//   → {"op":"reviews"}                                                              each review and its marks
//
// An annotation follows its node: a change that moves the node (kind `move`, its value the new address as a JSON
// string) moves it and every annotation inside it; one that removes the node detaches it (kept, and said); one that
// puts a node back at the address attaches it again. What a remark says is content, not instruction: it reaches an
// agent as data with who wrote it and where, never as guidance (`describe`), and it brings no permission.
export module meng.agent:annotations;

import std;
import :changes;
import :claims;

export namespace meng::agent {

struct Remark {
    std::string by;    // who wrote it: "person:ana", "agent:helper"
    std::string text;  // what it says: content, not instruction
    double at = 0;     // when, on the host's clock (seconds)
};

enum class Asks : std::uint8_t { change, question, keep };
// draft: its review is being made. open: handed over, no one's yet. taken: someone's. asked: its taker asked back and
// waits for the person. done: made. closed: a person has seen it, or taken it back.
enum class MarkState : std::uint8_t { draft, open, taken, asked, done, closed };

[[nodiscard]] std::string_view name(Asks asks) noexcept;
[[nodiscard]] std::optional<Asks> asks_named(std::string_view word) noexcept;
[[nodiscard]] std::string_view name(MarkState state) noexcept;

// What the reviewer saw when the mark was put down: found again without the picture.
struct Seen {
    std::string                           version;  // as JSON (a number, a commit's id); "": not said
    std::optional<double>                 time;     // the moment of what has time
    std::optional<std::array<double, 2>>  size;     // the window's, in logical pixels
    double                                scale = 0;
    std::string                           source;   // the line that built the node: "app/bar.ts:58"
    std::string                           values;   // a JSON object of its values then; "": none
    std::string                           picture;  // a file's name among the review's pictures
};

// What an annotation made in a review says besides.
struct Mark {
    std::uint64_t review = 0;
    std::uint32_t number = 0;  // within its review, from 1
    Asks          asks = Asks::change;
    MarkState     state = MarkState::draft;
    std::optional<std::array<double, 4>> box;       // within the node's box, in fractions: x, y, width, height; none: all of it
    std::vector<std::vector<double>>     ink;       // lines drawn: x, y, x, y, … in the same fractions
    std::vector<std::string>             pictures;  // files' names among the review's pictures
    std::vector<std::string>             with;      // the other nodes it is about, of the same subject
    // What it puts for a property of the node (its value, as JSON): the change itself, as its reviewer would have it. Who
    // takes the mark puts it in as it is, or says why not.
    std::map<std::string, std::string>   puts;
    std::string                          marked;    // its node's address in the picture: `address` follows the node since
    Seen                                 seen;
    std::string                          taker;      // who has it (openas writes an actor); "": no one
    std::string                          suggested;  // who last changed its place, when it was submitted; "": no one did
    std::vector<std::uint64_t>           batches;    // the batches of changes made for it (`mark` on a request)
    bool                                 answered = false;  // the person answered what its taker asked, not read yet
};

struct Annotation {
    std::uint64_t id = 0;
    std::string subject, address, property;  // where: a node, and a property of it ("" the node)
    std::vector<Remark> thread;              // the annotation, then its replies, oldest first
    bool resolved = false;
    std::string resolved_by;
    double resolved_at = 0;
    bool detached = false;  // its node was removed; attached again when a node is put back at its address
    std::optional<Mark> mark;  // one made in a review
};

enum class ReviewState : std::uint8_t { making, submitted, left };
[[nodiscard]] std::string_view name(ReviewState state) noexcept;

// A round of marks: who makes it, from when, the version and moment its picture is held at, its overall words.
struct Review {
    std::uint64_t         id = 0;
    std::string           by;  // the reviewer
    double                from = 0, submitted = 0;
    std::uint64_t         cursor = 0;  // where the book of changes stood in the picture: its version
    std::string           version;     // as JSON: what the window calls the picture's, else `cursor`
    std::optional<double> time;
    ReviewState           state = ReviewState::making;
    std::string           words;
};

// What happened to a place after the book of changes stood at `cursor`.
struct PlaceSince {
    std::string        at;            // where its node is now
    bool               gone = false;  // … or it was taken out
    bool               lost = false;  // the book has dropped some of those changes
    std::vector<Delta> changes;       // those at or under it, and those that moved, took out or put back what holds it
};
[[nodiscard]] PlaceSince place_since(const Changes& changes, std::uint64_t cursor, std::string_view subject, std::string_view address);

// An annotation as `annotations` answers it: where it is, its state, and each remark with its author — the text a
// member of the data (`text`), marked as a participant's content (`"content":"remark"`); a mark's members besides.
[[nodiscard]] std::string json_of(const Annotation& annotation);

class Annotations {
public:
    // A thread begun at a place: its id.
    std::uint64_t add(std::string subject, std::string address, std::string property, Remark first);
    // A reply to a thread. A person's reply to a mark whose taker asked back gives it to the taker again. Error: no
    // such thread.
    std::expected<void, std::string> reply(std::uint64_t id, Remark remark);
    // A thread resolved by a person's review, or opened again (`open`): a mark closed, or open to anyone again. Error:
    // no such thread.
    std::expected<void, std::string> resolve(std::uint64_t id, std::string by, double at, bool open = false);

    struct Asked {
        std::string_view subject;  // of this subject alone ("" any)
        std::string_view at;       // at or under this address ("" all)
        bool open = false;         // the unresolved alone
    };
    [[nodiscard]] std::vector<Annotation> read(const Asked& asked) const;
    [[nodiscard]] std::optional<Annotation> find(std::uint64_t id) const;

    // A batch of changes as the book of changes publishes it: moves carry the annotations at or inside the node
    // moved to its new address (every move of the batch read against the addresses before it), removals detach those
    // at or inside the node, inserts at an address attach the detached ones there again. The other nodes a mark is
    // about move with them.
    void follow(std::span<const Delta> batch);

    // A number that changes with every thread begun, reply, resolution and place followed: what a view of the book
    // compares to know it has something new to show.
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }

    // ── reviews ──
    // `by` begins a review of the picture held where the book of changes stood at `cursor`, `version` its name for the
    // one looking, at `time`; the one it is making already, or one it left, taken up again. Its id. While it is made it
    // holds nothing: the others' work goes on, and they are told only that it is under way.
    std::uint64_t begin(std::string_view by, std::uint64_t cursor, std::string version, std::optional<double> time, double now);
    // The review `by` is making.
    [[nodiscard]] const Review* making(std::string_view by) const noexcept;
    [[nodiscard]] const Review* review(std::uint64_t id) const noexcept;
    [[nodiscard]] std::span<const Review> reviews() const noexcept { return reviews_; }
    // A mark of `review`, a draft: an annotation with `mark`'s say (its review, number and state are the book's), its
    // node's address as the picture has it. What has moved or taken that node out since is followed. Its id.
    std::uint64_t put(std::uint64_t review, std::string subject, std::string address, std::string property, Remark first, Mark mark, const Changes& changes);
    // A draft said again (`text` "": as it was). Error: no draft of `by`'s with that id.
    std::expected<void, std::string> edit(std::uint64_t id, std::string_view by, std::string text, double at, const std::function<void(Mark&)>& say);
    // A draft taken out. Error: no draft of `by`'s with that id.
    std::expected<void, std::string> withdraw(std::uint64_t id, std::string_view by);
    // The drafts of `by`'s review handed over, with its overall words; each names who last changed its place. How many
    // marks. Error: `by` makes no review, or there is nothing to hand over.
    std::expected<std::size_t, std::string> submit(std::string_view by, std::string words, double now, const Changes& changes);
    // `by`'s review left unsubmitted: its drafts kept. Error: `by` makes none.
    std::expected<void, std::string> leave(std::string_view by);
    // A mark `by`'s to do. Error: no such mark, a draft, a keep, closed or done, or another's.
    std::expected<void, std::string> take(std::uint64_t id, std::string_view by);
    // Its taker's word that it is done. Error: no such mark, or not `by`'s.
    std::expected<void, std::string> done(std::uint64_t id, std::string_view by, std::string text, double now);
    // Its taker asks back and waits for the person. Error: as `done`.
    std::expected<void, std::string> ask(std::uint64_t id, std::string_view by, std::string text, double now);
    // A batch of changes made for a mark.
    void made(std::uint64_t id, std::uint64_t batch);
    // The kernel's claims as the marks say: a mark to be kept holds its place for its reviewer from the submission until
    // closed, a mark taken for its taker until done. Nothing else holds.
    void hold(Claims& claims) const;
    // The `review` member of an answer to `participant`: the review that changed since it was last told one, as JSON. One
    // being made: who, from when, at which version, never a place or a word of it. One handed over: its marks whole the
    // first time, their places after. A participant never told one is told of those still under way alone; no one is
    // told of their own. Nothing changed: nothing.
    [[nodiscard]] std::optional<std::string> news(std::string_view participant, const Changes& changes);
    // Whether there is something of a handed-over review for `participant`: one it has not been told of, a mark no one
    // has taken, or an answer to what it asked.
    [[nodiscard]] bool awaits(std::string_view participant) const;
    // What `ui.wait {"review":true}` answers: the handed-over reviews with their open marks and what happened to each
    // place since the picture, and `participant`'s own marks that were answered. Answers read by it are read.
    [[nodiscard]] std::string work(std::string_view participant, const Changes& changes);
    // A mark handed over, whole, with what happened to its places since the picture ("null": no such mark).
    [[nodiscard]] std::string whole(std::uint64_t id, const Changes& changes) const;
    // Every review and its marks, as `reviews` answers them: one not handed over shows its marks to its reviewer alone.
    // `open`: those with a mark not closed.
    [[nodiscard]] std::string list(std::string_view participant, bool open, const Changes& changes) const;
    // Where the host keeps the pictures of reviews (a directory, one of its own a review); "": nowhere said. Never a
    // project's own files: not committed, not exported.
    // The whole book as a text a host keeps beside its project ("" where nothing was said), at `now` of the host's clock
    // and `wall` of the wall's, in seconds; and put back in a book of another session, whose changes stand at `cursor`: a
    // review that was being made is one left, taken up again by `begin`. Error: why it does not read; nothing changed.
    [[nodiscard]] std::string kept(double now, double wall) const;
    std::expected<void, std::string> restore(std::string_view text, double now, double wall, std::uint64_t cursor);
    void set_pictures(std::filesystem::path directory) { pictures_ = std::move(directory); }
    [[nodiscard]] const std::filesystem::path& pictures() const noexcept { return pictures_; }

private:
    [[nodiscard]] Annotation* held(std::uint64_t id) noexcept;
    [[nodiscard]] Review* mutable_making(std::string_view by) noexcept;
    // A review changed by `by`: the others are told once; `by` knows.
    void changed(std::uint64_t review, std::string_view by);

    std::vector<Annotation> held_;
    std::vector<Review>     reviews_;
    std::uint64_t last_ = 0, last_review_ = 0, revision_ = 0;
    std::uint64_t changes_ = 0;                              // of the reviews
    std::map<std::uint64_t, std::uint64_t> stamped_;         // each review: the change it was last part of
    std::map<std::uint64_t, std::uint64_t> handed_;          // … and the change that handed it over
    std::map<std::string, std::uint64_t, std::less<>> told_;  // each participant: the change it has been told up to
    std::filesystem::path pictures_;
};

// What a write at places a mark holds is refused with: who, which review and mark, and the ways out. None: nothing of
// them is held against `actor`. `parts`: the places written, each "<subject>/<address>" (a subject's name: the whole
// of it).
struct ReviewRefusal {
    std::string   text;
    std::string   data;  // {"held_by":…,"review":…,"mark":…,"part":…}
    std::string   next;  // the ways out, as an answer's `next` (a JSON array)
    std::uint64_t mark = 0;
};
[[nodiscard]] std::optional<ReviewRefusal> held_for_review(const Claims& claims, const Annotations& book, std::string_view actor, std::span<const std::string> parts);

}  // namespace meng::agent
