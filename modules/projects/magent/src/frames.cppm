// meng.agent:frames — the operations every subject whose world steps in frames answers alike (closing design §19,
// R3): `<x>.step` and `<x>.seek`, the `steps` a request asks, and where the world stands.
export module meng.agent:frames;

import std;
import openas;
import :envelope;

export namespace meng::agent {

// A request's `steps`: 1 … most, 1 when it says none.
[[nodiscard]] std::expected<std::int64_t, std::string> steps_asked(const Request& request, std::int64_t most);

// `{"frame":F,<state>,"earliest":E,"latest":L<after>}`: where a stepped world stands, `state` and `after` the
// subject's own members.
[[nodiscard]] std::string frames_status(std::int64_t frame, std::int64_t earliest, std::int64_t latest, std::string_view state, std::string_view after = {});

// `<x>.step`: the frames asked, played one by one by `step()` (nothing, or what it says of one it could not play),
// then `status()`.
template <class Step, class Status>
void answer_steps(const Request& request, Answer& answer, std::int64_t most, const Step& step, const Status& status) {
    const auto steps = steps_asked(request, most);
    if (!steps) return answer.fail(openas::error_code::invalid_argument, steps.error());
    for (std::int64_t played = 0; played < *steps; ++played) {
        if constexpr (std::is_void_v<decltype(step())>) step();
        else if (const auto stepped = step(); !stepped) return answer.fail(openas::error_code::failed, stepped.error());
    }
    answer.data(status());
}

// A frame outside the history kept, refused; `way_out`: with the request that reaches its start.
void refuse_seek(const Request& request, Answer& answer, std::int64_t frame, std::int64_t earliest, std::int64_t latest, bool way_out);

// `<x>.seek` over `history` (mlibs.simulation's Timeline or Rewind: seek, earliest, latest, branch): to `frame`,
// what came after it forgotten, then `status()`. `way_out`: outside the history kept, say the request that reaches
// its start. False: it did not go (said).
template <class History, class Status>
[[nodiscard]] bool answer_seek(const Request& request, Answer& answer, History& history, const Status& status, bool way_out = false) {
    const auto frame = request["frame"].integer();
    if (!frame) {
        answer.fail(openas::error_code::invalid_argument, "`frame`: the frame to return to");
        return false;
    }
    if (!history.seek(*frame)) {
        refuse_seek(request, answer, *frame, history.earliest(), history.latest(), way_out);
        return false;
    }
    if constexpr (requires { history.branch(); }) history.branch();
    answer.data(status());
    return true;
}

}  // namespace meng::agent
