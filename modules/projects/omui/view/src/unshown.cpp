module omui.view;

import std;
import :unshown;

namespace omui {
namespace {

// `inner` is `outer` or in it.
[[nodiscard]] bool within(std::string_view inner, std::string_view outer) {
    return inner == outer ||
           (inner.size() > outer.size() && inner.starts_with(outer) && inner[outer.size()] == '/');
}

[[nodiscard]] bool placing(ChangeKind kind) {
    return kind == ChangeKind::added || kind == ChangeKind::removed || kind == ChangeKind::moved;
}

}  // namespace

double seen_length(double size) noexcept {
    return std::clamp(0.5 + 0.7 * size, 0.5, 1.2);
}

Unshown::Participant& Unshown::participant(const std::string& name) {
    const auto found = std::ranges::find(participants_, name, &Participant::name);
    if (found != participants_.end())
        return *found;
    return participants_.emplace_back(Participant{.name = name});
}

double Unshown::expected_gap(const std::string& name) const {
    const auto found = std::ranges::find(participants_, name, &Participant::name);
    if (found == participants_.end() || found->gaps.empty())
        return policy.first_gap;
    std::vector<double> gaps(found->gaps.begin(), found->gaps.end());
    std::ranges::nth_element(gaps, gaps.begin() + static_cast<std::ptrdiff_t>(gaps.size() / 2));
    return gaps[gaps.size() / 2];
}

template <class Which>
void Unshown::fold(Which&& which, double length, std::size_t folded) {
    ShowNow now{.length = length, .folded = folded};
    std::erase_if(waiting_, [&](const Entry& entry) {
        if (!which(entry))
            return false;
        now.places.push_back(entry.change.place);
        return true;
    });
    if (!now.places.empty())
        starting_.push_back(std::move(now));
}

void Unshown::changed(PlaceChange change, double now) {
    Participant& by = participant(change.who);
    if (change.change != by.change) {
        if (by.change != 0) {
            settle();  // a change before the last is over with
            const double gap = now - by.at;
            by.gaps.push_back(gap);
            if (by.gaps.size() > 5)
                by.gaps.pop_front();
            // What of the one before is unshown: one transition, and no later than `behind` where
            // changes come one after another.
            double oldest = now;
            for (const Entry& entry : waiting_)
                if (entry.change.who == by.name)
                    oldest = std::min(oldest, entry.made);
            by.fold = gap < policy.behind ? std::clamp(policy.behind - (now - oldest),
                                                       policy.pressed, policy.folded)
                                          : policy.folded;
        }
        by.change = change.change;
        by.at = now;
    }
    const std::string who = change.who;
    if (const auto found = std::ranges::find(waiting_, change.place,
                                             [](const Entry& entry) -> const std::string& {
                                                 return entry.change.place;
                                             });
        found != waiting_.end()) {
        // A place added and not shown yet is still to be added.
        if (found->change.kind == ChangeKind::added && change.kind != ChangeKind::removed)
            change.kind = ChangeKind::added;
        found->change = std::move(change);
    } else {
        waiting_.push_back({.change = std::move(change), .made = now, .start = now});
    }
    plan(who, now);
}

void Unshown::settle() {
    for (Participant& by : participants_) {
        if (!by.fold)
            continue;
        const auto before = [&](const Entry& entry) {
            return entry.change.who == by.name && entry.change.change != by.change;
        };
        const auto count = static_cast<std::size_t>(std::ranges::count_if(waiting_, before));
        fold(before, *by.fold, count);
        by.fold.reset();
    }
}

void Unshown::plan(const std::string& who, double now) {
    std::vector<Entry*> theirs;
    const std::uint64_t latest = participant(who).change;
    for (Entry& entry : waiting_)
        if (entry.change.who == who && entry.change.change == latest)
            theirs.push_back(&entry);
    if (theirs.empty())
        return;
    // Containers first, then what they hold; placing before looks.
    std::ranges::stable_sort(theirs, {}, [](const Entry* entry) {
        return std::pair{std::ranges::count(entry->change.place, '/'), entry->change.kind};
    });
    const double expected = expected_gap(who);
    // One after another: all of them shown within `behind` of being made.
    const double budget =
        expected < policy.behind ? std::max(0.0, policy.behind - 1.2) : policy.used * expected;
    const std::size_t count = theirs.size();
    const auto beats =
        std::clamp<std::size_t>(static_cast<std::size_t>(budget / policy.beat_least), 1, count);
    const double beat =
        std::clamp(budget / static_cast<double>(beats), policy.beat_least, policy.beat_most);
    const double from = participant(who).at;
    for (std::size_t i = 0; i < count; ++i)
        theirs[i]->start = std::max(now, from + beat * static_cast<double>(i * beats / count));
}

void Unshown::needed(std::string_view place, Need how, double now) {
    (void)now;
    settle();
    const auto wanted = [&](const Entry& entry) {
        return within(entry.change.place, place) ||
               (placing(entry.change.kind) && within(place, entry.change.place));
    };
    double length = 0;
    for (const Entry& entry : waiting_)
        if (wanted(entry))
            length = std::max(length, seen_length(entry.change.size));
    if (length == 0)
        return;
    fold(wanted, how == Need::pressed ? policy.pressed : length, 0);
}

void Unshown::newest(double now) {
    (void)now;
    for (Participant& by : participants_)
        by.fold.reset();
    const std::size_t count = waiting_.size();
    fold([](const Entry&) { return true; }, policy.catch_up, count);
}

void Unshown::drop(std::string_view place) {
    std::erase_if(waiting_, [&](const Entry& entry) { return within(entry.change.place, place); });
}

std::vector<ShowNow> Unshown::tick(double now) {
    settle();
    std::vector<ShowNow> out = std::exchange(starting_, {});
    // One start for each participant's beat that is due.
    std::vector<std::pair<std::string, std::size_t>> groups;  // who → its ShowNow
    std::erase_if(waiting_, [&](const Entry& entry) {
        if (entry.start > now + 1e-9)
            return false;
        auto found = std::ranges::find(groups, entry.change.who,
                                       &std::pair<std::string, std::size_t>::first);
        if (found == groups.end()) {
            groups.emplace_back(entry.change.who, out.size());
            out.push_back({});
            found = std::prev(groups.end());
        }
        ShowNow& show = out[found->second];
        show.places.push_back(entry.change.place);
        show.length = std::max(show.length, seen_length(entry.change.size));
        return true;
    });
    return out;
}

bool Unshown::waits(std::string_view place) const noexcept {
    return std::ranges::any_of(waiting_,
                               [&](const Entry& entry) { return entry.change.place == place; });
}

std::optional<double> Unshown::since() const noexcept {
    std::optional<double> oldest;
    for (const Entry& entry : waiting_)
        oldest = oldest ? std::min(*oldest, entry.made) : entry.made;
    return oldest;
}

}  // namespace omui
