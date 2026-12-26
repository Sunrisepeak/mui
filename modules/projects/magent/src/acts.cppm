// meng.agent:acts — what each participant did, as acts (D-434): a request is one act — who, which kind, at which
// places, from what to what, how it ended, why, from when to when. The kernel makes them of the request, what it
// changed (:changes) and its answer, so an operation of any subject, a plugin's too, is an act without a line of its
// own. Who shows participants draws from them (omui's presence), a recorder keeps them (:work); neither holds anything
// back: an act is told, never waited for.
//
//     auto acts = std::make_shared<Acts>();                       // one a process's sessions share, as their books
//     auto held = acts->on_act([&](const Act& act) { … });        // told as it begins (`ended` < 0) and as it has ended
export module meng.agent:acts;

import std;
import openas;
import :presence;

export namespace meng::agent {

// What an act is, whatever the operation: read off its answer and what it changed.
//   look    a place read, by an agent       insert  something put in             undo    a batch taken back
//   point   a place shown to the others     remove  something taken out          ask     it waits for a person's answer
//   select  things chosen                   move    something put elsewhere      refuse  it was not done
//   hold    a place claimed                 run     what is not answered at once say     words of theirs
//   set     a property given a value        type    text or a source written
enum class ActKind : std::uint8_t { look, point, select, hold, set, type, insert, remove, move, run, undo, ask, refuse, say };
[[nodiscard]] std::span<const std::string_view> act_kind_names() noexcept;
[[nodiscard]] std::string_view act_kind_name(ActKind kind) noexcept;
[[nodiscard]] std::optional<ActKind> parse_act_kind(std::string_view name) noexcept;

struct Act {
    std::uint64_t         number = 0;   // 1, 2, … in its book
    std::string           actor;        // as the presence book names them ("agent:ada")
    ActKind               kind = ActKind::look;
    std::string           operation;    // as asked: "document.set", "point", "undo"
    std::vector<Target>   targets;      // its places, the one asked for first; what it changed besides, in the order changed
    Place                 place;        // where in the first
    std::optional<double> time;         // the moment it was about (a timeline's, seconds)
    std::string           property;     // of a `set` or a `type`: which, its value before and after as JSON ("" not known)
    std::string           before, after;
    std::string           intent;       // why, in its asker's words (openas §6.7)
    std::string           code, text;   // of an `ask` or a `refuse`: the error's code and what it said; of a `say`: the words
    double                at = 0;       // when it was asked, on the book's clock (seconds)
    double                ended = -1;   // when it was answered (< 0: not yet)
    std::uint64_t         fact = 0;     // on record as (0: a reading)
    std::uint64_t         batch = 0;    // what it changed, in the book of changes (0: nothing)
    std::uint64_t         undoes = 0;   // of an `undo`: the batch it took back
    std::string           request;      // as it came: one JSON object
};

// The book of them: the owner's, no other thread. It keeps the latest.
class Acts {
public:
    explicit Acts(std::size_t capacity = 512) : capacity_(capacity) {}

    // One under way: told before its request runs, so whoever draws still sees where its places are. Its number.
    std::uint64_t begin(Act act);
    // It has ended: what it came to, by the number `begin` gave; told again. One the book no longer keeps is told all the same.
    void end(Act act);

    // One known before it is done — of work played again, whose record says what comes next —: told, whole, with its `at`
    // ahead of the clock; not kept: it is as it is done.
    void expect(const Act& act) { tell(act); }

    // Told of each, twice, while what it answers is held.
    using Told = std::function<void(const Act& act)>;
    [[nodiscard]] std::shared_ptr<void> on_act(Told told);
    // Whether anyone is told now: where no one is, a session need not make them.
    [[nodiscard]] bool followed() const noexcept;

    // Those after a number, the oldest first; `actor` "" for everyone's.
    [[nodiscard]] std::vector<Act> read(std::uint64_t since, std::string_view actor = {}, std::size_t limit = 200) const;
    // The one that made a batch: what an `undo` takes back. None once it is no longer kept.
    [[nodiscard]] const Act* of_batch(std::uint64_t batch) const noexcept;
    [[nodiscard]] std::uint64_t last() const noexcept { return last_; }

    // How far the person has read what was said here: up to the act of this number. Who said something finds out by it
    // whether it was read (a workbench's status tells each their own), and need not say it again.
    void read_to(std::uint64_t number) noexcept { read_to_ = std::max(read_to_, number); }
    [[nodiscard]] std::uint64_t read_to() const noexcept { return read_to_; }

private:
    void tell(const Act& act);

    std::size_t capacity_;
    std::uint64_t last_ = 0, read_to_ = 0;
    std::deque<Act> kept_;  // those that have ended, by their numbers
    std::vector<std::weak_ptr<Told>> told_;
};

// An act as JSON: what `acts` answers.
[[nodiscard]] std::string json_of(const Act& act);

}  // namespace meng::agent

namespace meng::agent {

// The record's (:work): what an act was, without who and when, as `json_of` has it; and read again. Error: what it is not.
[[nodiscard]] std::string what_of(const Act& act);
[[nodiscard]] std::expected<Act, std::string> read_what(std::string_view json);

}  // namespace meng::agent
