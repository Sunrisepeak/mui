// meng.agent:facts — what was asked of a process's subjects, as facts (D-186,
// norm 11): every operation that changes something and every request that
// failed, each one record with a number — who asked, of which subject, what,
// how it ended and why, recorded when its answer ends (a subject may end one
// at a later safe point: it is on record then, under the number it was given). A log line, a trace and a diagnostic are readings of
// such a record, not other records: the line `mlibs.log` keeps and the
// instant a trace being taken has (`mlibs.trace`, `args.fact`) carry the
// same number (`fact`, its book's: a process with several books tells them
// by who asked), and so does the result the one who asked was answered with. An agent reads them as they are, by what they are about:
//
//   → {"op":"log"}                                   the latest, the oldest first
//   → {"op":"log","since":12,"failed":true}          those after a number that failed
//   → {"op":"log","subject":"matter","limit":5}      a subject's latest
//
// A book keeps the latest (256 by default); numbers go on from 1 and are not
// used again. One kept in a file (`kept_in`) is the same book across runs. Recording is a cold path: a request is one, never a cell's or a
// pixel's step.
export module meng.agent:facts;

import std;
import openas;
import mlibs.hash;

export namespace meng::agent {

struct Fact {
    std::uint64_t  id = 0;       // 1, 2, … in its book
    std::string    subject;      // "" when the request named none that is here
    std::string    operation;
    openas::Effect effect = openas::Effect::read;
    openas::Actor  actor{openas::Kind::agent, {}, {}};
    std::string    through;      // the connection that asked in `actor`'s name, by its own actor (short form); empty: as itself
    std::string    outcome;      // "done", or the error's code
    std::string    text;         // what the error said (empty when done)
    std::string    request;      // the request as it came: one JSON object
    std::string    at;           // where the subject's own record has the change (Subject::recorded): a JSON object, or empty
    std::string    basis;        // why it ran, asked first or was refused: the layer, the grant, or the cap and the mode
                                 // (Access::decide_with_basis; empty where no one decides)
    std::string    seal;         // a remote participant's signature of the request (meng.agent.remote, MK4): a JSON object
                                 // {"by","seq","binding","signature"} the authority checked; empty: none
};

// A fact as a line a person reads: "agent:ada matter.place → done", "agent matter.heat → invalid-argument: …".
[[nodiscard]] std::string line_of(const Fact& fact);
// … and as JSON, what `log` answers.
[[nodiscard]] std::string json_of(const Fact& fact);

class Facts {
public:
    explicit Facts(std::size_t capacity = 256) : capacity_(capacity) {}
    // A book kept in a file, a fact a JSON line: what was asked stays on record across the runs of a program
    // that answers a request a run (a command with a pipe). The latest are read back and the numbers go on
    // from the last; a line that is no fact is passed over. A file that cannot be written keeps nothing —
    // the book still works for the run.
    [[nodiscard]] static std::shared_ptr<Facts> kept_in(std::filesystem::path file, std::size_t capacity = 256);
    // A number taken for a fact before it is whole: given with the result, then recorded under it.
    [[nodiscard]] std::uint64_t reserve() noexcept { return ++last_; }
    // Kept — under the number it has, or the next when it has none — and written to the log (category
    // `agent.<subject>`, at info) with its number.
    std::uint64_t record(Fact fact);
    struct Asked {
        std::uint64_t    since = 0;      // those after this number
        std::string_view subject;        // of this subject alone ("" for any)
        bool             failed = false; // only those that did not end `done`
        std::size_t      limit = 50;     // the latest so many
        std::string_view actor;          // by this actor alone, as openas writes one without its chain ("" for any)
    };
    [[nodiscard]] std::vector<Fact> read(const Asked& asked) const;
    [[nodiscard]] std::uint64_t last() const noexcept { return last_; }

    // The chain over what was recorded (mlibs.hash; the design 2026-12-21 §4.8): each fact's JSON line an entry, in
    // the order recorded, a line in a file carrying its link's hash (`"link"`). Its head: how many, the last hash.
    [[nodiscard]] mlibs::hash::Head head() const noexcept { return chain_.head(); }
    // Its links from a place (0, 1, …), at most `limit`: what a participant checks a head it kept against.
    [[nodiscard]] std::vector<mlibs::hash::Link> links(std::uint64_t from, std::size_t limit = 1024) const;
    struct Verified {
        mlibs::hash::Head head;
        std::uint64_t unlinked = 0;  // lines written before books had chains: linked as they were read, not before
    };
    // Whether the book is as its chain says: one in a file, each line against its link and the whole against the
    // head held here, so a line altered, moved, removed or added is found; one kept for the run, its links.
    [[nodiscard]] std::expected<Verified, mlibs::hash::Break> verify() const;
    // Where it is kept (empty: for the run alone).
    [[nodiscard]] const std::filesystem::path& file() const noexcept { return file_; }
    // The book as a file a reader checks without its writer (verify_book): one kept in a file, that file as it is; one
    // kept for the run, each fact a line with its link, in the order recorded — while it still holds every fact it
    // recorded. The head the copy is checked against. Error: the file cannot be written, or the book holds only its latest.
    [[nodiscard]] std::expected<mlibs::hash::Head, std::string> copy_to(const std::filesystem::path& file) const;

private:
    std::size_t      capacity_;
    std::uint64_t    last_ = 0;
    std::deque<Fact> kept_;
    std::filesystem::path file_;  // empty: kept for the run alone
    mlibs::hash::Chain chain_;
};

// A book in a file checked without its writer: each line against its link and, given one, against a head kept
// elsewhere (a head an authority signed). The head the file comes to, or the first break.
[[nodiscard]] std::expected<Facts::Verified, mlibs::hash::Break> verify_book(const std::filesystem::path& file,
                                                                             std::optional<mlibs::hash::Head> head = std::nullopt);

}  // namespace meng::agent
