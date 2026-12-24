// meng.agent:work — what a session's work is recorded as (D-438): the `requests@1` a film's list is written in by hand,
// kept by the kernel as JSON lines while the participants work — each request that changed something (a pointer, a
// claim, a transaction as much as a file) as it came, at the second it had ended, by whom, the fact it is on record as
// and the hashes of the files it left changed; each act that changed nothing (an agent's look, what was refused, a
// question and a person's answer) as the act it was. The start is every file's hash; a file's text is kept by its hash
// before its first change (only what changes takes room); a file another program changed is a write of its own, its text
// kept. Played again on a copy, the same requests leave the same hashes, or the step and the file where they differ are
// named (D-439).
//
//   {"$format":"requests@1","work":{"began":"2026-12-23T06:05:00Z","window":{…},"files":{"src/walk.ts":"sha256:9f2c…"}}}
//   {"at":12.345,"as":"agent:ada","request":{"op":"document.set",…},"fact":88,"files":{"src/walk.ts":"sha256:41ab…"}}
//   {"at":12.6,"as":"agent:ada","act":{"kind":"look","operation":"props","targets":[{"subject":"document","at":"walk/leg"}]}}
//   {"at":13.02,"files":{"src/walk.ts":"sha256:77d0…"}}
//   {"at":13.4,"shown":{"fact":88,"began":12.9,"ended":13.4}}
//
// The record is only added to. When a window showed a step — after the step's line was written — is a line of its own
// after it, naming the step by its fact, the times on the record's clock; places of one step shown apart give a line
// each, with the `place`. Playing the record passes these lines by.
//
//     auto recorder = Recorder::start(acts, {.directory = project / ".mstudio/work", .texts = …, .began = …});
export module meng.agent:work;

import std;
import openas;
import :acts;

export namespace meng::agent {

// A file's text's hash, by its path; "" : no such file (taken away).
using FileStates = std::map<std::string, std::string>;

// When a window showed a step: from the first of it shown to the last, on the record's clock.
struct ShownAt {
    double began = 0, ended = 0;
};

// One step of a record: a request — when, by whom, as its JSON line —, an act that changed nothing, or a write no request
// made.
struct Requested {
    double             at = 0;
    openas::Actor      by{openas::Kind::agent, {}, {}};
    std::string        op, request;  // "": not one to ask
    std::optional<Act> act;          // what changed nothing: told again as it was, never asked
    std::uint64_t      fact = 0;
    FileStates         files;        // what it left changed
    std::string        was;          // of a request that set one value: the value before it (JSON; "": not said)
    std::optional<ActKind> kind;     // of a request: the kind of act it was (none: the record does not say)
    std::optional<ShownAt> shown;    // when a window showed it (none: not shown, or nobody measured it)
    [[nodiscard]] bool by_others() const noexcept { return request.empty() && !act; }  // another program's write
};

struct Requests {
    bool                   recorded = false;  // read from a record: it says each file's hashes (a list written by hand does not)
    std::string            began;             // when the session began
    std::string            window;            // how its window was laid out then, as its host writes that (JSON; "": not said)
    FileStates             files;  // each file's hash then
    std::vector<Requested> requests;
};

// A record (JSON lines) or a list's snapshot (`{"$format":"requests@1","requests":[{at, as, request}, …]}`), each step
// at or after the one before it. Error: what is wrong, at its line or its pointer.
[[nodiscard]] std::expected<Requests, std::string> read_requests(std::string_view text, std::string_view name);

struct RecordOptions {
    std::filesystem::path directory;  // where records are kept (`.mstudio/work`): one file a session, `objects/` beside
    // The files of the work as they are now, by path: what is written and not on disk yet included (Sources::texts).
    std::function<std::map<std::string, std::string>()> texts;
    std::string name;   // the record's file name, without its ending ("2026-12-23T06-05-00Z")
    std::string began;  // when, as RFC 3339
    std::string window;  // how the window is laid out now, as its host writes that (JSON; "": there is none)
    // Where a person's own pointer went is theirs: recorded once they turn it on (D-148).
    bool persons_pointer = false;
    // The host calls `look` when another program changes a file (its watch says so). Else each act that may write
    // looks first.
    bool watched = false;
    // Which requests are a person's view of the work and no work (whether its motions are shown, their pace): no step of
    // the record, and the `undo` of one is none either.
    std::function<bool(const Act& act)> view;
    // Which acts only look at the record, or at what is made of it (a cut of it): told when the record is played, as
    // the acts they were, and not asked again; the `undo` of one too. What one left written is put into the record, as a
    // write of its own, before the first later step that reaches for it: changes it, or names it.
    std::function<bool(const Act& act)> looking;
};

// Follows a book of acts and writes the record as they end. It holds nothing back and animates nothing. One that ends
// with no step written takes its file away again; a process that falls over leaves the header alone, which reads as a
// record of no steps.
class Recorder {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Recorder>, std::string> start(std::shared_ptr<Acts> acts, RecordOptions options);
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    [[nodiscard]] const std::filesystem::path& file() const noexcept;
    // The files looked at now: what no act changed is recorded as a write (a host calls it when its watch says so).
    void look(double now);
    // A window showed the step on record as `fact` — of the place `place` alone ("": of all of it) — from `began` to
    // `ended`, in the record's seconds: a line after the step's. Nothing for a fact the record has no step of.
    void shown(std::uint64_t fact, double began, double ended, std::string_view place = {});
    // Why the record is not whole ("": it is): the first write of it that failed.
    [[nodiscard]] std::string_view failed() const noexcept;

    struct State;

private:
    explicit Recorder(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

// ── played again ──
// The record is taken step by step: the copy's files put as they were when the work began, then each step — its
// request asked, or what another program wrote put in; an act alone changes nothing —, then the files compared. `replayed` is that loop; a film
// draws between the steps and may skip or go back, and takes them one at a time.

// Texts to put into a copy's files, by path (none: the file taken away).
using FilesPut = std::map<std::string, std::optional<std::string>>;

// What makes a copy whose files are `now` as they were when the work began: those that differ alone. `objects` is the
// record's `objects/`. A list written by hand says nothing of it. Error: the file whose text is not kept.
[[nodiscard]] std::expected<FilesPut, std::string> as_begun(const Requests& record, const std::filesystem::path& objects, const std::map<std::string, std::string>& now);
// Of a step by others: the texts another program wrote, to put. Error: the file whose text is not kept.
[[nodiscard]] std::expected<FilesPut, std::string> written_by_others(const Requested& step, const std::filesystem::path& objects);

struct Differs {
    std::size_t step = 0;  // of `requests`, from 0
    std::string file;      // "": the step itself failed
    std::string why;
};
// After step `step`, with the copy's files `now`: the first file that is not as it was then. None: all are.
[[nodiscard]] std::optional<Differs> differs(const Requests& record, std::size_t step, const std::map<std::string, std::string>& now);

// The copy a record is played on.
struct Replayer {
    std::function<std::expected<void, std::string>(const FilesPut& files)> put;
    std::function<std::map<std::string, std::string>()>                    texts;
    // A request asked, ended when this returns. Error: it was not done.
    std::function<std::expected<void, std::string>(const Requested& step)> ask;
};
// The whole record played: the start, each step, the files compared after each.
[[nodiscard]] std::expected<void, Differs> replayed(const Requests& record, const std::filesystem::path& objects, const Replayer& copy);

}  // namespace meng::agent
