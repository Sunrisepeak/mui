// meng.agent:presence — where each participant is: what they point at, where their keys and text go, and what they
// have selected (D-419; the kernel's, for every subject alike: an interface, a world, a document, a workbench). A
// place is a semantic one — a subject, an address in it and a place in that address's own space —, never a pixel and
// never the system's pointer, so those whose layouts and zoom differ see the same thing pointed at. It is what each
// shows the others, not a claim: it holds nothing back, and nothing of it is part of any history.
export module meng.agent:presence;

import std;

export namespace meng::agent {

// A point, or a box, in an address's own space: what the numbers measure is the subject's (a node's own box, a clip's
// seconds and value, a world's metres). None: the address as a whole.
struct Place {
    std::array<double, 4> at{};
    std::uint8_t          count = 0;  // how many of them are given: 0 … 4
    [[nodiscard]] std::span<const double> values() const noexcept { return {at.data(), count}; }
    [[nodiscard]] bool operator==(const Place& other) const noexcept;
};

// A thing of a subject, by its address there.
struct Target {
    std::string subject;
    std::string at;
    [[nodiscard]] bool operator==(const Target&) const = default;
};

// What a participant points at: the thing, where in it, the moment (a timeline's, seconds) and what they are doing
// there (an operation's name, "drag").
struct Pointed {
    Target                target;
    Place                 place;
    std::optional<double> time;
    std::string           doing;
    [[nodiscard]] bool operator==(const Pointed&) const = default;
};

// One participant's: each part with when it last changed, on the owner's clock (seconds).
struct Participant {
    std::string            actor;  // as openas writes it, without what it came through ("agent:ada")
    std::optional<Pointed> pointer;
    std::optional<Target>  focus;
    std::vector<Target>    selection;
    double                 pointed = 0, focused = 0, selected = 0;
    double                 came = 0;
};

// The book of them, one a process's sessions share as they share claims. It is the owner's: no other thread.
class Presence {
public:
    // `actor` is here, wherever they are: whoever acts is, before anything says where. Here already: nothing.
    void come(std::string_view actor, double now);
    // What `actor` points at now; none: they point at nothing. The same again changes nothing.
    void point(std::string_view actor, std::optional<Pointed> where, double now);
    // Where `actor`'s keys and text go now.
    void focus(std::string_view actor, std::optional<Target> where, double now);
    // What `actor` has selected, in the order given.
    void select(std::string_view actor, std::vector<Target> targets, double now);
    // The participant went: all of theirs with them.
    void leave(std::string_view actor);
    // Theirs, or nothing for one the book does not know.
    [[nodiscard]] const Participant* of(std::string_view actor) const noexcept;
    // Everyone's, in the order they came.
    [[nodiscard]] std::span<const Participant> all() const noexcept { return participants_; }
    // Raised by every change to anyone's: what draws the marks reads again when it moved.
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
    // The number a participant is told apart by — their colour —: 0, 1, … as they are first asked for, theirs from then
    // on, here or gone. Everyone who draws them asks this book, so one is the same wherever they are seen.
    [[nodiscard]] std::size_t number(std::string_view actor) const;

private:
    Participant& entry(std::string_view actor);

    std::vector<Participant>         participants_;
    mutable std::vector<std::string> numbered_;
    std::uint64_t            revision_ = 0;
};

// An actor's name in the book: openas's short form, so that one participant's sessions are one.
[[nodiscard]] std::string participant_of(std::string_view actor);

}  // namespace meng::agent
