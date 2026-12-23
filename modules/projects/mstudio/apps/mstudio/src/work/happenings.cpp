// What a first run of the work came to, as a director reads it (work.cppm): the acts of its book, a burst of one
// participant's at places near one another as one happening, each with where it was in the window, what it was for and
// how long its motion takes to be seen. A pure function: no clock.
module mstudio.cli;

import std;
import meng.agent;
import hanim.timeline;
import mstudio.project.works;
import omui;
import :work;

namespace mstudio::cli::work {

namespace {

using hanim::timeline::Happening;
using hanim::timeline::Region;
using meng::agent::Act;
using meng::agent::ActKind;

// Acts of one participant at places no further apart than this share of the window's shorter side are one (`bursts`).
constexpr double near = 0.1;

// The motion an act is shown with: an undo's is that of what it takes back, unless the theme says otherwise of undos.
const omui::ActMotion& motion_of(const Act& act, const Seen& seen, const omui::Theme& theme) {
    const omui::ActMotion& own = theme.act(meng::agent::act_kind_name(act.kind), act.operation, act.actor, {}, act.number);
    if (act.kind != ActKind::undo || !own.reversed || act.undoes == 0) return own;
    const auto taken = std::ranges::find(seen.acts, act.undoes, [](const Done& done) { return done.act.batch; });
    return taken == seen.acts.end() ? own : theme.act(meng::agent::act_kind_name(taken->act.kind), {}, act.actor);
}

// Why it was done, in its asker's words; of a `say`, the words themselves.
std::string_view words_of(const Act& act) { return act.kind == ActKind::say && act.intent.empty() ? act.text : act.intent; }

}  // namespace

std::vector<Happening> happenings(const Seen& seen, const omui::Theme& theme, const Look& look) {
    std::vector<mstudio::work::Shown> shown;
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
        shown.push_back({.at = act.at, .ended = act.ended, .seen = omui::seen_for(motion), .who = act.actor,
                         .subject = act.targets.empty() ? std::string() : act.targets.front().subject, .words = std::string(words_of(act)), .regions = std::move(regions)});
    }
    return mstudio::work::bursts(shown, near * std::min(look.window.width, look.window.height));
}

}  // namespace mstudio::cli::work
