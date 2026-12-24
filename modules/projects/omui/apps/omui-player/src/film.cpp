// omui.entry.player: a replay filmed as the page plays it (film_replay; player.cppm).
module omui.entry.player;

import std;
import omui;
import omui.player;
import omui.film;
import hanim.timeline;
import meng.agent;

namespace omui {

std::expected<std::size_t, std::string> film_replay(player::Twin& page, std::string_view text, int fps, const player::FrameSink& frame) {
    auto replay = meng::agent::read_replay(text, "replay");
    if (!replay) return std::unexpected(replay.error());
    if (replay->steps.empty()) return std::unexpected(std::string("a replay has one step at least"));
    fps = std::clamp(fps, 1, 60);
    generate::Replayer replayer(
        page.runtime(), std::move(*replay),
        [&page](const std::map<std::string, std::string>& texts) -> std::expected<void, std::string> {
            if (auto shown = page.player().show(texts); !shown) return std::unexpected(shown.error().message);
            return {};
        },
        [&page] { (void)page.player().discard_edits(); });
    double length = 0;
    for (std::size_t step = 1; step <= replayer.replay().steps.size(); ++step) length += replayer.seconds_of(step);
    const auto frames = static_cast<std::size_t>(std::lround(length * fps));
    const double start = page.time().count();
    if (auto played = replayer.play(1); !played) return std::unexpected(played.error());
    page.wait_scripts();
    // The page's picture, whole, as long as the replay: a cut of one shot.
    const Size window = page.runtime().size();
    hanim::timeline::Timeline cut;
    cut.rate = {fps, 1};
    cut.width = static_cast<std::int32_t>(std::lround(window.width));
    cut.height = static_cast<std::int32_t>(std::lround(window.height));
    cut.tracks.push_back({.name = "states", .kind = hanim::timeline::Kind::video,
                          .clips = {{.name = "replay", .source = "replay", .length = cut.rate.frame_time(static_cast<std::int64_t>(frames))}}});
    std::size_t stepped = 0;
    CutFrames pictures(page, std::move(cut), {fps, 1}, {}, [&page, &stepped, start, fps](const hanim::timeline::Moment&, double) -> std::expected<void, std::string> {
        page.step(seconds(start + static_cast<double>(++stepped) / fps));
        page.wait_scripts();
        return {};
    });
    for (std::size_t index = 0; index < pictures.count(); ++index) {
        auto picture = pictures.frame(index);
        if (!picture) return std::unexpected(std::move(picture.error()));
        if (auto kept = frame(index, **picture); !kept) return std::unexpected(kept.error());
    }
    replayer.stop();
    return pictures.count();
}

}  // namespace omui
