// The book of claims (meng.agent:claims; D-160).
module meng.agent;

import std;

namespace meng::agent {

bool within(std::string_view inner, std::string_view outer) noexcept {
    return inner == outer || (inner.size() > outer.size() && inner.starts_with(outer) && inner[outer.size()] == '/');
}

namespace {

// Two stretches share a point: a moment (start = end) inside the other or on its start; two stretches overlapping.
bool shared(double start, double end, double other_start, double other_end) noexcept {
    if (start == end && other_start == other_end) return start == other_start;
    if (start == end) return start >= other_start && start < other_end;
    if (other_start == other_end) return other_start >= start && other_start < end;
    return start < other_end && other_start < end;
}

// Two claims meet: the same part (itself, or the same property), or one's subtree holding the other's part — where
// their reaches overlap.
bool meet(const Claim& one, const ClaimRequest& other) {
    if (one.kind == ClaimKind::work || other.kind == ClaimKind::work) return false;
    const bool against_review = one.kind == ClaimKind::review && other.kind == ClaimKind::edit;
    if (one.kind != other.kind && !against_review) return false;
    if (one.kind == ClaimKind::seat) return one.part == other.part;  // a seat is the whole part
    if (!overlap(one.reach, other.reach)) return false;
    if (one.part == other.part) return one.property.empty() || other.property.empty() || one.property == other.property || one.subtree || other.subtree;
    return (one.subtree && within(other.part, one.part)) || (other.subtree && within(one.part, other.part));
}

std::string numbers(std::span<const double> values) {
    std::string out = "[";
    for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{}", index ? "," : "", values[index]);
    return out + "]";
}

}  // namespace

bool overlap(const Reach& one, const Reach& other) noexcept {
    if (one.span && other.span && !shared((*one.span)[0], (*one.span)[1], (*other.span)[0], (*other.span)[1])) return false;
    if (one.region && other.region) {
        const auto& [x, y, width, height] = *one.region;
        const auto& [other_x, other_y, other_width, other_height] = *other.region;
        if (!shared(x, x + width, other_x, other_x + other_width) || !shared(y, y + height, other_y, other_y + other_height)) return false;
    }
    return true;
}

std::expected<Reach, std::string> read_reach(std::optional<std::vector<double>> span, std::optional<std::vector<double>> region) {
    Reach out;
    const auto finite = [](const std::vector<double>& values) { return std::ranges::all_of(values, [](double value) { return std::isfinite(value); }); };
    if (span) {
        if (span->size() != 2 || !finite(*span) || (*span)[1] < (*span)[0])
            return std::unexpected(std::string("a span is [start, end] in seconds, its end not before its start"));
        out.span = std::array{(*span)[0], (*span)[1]};
    }
    if (region) {
        if (region->size() != 4 || !finite(*region) || (*region)[2] < 0 || (*region)[3] < 0)
            return std::unexpected(std::string("a region is [x, y, width, height], its size not negative"));
        out.region = std::array{(*region)[0], (*region)[1], (*region)[2], (*region)[3]};
    }
    return out;
}

std::string reach_members(const Reach& reach) {
    std::string out;
    if (reach.span) out += std::format(",\"span\":{}", numbers(*reach.span));
    if (reach.region) out += std::format(",\"region\":{}", numbers(*reach.region));
    return out;
}

std::expected<Claim, Claim> Claims::claim(const ClaimRequest& request, std::string_view actor, double now) {
    std::erase_if(held_, [&](const Claim& held) {
        if (held.until > now) return false;
        if (held.kind == ClaimKind::seat) ended_.push_back(held);
        return true;
    });
    std::erase_if(waiting_, [&](const Claim& waiter) { return waiter.until <= now; });
    const double seconds = std::clamp(request.seconds, 1.0, 600.0);
    const auto wait = [&](const Claim& in_the_way) {
        const auto same = std::ranges::find_if(waiting_, [&](const Claim& waiter) {
            return waiter.actor == actor && waiter.part == request.part && waiter.property == request.property && waiter.reach == request.reach;
        });
        if (same != waiting_.end()) same->until = now + seconds;
        else
            waiting_.push_back({.part = request.part, .property = request.property, .subtree = request.subtree, .actor = std::string(actor), .intent = "waiting", .since = now,
                                .until = now + seconds, .first = now, .reach = request.reach, .kind = request.kind});
        return std::unexpected(in_the_way);
    };
    for (const Claim& held : held_)
        if (held.actor != actor && meet(held, request) && !(held.kind == ClaimKind::review && participant_of(held.actor) == participant_of(actor))) return wait(held);
    for (auto held = held_.begin(); held != held_.end(); ++held)
        if (held->actor == actor && held->kind == request.kind && held->part == request.part && held->property == request.property && held->subtree == request.subtree &&
            held->reach == request.reach) {
            // Renewed — unless another has waited and it has been held long enough: then it is let go, the waiter named.
            const auto waiter = std::ranges::find_if(waiting_, [&](const Claim& one) {
                return one.actor != actor && meet(*held, ClaimRequest{.part = one.part, .property = one.property, .subtree = one.subtree, .intent = {}, .seconds = 1,
                                                                      .reach = one.reach, .kind = one.kind});
            });
            if (waiter != waiting_.end() && held->kind == ClaimKind::edit && now - held->first >= renew_limit) {
                const Claim named = *waiter;
                held_.erase(held);
                return std::unexpected(named);
            }
            held->until = now + seconds;
            if (!request.intent.empty()) held->intent = request.intent;
            return *held;
        }
    std::erase_if(waiting_, [&](const Claim& waiter) {
        return waiter.actor == actor && waiter.part == request.part && waiter.property == request.property && waiter.reach == request.reach;
    });
    held_.push_back({.part = request.part, .property = request.property, .subtree = request.subtree, .actor = std::string(actor), .intent = request.intent,
                     .since = now, .until = now + seconds, .first = now, .reach = request.reach, .kind = request.kind});
    return held_.back();
}

std::vector<Claim> Claims::waiting(double now) const {
    std::vector<Claim> out;
    for (const Claim& waiter : waiting_)
        if (waiter.until > now) out.push_back(waiter);
    return out;
}

bool Claims::release(std::string_view part, std::string_view property, std::string_view actor, bool anyones) {
    return std::erase_if(held_, [&](const Claim& held) {
               return held.kind == ClaimKind::edit && held.part == part && held.property == property && (anyones || held.actor == actor);
           }) != 0;
}

bool Claims::leave(std::string_view part, std::string_view actor, bool anyones) {
    return std::erase_if(held_, [&](const Claim& held) { return held.kind == ClaimKind::seat && held.part == part && (anyones || held.actor == actor); }) != 0;
}

void Claims::passed(double seconds) noexcept {
    for (std::vector<Claim>* const claims : {&held_, &waiting_})
        for (Claim& one : *claims) one.since -= seconds, one.until -= seconds, one.first -= seconds;
}

std::vector<Claim> Claims::held(double now) const {
    std::vector<Claim> out;
    for (const Claim& held : held_)
        if (held.until > now) out.push_back(held);
    return out;
}

std::optional<Claim> Claims::over(std::string_view part, std::string_view actor, double now, const Reach& reach) const {
    for (const Claim& held : held_)
        if (held.until > now && held.kind != ClaimKind::seat && held.kind != ClaimKind::work && held.actor != actor &&
            (held.part == part || (held.subtree && within(part, held.part))) &&
            overlap(held.reach, reach) && !(held.kind == ClaimKind::review && participant_of(held.actor) == participant_of(actor)))
            return held;
    return std::nullopt;
}

void Claims::hold_reviews(std::vector<Claim> holds) {
    std::erase_if(held_, [](const Claim& held) { return held.kind == ClaimKind::review; });
    // Longer than any session: said again when the marks change.
    constexpr double until_said = 1e12;
    for (Claim& hold : holds) {
        hold.kind = ClaimKind::review, hold.until = until_said;
        held_.push_back(std::move(hold));
    }
}

std::optional<Claim> Claims::reviewed(std::string_view part, std::string_view actor) const {
    const std::string asker = participant_of(actor);
    for (const Claim& held : held_)
        if (held.kind == ClaimKind::review && participant_of(held.actor) != asker && (held.part == part || (held.subtree && within(part, held.part)))) return held;
    return std::nullopt;
}

std::optional<Claim> Claims::seated(std::string_view part, double now) const {
    for (const Claim& held : held_)
        if (held.until > now && held.kind == ClaimKind::seat && held.part == part) return held;
    return std::nullopt;
}

std::vector<Claim> Claims::ended_seats(double now) {
    std::erase_if(held_, [&](const Claim& held) {
        if (held.until > now || held.kind != ClaimKind::seat) return false;
        ended_.push_back(held);
        return true;
    });
    return std::exchange(ended_, {});
}

std::vector<Claim> Claims::seats_of(std::string_view actor, double now) const {
    std::vector<Claim> out;
    for (const Claim& held : held_)
        if (held.until > now && held.kind == ClaimKind::seat && held.actor == actor) out.push_back(held);
    return out;
}

}  // namespace meng::agent
