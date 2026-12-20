// The book of claims (meng.agent:claims; D-160).
module meng.agent;

import std;

namespace meng::agent {

bool within(std::string_view inner, std::string_view outer) noexcept {
    return inner == outer || (inner.size() > outer.size() && inner.starts_with(outer) && inner[outer.size()] == '/');
}

namespace {

// Two claims meet: the same part (itself, or the same property), or one's subtree holding the other's part.
bool meet(const Claim& one, const ClaimRequest& other) {
    if (one.part == other.part) return one.property.empty() || other.property.empty() || one.property == other.property || one.subtree || other.subtree;
    return (one.subtree && within(other.part, one.part)) || (other.subtree && within(one.part, other.part));
}

}  // namespace

std::expected<Claim, Claim> Claims::claim(const ClaimRequest& request, std::string_view actor, double now) {
    std::erase_if(held_, [&](const Claim& held) { return held.until <= now; });
    std::erase_if(waiting_, [&](const Claim& waiter) { return waiter.until <= now; });
    const double seconds = std::clamp(request.seconds, 1.0, 600.0);
    const auto wait = [&](const Claim& in_the_way) {
        const auto same = std::ranges::find_if(waiting_, [&](const Claim& waiter) { return waiter.actor == actor && waiter.part == request.part && waiter.property == request.property; });
        if (same != waiting_.end()) same->until = now + seconds;
        else
            waiting_.push_back({.part = request.part, .property = request.property, .subtree = request.subtree, .actor = std::string(actor), .intent = "waiting", .since = now,
                                .until = now + seconds, .first = now});
        return std::unexpected(in_the_way);
    };
    for (const Claim& held : held_)
        if (held.actor != actor && meet(held, request)) return wait(held);
    for (auto held = held_.begin(); held != held_.end(); ++held)
        if (held->actor == actor && held->part == request.part && held->property == request.property && held->subtree == request.subtree) {
            // Renewed — unless another has waited and it has been held long enough: then it is let go, the waiter named.
            const auto waiter = std::ranges::find_if(waiting_, [&](const Claim& one) {
                return one.actor != actor && meet(*held, ClaimRequest{.part = one.part, .property = one.property, .subtree = one.subtree, .intent = {}, .seconds = 1});
            });
            if (waiter != waiting_.end() && now - held->first >= renew_limit) {
                const Claim named = *waiter;
                held_.erase(held);
                return std::unexpected(named);
            }
            held->until = now + seconds;
            if (!request.intent.empty()) held->intent = request.intent;
            return *held;
        }
    std::erase_if(waiting_, [&](const Claim& waiter) { return waiter.actor == actor && waiter.part == request.part && waiter.property == request.property; });
    held_.push_back({.part = request.part, .property = request.property, .subtree = request.subtree, .actor = std::string(actor), .intent = request.intent,
                     .since = now, .until = now + seconds, .first = now});
    return held_.back();
}

std::vector<Claim> Claims::waiting(double now) const {
    std::vector<Claim> out;
    for (const Claim& waiter : waiting_)
        if (waiter.until > now) out.push_back(waiter);
    return out;
}

bool Claims::release(std::string_view part, std::string_view property, std::string_view actor, bool anyones) {
    return std::erase_if(held_, [&](const Claim& held) { return held.part == part && held.property == property && (anyones || held.actor == actor); }) != 0;
}

std::vector<Claim> Claims::held(double now) const {
    std::vector<Claim> out;
    for (const Claim& held : held_)
        if (held.until > now) out.push_back(held);
    return out;
}

std::optional<Claim> Claims::over(std::string_view part, std::string_view actor, double now) const {
    for (const Claim& held : held_)
        if (held.until > now && held.actor != actor && (held.part == part || (held.subtree && within(part, held.part)))) return held;
    return std::nullopt;
}

}  // namespace meng::agent
