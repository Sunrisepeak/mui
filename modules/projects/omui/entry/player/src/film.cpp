// omui.entry.player: a replay filmed as the page plays it (film_replay; player.cppm).
module omui.entry.player;

import std;
import omui;
import omui.player;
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
    for (std::size_t index = 0; index < frames; ++index) {
        page.step(seconds(start + static_cast<double>(index + 1) / fps));
        page.wait_scripts();
        auto png = page.png();
        if (!png) return std::unexpected(png.error().text());
        if (auto kept = frame(index, *png); !kept) return std::unexpected(kept.error());
    }
    replayer.stop();
    return frames;
}

}  // namespace omui
