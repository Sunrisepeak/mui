// mstudio.designer — Live Design's designer (D-149, D-151; Meng Studio's, D-294): what an
// application in development mode is designed with. A program that links it
// has the design.* verbs (Live Design's catalog), the design's history beside
// the application (.omui/design/), previews and variants in stand-ins and the
// timeline; a release links none (D-149: the designer is left out at build
// time). Its history is the agent kernel's store (meng::agent::History, kept
// beside the application): `mstudio design sync` reads it.
export module mstudio.designer;

export import :history_verbs;
export import :view_sources;
export import :catalog;  // Live Design's catalog (design.ops.xdef.ts): the design.* verbs as declared

import std;
import omui.player;
import meng.agent;

export namespace mstudio::designer {

// A replay played as the page plays it (ED5), in `page` — the application as it ships, a twin or the page itself:
// omui's Replayer (omui.generate, the one generate.replay plays) from its first step, the clock stepped a frame at a
// time at `fps` and the scripts awaited after each frame with the clock held, so a frame is what the page draws at
// that moment. Each frame's PNG goes to `frame`, in order; at the end the application is as it ships. Answers how
// many frames: the replay's length at speed 1 times `fps`. `design.film` with a replay films by it.
[[nodiscard]] std::expected<std::size_t, std::string> play_replay(
    omui::player::Twin& page, meng::agent::Replay replay, int fps,
    const std::function<std::expected<void, std::string>(std::size_t frame, std::span<const std::uint8_t> png)>& frame);

}  // namespace mstudio::designer
