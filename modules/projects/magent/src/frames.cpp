module meng.agent;

import std;

namespace meng::agent {

std::expected<std::int64_t, std::string> steps_asked(const Request& request, std::int64_t most) {
    const std::int64_t steps = request["steps"].integer().value_or(1);
    if (steps < 1 || steps > most) return std::unexpected(std::format("`steps` is 1 … {}", most));
    return steps;
}

std::string frames_status(std::int64_t frame, std::int64_t earliest, std::int64_t latest, std::string_view state, std::string_view after) {
    return std::format("{{\"frame\":{},{},\"earliest\":{},\"latest\":{}{}}}", frame, state, earliest, latest, after);
}

}  // namespace meng::agent
