// meng.agent:pace — seats, a world's pace and its inputs by step (see pace.cppm).
module meng.agent;

import std;

namespace meng::agent {

std::string_view name_of(Pace pace) noexcept {
    switch (pace) {
        case Pace::live: return "live";
        case Pace::lockstep: return "lockstep";
        case Pace::turns: return "turns";
    }
    return "live";
}

std::optional<Pace> pace_named(std::string_view name) noexcept {
    for (const Pace pace : {Pace::live, Pace::lockstep, Pace::turns})
        if (name_of(pace) == name) return pace;
    return std::nullopt;
}

bool may_sit(const SeatInfo& seat, std::string_view actor) noexcept {
    const std::string_view who = actor.substr(0, actor.find(';'));  // "agent:a" of "agent:a;via=session:1"
    for (const std::string& pattern : seat.who) {
        if (pattern == "*" || pattern == who || pattern == actor) return true;
        if (pattern.ends_with(":*") && who.starts_with(std::string_view(pattern).substr(0, pattern.size() - 1))) return true;
    }
    return false;
}

void Gate::sat(std::string_view seat) {
    if (std::ranges::find(occupied_, seat) == occupied_.end()) occupied_.emplace_back(seat);
}

void Gate::stood(std::string_view seat) {
    std::erase(occupied_, seat);
    std::erase(acted_, seat);
}

std::expected<std::uint64_t, std::string> Gate::act(std::string_view seat, std::uint64_t asked, std::uint64_t next) {
    if (std::ranges::find(occupied_, seat) == occupied_.end()) return std::unexpected(std::format("`{}` is not sat in: `sit` first", seat));
    if (pace_ == Pace::live) return std::max(asked, next);
    if (pace_ == Pace::turns) {
        const auto whose = turn(next);
        if (whose && *whose != seat) return std::unexpected(std::format("it is `{}`'s turn at step {}", std::string_view(*whose), next));
    }
    if (std::ranges::find(acted_, seat) == acted_.end()) acted_.emplace_back(seat);
    return next;
}

bool Gate::ready(std::uint64_t next) const {
    if (pace_ == Pace::live || occupied_.empty()) return true;
    if (pace_ == Pace::turns) {
        const auto whose = turn(next);
        return !whose || std::ranges::find(acted_, *whose) != acted_.end();
    }
    return std::ranges::all_of(occupied_, [&](const std::string& seat) { return std::ranges::find(acted_, seat) != acted_.end(); });
}

std::optional<std::string> Gate::turn(std::uint64_t next) const {
    if (occupied_.empty()) return std::nullopt;
    return occupied_[static_cast<std::size_t>(next % occupied_.size())];
}

void Gate::stepped(std::uint64_t) { acted_.clear(); }

void Inputs::record(Input input) {
    const auto after = std::ranges::upper_bound(inputs_, input.step, std::less{}, &Input::step);
    inputs_.insert(after, std::move(input));
}

std::vector<Input> Inputs::at(std::uint64_t step) const {
    const auto [first, last] = std::ranges::equal_range(inputs_, step, std::less{}, &Input::step);
    return {first, last};
}

void Inputs::cut_after(std::uint64_t step) {
    std::erase_if(inputs_, [&](const Input& input) { return input.step > step; });
}

}  // namespace meng::agent
