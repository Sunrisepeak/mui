// meng.agent:changes (changes.cppm).
module meng.agent;

import std;
import openas;

namespace meng::agent {

std::string json_of(const Delta& delta) {
    std::string out = std::format(R"({{"cursor":{},"subject":{},"address":{},"property":{},"kind":{})", delta.cursor, json_text(delta.subject), json_text(delta.address),
                                  json_text(delta.property), json_text(delta.kind));
    if (!delta.value.empty()) out += std::format(",\"value\":{}", delta.value);
    return out + std::format(R"(,"by":{},"fact":{},"batch":{}{},"reviewed":{}}})", json_text(openas::short_form(delta.actor)), delta.fact, delta.batch,
                             delta.undone ? ",\"undone\":true" : "", delta.reviewed || delta.actor.kind == openas::Kind::person);
}

namespace {
// `inner` is `outer` or inside it (claims' `within`); everything is in "".
bool in_place(std::string_view inner, std::string_view outer) noexcept { return outer.empty() || within(inner, outer); }
}  // namespace

void Changes::begin(std::string_view actor) { ++under_way_[std::string(actor)].writes; }
void Changes::end(std::string_view actor) {
    const auto found = under_way_.find(actor);
    if (found == under_way_.end() || --found->second.writes > 0) return;
    // Taken out first: what waited may write itself.
    const auto waiting = std::move(found->second.waiting);
    under_way_.erase(found);
    for (const auto& then : waiting) then();
}
void Changes::when_settled(std::string_view actor, std::function<void()> then) {
    if (const auto found = under_way_.find(actor); found != under_way_.end()) return found->second.waiting.push_back(std::move(then));
    then();
}

std::uint64_t Changes::publish(std::vector<Delta> batch) {
    if (batch.empty()) return 0;
    // A property set twice in one safe point is one change: its last value (and the first's place).
    std::vector<Delta> merged;
    for (Delta& delta : batch) {
        const auto same = std::ranges::find_if(merged, [&](const Delta& kept) {
            return delta.kind == "set" && kept.kind == "set" && kept.subject == delta.subject && kept.address == delta.address && kept.property == delta.property;
        });
        if (same != merged.end()) same->value = std::move(delta.value);
        else merged.push_back(std::move(delta));
    }
    const std::uint64_t number = ++batches_;
    for (Delta& delta : merged) {
        delta.cursor = ++last_;
        delta.batch = number;
        kept_.push_back(delta);
        if (kept_.size() > capacity_) kept_.pop_front();
    }
    tell(merged);
    return number;
}

void Changes::tell(std::span<const Delta> batch) {
    std::erase_if(told_, [](const auto& one) { return one.expired(); });
    // (A copy: one told may let go, or ask to be told.)
    for (const auto& one : std::vector(told_))
        if (const auto told = one.lock()) (*told)(batch);
}
void Changes::held(std::span<const Delta> batch) { tell(batch); }

std::shared_ptr<void> Changes::on_change(Told told) {
    auto held = std::make_shared<Told>(std::move(told));
    told_.push_back(held);
    return held;
}

std::vector<Delta> Changes::read(const Asked& asked) const {
    std::vector<Delta> out;
    for (const Delta& delta : kept_) {
        if (delta.cursor <= asked.since) continue;
        if (!asked.subject.empty() && delta.subject != asked.subject) continue;
        if (!in_place(delta.address, asked.at)) continue;
        out.push_back(delta);
        if (out.size() == asked.limit) break;
    }
    return out;
}

bool Changes::kept_since(std::uint64_t since) const noexcept { return since >= last_ || (!kept_.empty() && kept_.front().cursor <= since + 1); }

std::vector<Delta> Changes::last_of(std::string_view actor) const {
    for (auto delta = kept_.rbegin(); delta != kept_.rend(); ++delta) {
        if (openas::short_form(delta->actor) == actor && !delta->undone && !reverting_.contains(delta->batch)) return of_batch(delta->batch);
    }
    return {};
}

std::vector<Delta> Changes::of_batch(std::uint64_t batch) const {
    std::vector<Delta> out;
    for (const Delta& each : kept_)
        if (each.batch == batch) out.push_back(each);
    return out;
}

std::optional<Delta> Changes::since_by_other(std::uint64_t batch, std::string_view actor) const {
    std::vector<const Delta*> mine;
    for (const Delta& delta : kept_)
        if (delta.batch == batch) mine.push_back(&delta);
    for (const Delta& later : kept_) {
        // What was taken back since, and the taking back itself, leave the place as it was.
        if (later.batch <= batch || openas::short_form(later.actor) == actor || later.undone || reverting_.contains(later.batch)) continue;
        for (const Delta* own : mine) {
            if (own->subject != later.subject) continue;
            const bool same_place = own->address == later.address && (own->property.empty() || later.property.empty() || own->property == later.property);
            const bool inside = own->property.empty() && (in_place(later.address, own->address) || in_place(own->address, later.address));
            if (same_place || inside) return later;
        }
    }
    return std::nullopt;
}

void Changes::mark_undone(std::uint64_t batch) {
    for (Delta& delta : kept_)
        if (delta.batch == batch) delta.undone = true;
}

void Changes::mark_reverting(std::uint64_t batch, std::uint64_t taken) { reverting_.emplace(batch, taken); }

Changes::TakenBack Changes::last_taken_back(std::string_view actor) const {
    TakenBack out;
    std::uint64_t taken = 0, seen = 0;
    for (auto delta = kept_.rbegin(); delta != kept_.rend(); ++delta) {
        if (openas::short_form(delta->actor) != actor || delta->batch == seen) continue;
        seen = delta->batch;
        const auto reverting = reverting_.find(seen);
        if (reverting == reverting_.end() ? redone_.contains(seen) : delta->undone || reverting->second == 0) continue;
        if (reverting == reverting_.end() || (taken != 0 && reverting->second != taken)) break;
        taken = reverting->second;
        out.by.push_back(of_batch(seen));
    }
    if (taken != 0) out.changes = of_batch(taken);
    return out;
}

void Changes::open(const std::shared_ptr<Pending>& pending) {
    std::erase_if(open_, [](const std::weak_ptr<Pending>& one) { return one.expired(); });
    open_.push_back(pending);
}

void Changes::take_over(std::string_view subject, std::string_view address, std::string_view property, std::string_view by) {
    const auto parsed = openas::parse(by);
    const std::string taker = parsed ? openas::short_form(*parsed) : std::string(by);
    for (const auto& weak : open_)
        if (const auto pending = weak.lock(); pending && pending->taken_by.empty() && pending->actor != taker)
            for (const Delta& delta : pending->deltas)
                if (delta.subject == subject && delta.address == address && (delta.property.empty() || property.empty() || delta.property == property)) {
                    pending->taken_by = std::string(by);
                    break;
                }
}

std::size_t Changes::review(std::optional<std::uint64_t> batch, std::string_view subject, std::string_view at) {
    std::size_t marked = 0;
    for (Delta& delta : kept_) {
        if (delta.reviewed || delta.actor.kind == openas::Kind::person) continue;
        if (batch ? delta.batch != *batch : ((!subject.empty() && delta.subject != subject) || !in_place(delta.address, at))) continue;
        delta.reviewed = true;
        ++marked;
    }
    return marked;
}

void Changes::take_over_all(std::string_view by) {
    for (const auto& weak : open_)
        if (const auto pending = weak.lock(); pending && pending->taken_by.empty()) pending->taken_by = std::string(by);
}

bool Changes::changed_by_other_since(std::uint64_t since, std::string_view actor, std::string_view subject, std::string_view address, std::string_view property) const {
    for (const Delta& delta : kept_)
        if (delta.cursor > since && openas::short_form(delta.actor) != actor && delta.subject == subject && delta.address == address &&
            (delta.property.empty() || property.empty() || delta.property == property))
            return true;
    return false;
}

}  // namespace meng::agent
