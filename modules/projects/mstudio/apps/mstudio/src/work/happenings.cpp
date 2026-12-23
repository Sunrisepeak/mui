// What a first run of the work came to, as a director reads it (work.cppm): the acts of its book, a burst of one
// participant's at places near one another as one happening, each with where it was in the window, what it was for and
// how long its motion takes to be seen. A pure function: no clock.
module mstudio.cli;

import std;
import meng.agent;
import hanim.timeline;
import omui;
import :work;

namespace mstudio::cli::work {

namespace {

using hanim::timeline::Happening;
using hanim::timeline::Region;
using meng::agent::Act;
using meng::agent::ActKind;

// Acts of one participant no further apart than this (seconds), at places no further apart than this share of the
// window's shorter side, are one.
constexpr double together = 0.5, near = 0.1;

// The motion an act is shown with: an undo's is that of what it takes back, unless the theme says otherwise of undos.
const omui::ActMotion& motion_of(const Act& act, const Seen& seen, const omui::Theme& theme) {
    const omui::ActMotion& own = theme.act(meng::agent::act_kind_name(act.kind), act.operation, act.actor, {}, act.number);
    if (act.kind != ActKind::undo || !own.reversed || act.undoes == 0) return own;
    const auto taken = std::ranges::find(seen.acts, act.undoes, [](const Done& done) { return done.act.batch; });
    return taken == seen.acts.end() ? own : theme.act(meng::agent::act_kind_name(taken->act.kind), {}, act.actor);
}

// The space between two rectangles (0 where they meet).
double between(const Region& one, const Region& other) {
    const double across = std::max({0.0, one.x - (other.x + other.width), other.x - (one.x + one.width)});
    const double down = std::max({0.0, one.y - (other.y + other.height), other.y - (one.y + one.height)});
    return std::hypot(across, down);
}

// Why it was done, in its asker's words; of a `say`, the words themselves.
std::string_view words_of(const Act& act) { return act.kind == ActKind::say && act.intent.empty() ? act.text : act.intent; }

}  // namespace

std::vector<Happening> happenings(const Seen& seen, const omui::Theme& theme, const Look& look) {
    const double reach = near * std::min(look.window.width, look.window.height);
    struct Burst {
        std::size_t                   index = 0;  // in the list
        std::string_view              subject;    // of its first place
        std::vector<std::string_view> said;       // each once
    };
    std::vector<Happening> out;
    std::map<std::string_view, Burst> last;  // by participant
    for (const Done& done : seen.acts) {
        const Act& act = done.act;
        const omui::ActMotion& motion = motion_of(act, seen, theme);
        if (motion.hidden || act.at <= 0) continue;  // what set the window up is before the film
        // What was only looked at is passed by, the pointer going there on its way; so is what failed nowhere to be seen.
        if (act.kind == ActKind::look || (act.kind == ActKind::refuse && act.targets.empty())) continue;
        // Where it was done; and where it was, of what moved or went.
        std::vector<Region> regions;
        const auto region = [&](const omui::Rect& place) {
            if (std::isfinite(place.x)) regions.push_back({place.x, place.y, place.width, place.height, std::max(1.0, static_cast<double>(place.width) * place.height)});
        };
        for (std::size_t each = 0; each < done.places.size(); ++each) {
            region(done.places[each]);
            if (act.kind == ActKind::move || !std::isfinite(done.places[each].x)) region(done.before[each]);
        }
        const std::string_view subject = act.targets.empty() ? std::string_view() : std::string_view(act.targets.front().subject);
        const auto found = last.find(act.actor);
        bool joins = false;
        if (found != last.end()) {
            const Happening& into = out[found->second.index];
            joins = act.at - (into.at + into.lasts) <= together &&
                    (into.regions.empty() || regions.empty() ? into.regions.empty() && regions.empty() && found->second.subject == subject
                                                             : std::ranges::any_of(regions, [&](const Region& one) {
                                                                   return std::ranges::any_of(into.regions, [&](const Region& other) { return between(one, other) <= reach; });
                                                               }));
        }
        if (!joins) {
            last[act.actor] = {.index = out.size(), .subject = subject, .said = {}};
            out.push_back({.at = act.at, .lasts = 0, .words = {}, .who = act.actor, .regions = {}, .seen = 0});
        }
        Burst& burst = last.at(act.actor);
        Happening& into = out[burst.index];
        into.lasts = std::max(into.lasts, act.ended - into.at);
        into.seen = std::max(into.seen, omui::seen_for(motion));
        into.regions.insert(into.regions.end(), regions.begin(), regions.end());
        if (const std::string_view words = words_of(act); !words.empty() && !std::ranges::contains(burst.said, words)) {
            into.words += std::format("{}{}", into.words.empty() ? "" : "\n", words);
            burst.said.push_back(words);
        }
    }
    return out;
}

}  // namespace mstudio::cli::work
