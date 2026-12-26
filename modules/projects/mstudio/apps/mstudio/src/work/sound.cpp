// What a film of recorded work is heard to do (work.cppm; `work film --sound acts`): each act whose motion names a sound, at
// its moment in the film. Pure functions of the first run, the theme and the cut.
module mstudio.cli;

import std;
import meng.agent;
import mlibs.time;
import hanim.timeline;
import omui;
import :work;
import :sound_files;  // src/sounds/acts.ts, carried (build.mcpp)

namespace mstudio::cli::work {

namespace {

namespace agent = meng::agent;

// The same sound again sooner than this is one with it.
constexpr double burst = 0.08;

}  // namespace

std::string_view act_bank() {
    return std::ranges::find(sound_files, std::string_view("acts.json"), [](const auto& file) { return file.first; })->second;
}

std::expected<bool, std::string> put_cut_acts(omui::Theme& theme, const hanim::timeline::Timeline& cut, const Look& look, const Seen& seen) {
    const auto track = std::ranges::find(cut.tracks, "acts", &hanim::timeline::Track::name);
    if (track == cut.tracks.end() || track->muted) return false;
    const omui::Theme before = theme;
    bool put = false;
    for (const hanim::timeline::Clip& clip : track->clips) {
        const auto table = look.tables.find(clip.source);
        if (table == look.tables.end()) return std::unexpected(std::format("the cut's track `acts` names `{}`, which was not read", clip.source));
        omui::Theme with = before;
        if (const auto over = omui::put_acts(with, table->second); !over)
            return std::unexpected(std::format("{}: {}: {}", clip.source, over.error().front().pointer, over.error().front().message));
        for (const Done& done : seen.acts) {
            const auto due = hanim::timeline::film_time(cut, mlibs::time::from_seconds(done.act.at));
            if (!due || !clip.covers(*due)) continue;
            theme.acts.insert_or_assign(std::format("#{}", done.act.number), with.act(agent::act_kind_name(done.act.kind), done.act.operation, done.act.actor, done.role, done.act.number));
            put = true;
        }
    }
    return put;
}

std::vector<ActSound> act_sounds(const Seen& seen, const omui::Theme& theme, const hanim::timeline::Timeline& cut) {
    std::vector<ActSound> all;
    for (const Done& done : seen.acts) {
        const agent::Act& act = done.act;
        if (act.at <= 0) continue;  // what set the window up is before the film
        const omui::ActMotion& motion = theme.act(agent::act_kind_name(act.kind), act.operation, act.actor, done.role, act.number);
        if (motion.hidden || motion.sound.empty()) continue;
        const auto due = hanim::timeline::film_time(cut, mlibs::time::from_seconds(act.at));
        if (!due) continue;
        ActSound one{.at = mlibs::time::to_seconds(*due), .sound = motion.sound};
        const auto part = hanim::timeline::framed(hanim::timeline::moment_at(cut, *due), cut.width, cut.height);
        if (part.width > 0) {
            one.gain = std::clamp(0.6f + 0.4f * (static_cast<float>(cut.width / part.width) - 1), 0.6f, 1.0f);
            if (!done.places.empty() && std::isfinite(done.places.front().x)) {
                const double across = done.places.front().x + done.places.front().width / 2;
                one.pan = 0.35f * static_cast<float>(std::clamp(2 * (across - part.x) / part.width - 1, -1.0, 1.0));
            }
        }
        all.push_back(std::move(one));
    }
    std::ranges::stable_sort(all, {}, &ActSound::at);
    std::vector<ActSound> out;
    std::map<std::string, double, std::less<>> last;  // when each sound was last kept
    for (ActSound& one : all) {
        const auto found = last.find(one.sound);
        if (found != last.end() && one.at - found->second < burst) continue;
        last.insert_or_assign(one.sound, one.at);
        out.push_back(std::move(one));
    }
    return out;
}

}  // namespace mstudio::cli::work
