// meng.agent:approvals — requests that ask a person first, waiting for an answer without blocking the one who asked
// (the design 2026-12-20 §13.4; the plan's S6). A request decided `ask` is queued with its basis and the agent is
// answered at once: `needs-answer`, the approval's number, and how to look again; it goes on with other work. The
// person answers from their own session — yes or no, for this once, for the session or from now on — and the agent
// sends the request again with `"approval": N`. A yes for the session or from now on lets the same agent's requests
// of that operation run unasked until `stop`. Nobody but a person answers (an agent's answer is refused, S-10).
//
//   → {"op":"poster.publish"}                    ← error needs-answer, data {"pending":3}
//   → {"op":"approvals"}                         ← {"approvals":[{"approval":3,"operation":"poster.publish","state":"waiting",…}]}
//   (the person) {"op":"approve","approval":3,"answer":"yes","scope":"once"}
//   → {"op":"poster.publish","approval":3}       ← done
export module meng.agent:approvals;

import std;
import openas;

export namespace meng::agent {

struct Approval {
    std::uint64_t id = 0;
    std::string subject, operation;
    std::string request;  // as it came: one JSON object
    openas::Actor actor{openas::Kind::agent, {}, {}};
    openas::Effect effect = openas::Effect::read;
    std::string basis;    // why it asked (Access::decide_with_basis)
    enum class State : std::uint8_t { waiting, granted, refused, used } state = State::waiting;
    std::string scope;    // once, session, always (when answered yes)
    std::string by;       // who answered
};
[[nodiscard]] std::string_view state_name(Approval::State state) noexcept;
[[nodiscard]] std::string json_of(const Approval& approval);

class Approvals {
public:
    // Queued, waiting: its number.
    std::uint64_t ask(Approval approval);
    // Those of an actor (by short form; "" all), the waiting ones alone when asked.
    [[nodiscard]] std::vector<Approval> list(std::string_view actor = {}, bool waiting = false) const;
    // A person's answer. Error: no such approval, or it is answered already.
    std::expected<Approval, std::string> answer(std::uint64_t id, bool yes, std::string_view scope, std::string_view by);
    // Whether a request may run unasked: sent again with a granted approval of its own (same actor and operation;
    // one granted once is used up), or covered by a standing yes for its actor and operation.
    [[nodiscard]] bool admits(std::optional<std::uint64_t> id, std::string_view actor, std::string_view operation);
    // Every standing yes taken back and every waiting request refused (`stop`).
    void stop(std::string_view by);

private:
    std::uint64_t last_ = 0;
    std::deque<Approval> kept_;
    std::set<std::pair<std::string, std::string>> standing_;  // (actor, operation)
};

}  // namespace meng::agent
