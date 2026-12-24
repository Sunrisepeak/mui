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
std::vector<bool> Unshown::taken(Which&& which) const {
    std::vector<bool> out(waiting_.size());
    std::vector<std::uint32_t> groups;
    for (std::size_t i = 0; i < waiting_.size(); ++i)
        if (which(waiting_[i])) {
            out[i] = true;
            if (waiting_[i].group != 0)
                groups.push_back(waiting_[i].group);
        }
    for (std::size_t i = 0; i < waiting_.size(); ++i)
        if (waiting_[i].group != 0 && std::ranges::find(groups, waiting_[i].group) != groups.end())
            out[i] = true;
    return out;
}

template <class Which>
void Unshown::fold(Which&& which, double length, std::size_t folded) {
    ShowNow now{.length = length, .folded = folded};
    const std::vector<bool> takes = taken(std::forward<Which>(which));
    std::vector<Entry> left;
    for (std::size_t i = 0; i < waiting_.size(); ++i)
        if (takes[i])
            now.places.push_back(std::move(waiting_[i].change.place));
        else
            left.push_back(std::move(waiting_[i]));
    waiting_ = std::move(left);
    if (!now.places.empty())
        starting_.push_back(std::move(now));
}

void Unshown::together(std::span<const std::string> places) {
    const auto named = [&](const Entry& entry) {
        return std::ranges::find(places, entry.change.place) != places.end();
    };
    std::vector<std::uint32_t> merged;
    for (const Entry& entry : waiting_)
        if (entry.group != 0 && named(entry))
            merged.push_back(entry.group);
    const std::uint32_t group = ++groups_;
    for (Entry& entry : waiting_)
        if (named(entry) || (entry.group != 0 && std::ranges::find(merged, entry.group) != merged.end()))
            entry.group = group;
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
    // A batch's steps in their order; in one, containers first, then what they hold; placing
    // before looks.
    std::ranges::stable_sort(theirs, {}, [](const Entry* entry) {
        return std::tuple{entry->change.step, std::ranges::count(entry->change.place, '/'),
                          entry->change.kind};
    });
    const double expected = expected_gap(who);
    // One after another: all of them shown within `behind` of being made.
    const double budget =
        expected < policy.behind ? std::max(0.0, policy.behind - 1.2) : policy.used * expected;
    // What a beat does not split: a step of a batch, else a place.
    const bool steps = theirs.front()->change.step != theirs.back()->change.step;
    std::vector<std::size_t> unit(theirs.size());
    for (std::size_t i = 1; i < theirs.size(); ++i)
        unit[i] =
            unit[i - 1] + (!steps || theirs[i]->change.step != theirs[i - 1]->change.step ? 1 : 0);
    const std::size_t count = unit.back() + 1;
    const auto beats =
        std::clamp<std::size_t>(static_cast<std::size_t>(budget / policy.beat_least), 1, count);
    const double beat =
        std::clamp(budget / static_cast<double>(beats), policy.beat_least, policy.beat_most);
    const double from = participant(who).at;
    for (std::size_t i = 0; i < theirs.size(); ++i)
        theirs[i]->start =
            std::max(now, from + beat * static_cast<double>(unit[i] * beats / count));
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
    // One start for each participant's beat that is due, what is with its places along.
    const std::vector<bool> due =
        taken([&](const Entry& entry) { return entry.start <= now + 1e-9; });
    std::vector<std::pair<std::string, std::size_t>> starts;  // who → its ShowNow
    std::vector<Entry> left;
    for (std::size_t i = 0; i < waiting_.size(); ++i) {
        Entry& entry = waiting_[i];
        if (!due[i]) {
            left.push_back(std::move(entry));
            continue;
        }
        auto found = std::ranges::find(starts, entry.change.who,
                                       &std::pair<std::string, std::size_t>::first);
        if (found == starts.end()) {
            starts.emplace_back(entry.change.who, out.size());
            out.push_back({});
            found = std::prev(starts.end());
        }
        ShowNow& show = out[found->second];
        show.places.push_back(std::move(entry.change.place));
        show.length = std::max(show.length, seen_length(entry.change.size));
    }
    waiting_ = std::move(left);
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
