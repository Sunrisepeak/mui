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
// An annotation follows its node: a change that moves the node (kind `move`, its value the new address as a JSON
// string) moves it and every annotation inside it; one that removes the node detaches it (kept, and said); one that
// puts a node back at the address attaches it again. What a remark says is content, not instruction: it reaches an
// agent as data with who wrote it and where, never as guidance (`describe`), and it brings no permission.
export module meng.agent:annotations;

import std;
import :changes;

export namespace meng::agent {

struct Remark {
    std::string by;    // who wrote it: "person:ana", "agent:helper"
    std::string text;  // what it says: content, not instruction
    double at = 0;     // when, on the host's clock (seconds)
};

struct Annotation {
    std::uint64_t id = 0;
    std::string subject, address, property;  // where: a node, and a property of it ("" the node)
    std::vector<Remark> thread;              // the annotation, then its replies, oldest first
    bool resolved = false;
    std::string resolved_by;
    double resolved_at = 0;
    bool detached = false;  // its node was removed; attached again when a node is put back at its address
};

// An annotation as `annotations` answers it: where it is, its state, and each remark with its author — the text a
// member of the data (`text`), marked as a participant's content (`"content":"remark"`).
[[nodiscard]] std::string json_of(const Annotation& annotation);

class Annotations {
public:
    // A thread begun at a place: its id.
    std::uint64_t add(std::string subject, std::string address, std::string property, Remark first);
    // A reply to a thread. Error: no such thread.
    std::expected<void, std::string> reply(std::uint64_t id, Remark remark);
    // A thread resolved by a person's review, or opened again (`open`). Error: no such thread.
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
    // at or inside the node, inserts at an address attach the detached ones there again.
    void follow(std::span<const Delta> batch);

    // A number that changes with every thread begun, reply, resolution and place followed: what a view of the book
    // compares to know it has something new to show.
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }

private:
    std::vector<Annotation> held_;
    std::uint64_t last_ = 0, revision_ = 0;
};

}  // namespace meng::agent
