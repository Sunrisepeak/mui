// meng.agent:envelope — a request and its answer as records (openas §6).
//
// A request is one JSON object a line: `op` names what is asked, `re` (any
// JSON value) is echoed in every record of its answer, `answer` is what a
// person answered when the operation was asked for before. An answer is
// records, one a line — `data`, `notice`, `error` — and last a `result` with
// the exit code. A subject writes what its data means; the framing is here,
// the same for every subject.
//
// An error says what is wrong and carries the ways out of it (D-186): `next`,
// an array of {"why": …, "request": {…}} — each request one that can be sent
// as it is. A subject that knows the way out gives it; one that gives none
// still answers with the session's (the operation described, an example of it).
// An error that is a domain's (mlibs.error) also says its code's way out in
// words: `way`, what to correct or ask next (RC2.19).
// A result that is a success carries what to send next, when its catalog says so:
// `next`, the same field in the same form (after a change, the reading that shows what it did).
export module meng.agent:envelope;

import std;
import openas;
import mlibs.json;
import mlibs.error;
import :endpoint;

export namespace meng::agent {

// A JSON string literal.
[[nodiscard]] std::string json_text(std::string_view text);
// One way out of an error: why it helps, and a request (a JSON object) to send as it is.
[[nodiscard]] std::string way_out(std::string_view why, std::string_view request);

class Answer;

// Who sends a request on an asker's behalf, and how far: a plugin, answering somebody's request, asks another. What
// is asked so is the asker's — their access, level, role, claims and approvals — and never above `most`, what the one
// acting declared; on record both are named (AGENTS §2.5: delegation does not widen).
struct Acting {
    std::string    by;  // as openas writes an actor (`program:<plugin>`); empty: the asker itself
    openas::Effect most = openas::Effect::read;
};

struct Request {
    std::string op;
    std::string re;      // its `re` as JSON text; empty: it gave none
    std::string answer;  // a person's answer to the question this operation asks ("yes"); empty: none
    // Who asks, as the session answers it: the line's `actor` where it may name one, else the session's own (CONTRACT, "Who asks").
    // A subject records it with what it changes.
    openas::Actor actor{openas::Kind::agent, {}, {}};
    // Who sends it for `actor`, where that is not `actor`'s own hand: the connection that asks in its name, or the one
    // acting for it (`Acting::by`); empty: `actor` itself.
    std::string through;
    // They joined from elsewhere (SessionOptions::joined).
    bool joined = false;
    // The approval that let it run, where it was asked about first (0: none was asked).
    std::uint64_t approved = 0;
    // Whether the person whose program this is asks it, by their own hand (their connection, or one of a person's that
    // names them): what is theirs to decide is taken from this, or from an approval — never from what asks in their name,
    // nor from a person who joined from elsewhere.
    [[nodiscard]] bool persons_own() const noexcept { return !joined && actor.kind == openas::Kind::person && (through.empty() || through.starts_with("person:")); }
    std::shared_ptr<const mlibs::json::Document> document;
    // For an operation whose effect is what it runs (`delegated`: a node's action, a verb): whether it may run an
    // effect, decided as an operation's own decision is (the session's access and the agent's own level; one asked
    // about first runs answered yes, or approved). When it may not, the answer has ended as that decision ends one
    // — refused, or waiting for its person's answer (an approval queued where the session keeps them) with the way
    // on — and the subject returns; `what` names what would have run. A subject that also decides by an access of
    // its own asks this first: the stricter of the two wins. Empty: no access decides in the session.
    std::function<bool(openas::Effect effect, std::string_view what, Answer& answer)> may_run;
    // A session that asks for this request's asker, on behalf of whom `as` names (nested further, the narrower bound
    // holds). What it changes is this operation's: published with its own changes, one batch, taken back by one undo.
    // Used while the operation is under way. Empty: no session answers this request.
    std::function<std::shared_ptr<Session>(const Acting& as)> delegate;
    // The request's own members, to read its arguments (an absent one is a node that is false).
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return document->root()[key]; }
};

// The request a line holds, or why it is none.
[[nodiscard]] std::expected<Request, std::string> parse_request(std::string_view line);

// The three finite numbers of `[x, y, z]`; none when it is not said.
[[nodiscard]] std::expected<std::optional<std::array<double, 3>>, std::string> triple_of(const mlibs::json::Node& node, std::string_view name);
// `[x, y, z]` in the asker's vector type (three `float`s); none when it is not said.
template <class Vec>
[[nodiscard]] std::expected<std::optional<Vec>, std::string> vector_of(const mlibs::json::Node& node, std::string_view name) {
    const auto values = triple_of(node, name);
    if (!values) return std::unexpected(values.error());
    if (!*values) return std::nullopt;
    const std::array<double, 3>& at = **values;
    return Vec{static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])};
}
template <class Vec>
[[nodiscard]] std::expected<std::optional<Vec>, std::string> vector_of(const Request& request, std::string_view name) {
    return vector_of<Vec>(request[name], name);
}
// A vector of `x`, `y` and `z` as an answer writes it: `[x,y,z]`.
[[nodiscard]] std::string vector_json(float x, float y, float z);
template <class Vec>
[[nodiscard]] std::string vector_json(const Vec& value) { return vector_json(value.x, value.y, value.z); }

// A list in an answer held to a request's `budget` (bytes): `head` (up to its `[`), each of `count` items — `item(index)`,
// its JSON — while it fits with what closes the list after it, then how many were left out (`],"more":N}`). (No
// template: GCC 16.1 fails where a partition's template and an importer both make `std::optional<std::int64_t>`.)
[[nodiscard]] std::string listed_within(std::string head, std::size_t count, std::optional<std::int64_t> budget, const std::function<std::string(std::size_t)>& item);

class Answer {
public:
    Answer(Reply reply, std::string re);

    // A `data` record carrying one JSON value (its text).
    void data(std::string_view json);
    void notice(std::string_view text);
    // `next`: the ways out, a JSON array of {"why", "request"} (none given: the session's, see otherwise).
    // `way`: what to do about it, in words (an mlibs.error code's way out).
    void error(std::string_view code, std::string_view text, std::string_view next = {}, std::string_view way = {});
    // The last record; once.
    void result(int exit_code = openas::exit_code::done);
    // An error and the result that ends the answer.
    void fail(std::string_view code, std::string_view text, int exit_code = openas::exit_code::failed, std::string_view next = {});
    // A domain's error, as it is: its kind for the code, its text, its way out; then the result.
    template <mlibs::error::Code C, class Where>
    void fail(const mlibs::error::Error<C, Where>& failure, int exit_code = openas::exit_code::failed, std::string_view next = {}) {
        error(mlibs::error::name(failure.kind()), failure.text(), next, failure.way());
        result(exit_code);
    }
    // The ways out an error of this answer carries when it gives none itself (a JSON array, as `next`).
    void otherwise(std::string next) { otherwise_ = std::move(next); }
    // What to send next when it is done: given with a result that is a success (a JSON array of {why, request},
    // the same `next` an error's ways out are).
    void next(std::string follows) { next_ = std::move(follows); }
    // What its result also carries, asked as it is written: members (`"review":{…}`), "" none.
    void also(std::function<std::string()> more) { also_ = std::move(more); }
    // The fact this request is on record as (meng.agent:facts): given with its result, `"fact":N`. 0: none.
    void fact(std::uint64_t number) { fact_ = number; }
    // Told once, when the answer ends — now, or at the later safe point a subject ends it at: the error's code
    // and text (empty: it was done). How the session puts what was asked on record whoever ends the answer.
    void ended(std::function<void(std::string_view code, std::string_view text)> told) { ended_ = std::move(told); }
    // Told after it, the same way: the session's, for what the request was as a whole (its act, meng.agent:acts),
    // whatever path ends it and whoever put what on record by `ended`.
    void closed(std::function<void(std::string_view code, std::string_view text)> told) { closed_ = std::move(told); }
    [[nodiscard]] bool finished() const noexcept { return finished_; }
    // The error's code once it ended with one ("": done, or not ended yet).
    [[nodiscard]] std::string_view code() const noexcept { return code_; }

    // What the request changed, told by the subject as it changes it: a node by its address ("" the subject itself),
    // a property of it ("" the node whole) and how (set, insert, remove, move), with the value set (JSON). The
    // session publishes them as one batch to the book of changes (meng.agent:changes) once the answer ends done.
    void changed(std::string_view address, std::string_view property = {}, std::string_view kind = "set", std::string_view value = {}, std::string_view before = {});
    // The same of another subject's node, which the request changed with its own (a project's code read by a film):
    // recorded under `subject`, in the same batch.
    void changed_in(std::string_view subject, std::string_view address, std::string_view property = {}, std::string_view kind = "set", std::string_view value = {});
    // The request that takes this answer's whole change back, when the subject knows it: what `undo` sends.
    void undo(std::string_view request);
    // Its result says what it changed and how that is taken back (a request's `"changes":true`): who asks from
    // elsewhere keeps a book of changes of its own.
    void tell_changes() { tells_ = true; }
    struct Noted {
        struct Change {
            std::string address, property, kind, value;
            std::string subject = {};  // "": the one that answers
            std::string before = {};   // its value before, as JSON ("": not told)
        };
        std::vector<Change> changes;
        std::string undo;
    };
    // What was told: shared by the copies of this answer (one ended at a later safe point tells it the same).
    [[nodiscard]] std::shared_ptr<const Noted> noted() const noexcept { return noted_; }

    // A record as a subject that already speaks records gives it: its kind and its members (JSON, without
    // the braces: `"data":{…}`); a `result` ends the answer.
    void record(std::string_view kind, std::string_view members);
    // The answer comes later — a condition waited for, frames to be shown: the subject keeps the copy this
    // returns and ends it then (at its owner's safe point); the session does not end this one.
    [[nodiscard]] Answer later() {
        deferred_ = true;
        return *this;
    }
    [[nodiscard]] bool deferred() const noexcept { return deferred_; }

private:
    Reply       reply_;
    std::string re_;
    std::string otherwise_;
    std::string next_;
    std::string code_, text_;
    std::function<void(std::string_view, std::string_view)> ended_, closed_;
    std::function<std::string()> also_;
    std::uint64_t fact_ = 0;
    std::shared_ptr<Noted> noted_ = std::make_shared<Noted>();
    bool        finished_ = false;
    bool        deferred_ = false;
    bool        tells_ = false;
};

// `data` answered, unless it is over the request's `budget`: then it says the least it answers, with `left_out`
// ("every contact") left out.
void answer_within(Answer& answer, std::optional<std::int64_t> budget, std::string_view data, std::string_view left_out);

}  // namespace meng::agent
