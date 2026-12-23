// The book of where participants are (meng.agent:presence).
module meng.agent;

import std;
import openas;

namespace meng::agent {

bool Place::operator==(const Place& other) const noexcept { return std::ranges::equal(values(), other.values()); }

std::string participant_of(std::string_view actor) {
    const auto parsed = openas::parse(actor);
    return parsed ? openas::short_form(*parsed) : std::string(actor);
}

Participant& Presence::entry(std::string_view actor) {
    const std::string name = participant_of(actor);
    if (const auto found = std::ranges::find(participants_, name, &Participant::actor); found != participants_.end()) return *found;
    participants_.push_back({.actor = name, .pointer = {}, .focus = {}, .selection = {}});
    return participants_.back();
}

void Presence::come(std::string_view actor, double now) {
    if (of(actor)) return;
    entry(actor).came = now, ++revision_;
}

const Participant* Presence::of(std::string_view actor) const noexcept {
    const auto found = std::ranges::find(participants_, participant_of(actor), &Participant::actor);
    return found == participants_.end() ? nullptr : &*found;
}

void Presence::point(std::string_view actor, std::optional<Pointed> where, double now) {
    Participant& one = entry(actor);
    if (one.pointer == where) return;
    one.pointer = std::move(where), one.pointed = now, ++revision_;
}

void Presence::focus(std::string_view actor, std::optional<Target> where, double now) {
    Participant& one = entry(actor);
    if (one.focus == where) return;
    one.focus = std::move(where), one.focused = now, ++revision_;
}

void Presence::select(std::string_view actor, std::vector<Target> targets, double now) {
    Participant& one = entry(actor);
    if (one.selection == targets) return;
    one.selection = std::move(targets), one.selected = now, ++revision_;
}

void Presence::leave(std::string_view actor) {
    if (std::erase_if(participants_, [name = participant_of(actor)](const Participant& one) { return one.actor == name; })) ++revision_;
}

}  // namespace meng::agent
