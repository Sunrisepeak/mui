// mstudio.editors: what the window's bar reads (editors.cppm, `Studio::status`; the window's design §8, D-460): the
// workbench's status (mstudio:status) with what only this window knows — how it runs, how whole its pictures are, what
// its participants say they are at. Read twice a second at most and told where it is another: at rest it is the same,
// and the window stays at rest.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.rhi;
import mlibs.stats;
import mlibs.quote;
import mstudio;
import omui.view;

namespace mstudio::editors {

namespace {

constexpr double read_every = 0.5;  // seconds
constexpr double still_after = 0.6;  // seconds without a frame: nothing moves
constexpr double news_for = 20;      // seconds: what was done last is no news after them
constexpr std::size_t moving_from = 8;  // frames in a second: fewer are a caret's, or this bar's own

// The last frames' intervals as a line in a square of 100 by 40, the display's own at its middle.
std::string line_of(std::span<const double> intervals, double refresh_ms) {
    constexpr std::size_t points = 16;
    const std::span<const double> last = intervals.last(std::min(points, intervals.size()));
    std::string out;
    for (std::size_t index = 0; index < last.size(); ++index)
        out += std::format("{}{:.0f} {:.0f}", index ? "L" : "M", 100.0 * static_cast<double>(index) / static_cast<double>(std::max<std::size_t>(1, last.size() - 1)),
                           40 - std::clamp(last[index] / refresh_ms, 0.0, 2.0) * 20);
    return out;
}

// How the window runs. While something moves: its rate over the last second, what it was asked for and by what, the
// slowest hundredth's, what a frame costs, refreshes missed; at rest: that alone.
std::string frames_json(const omui::Runtime& runtime) {
    const omui::ShownFrames& shown = runtime.shown_frames();
    const double now = runtime.now().count();
    std::vector<double> intervals, costs;
    std::size_t second = 0;
    for (std::size_t index = 0; index < shown.size(); ++index) {
        const omui::ShownFrame& frame = shown[index];
        if (now - frame.at.count() > 1) continue;
        ++second;
        if (index > 0) intervals.push_back((frame.at - shown[index - 1].at).count() * 1000);
        if (frame.cost_ms >= 0) costs.push_back(frame.cost_ms);
    }
    // (A run on a clock of its own — a film, a still, a test — measures nothing of this machine: its frames would put
    // another number into the picture each time.)
    if (runtime.deterministic() || second < moving_from || shown.empty() || now - shown.back().at.count() > still_after) return R"({"moving":false})";
    const omui::FramePacing pacing = runtime.frame_pacing();
    const double refresh = pacing.steady.refresh > 0 ? pacing.steady.refresh : 60;
    std::ranges::sort(costs);
    const double costly = costs.empty() ? 0 : costs[(costs.size() - 1) * 99 / 100];
    // What asks for frames as it is read, and how many.
    const omui::FrameDemand& demand = runtime.frame_demand();
    const double every = omui::frame_interval(demand, refresh);
    return std::format(R"({{"moving":true,"rate":{},"asked":{:.0f},"why":{},"low":{:.0f},"display":{:.0f},"work_ms":{:.1f},"missed":{},"line":{}}})", second, every > 0 ? 1 / every : 0.0,
                       mlibs::quote::json(demand.reason), pacing.steady.low1.value_or(pacing.steady.p1), refresh, costly, pacing.steady.missed, mlibs::quote::json(line_of(intervals, 1000 / refresh)));
}

std::string nodes_json(const omui::Runtime& runtime) {
    const std::vector<omui::FrameStats> frames = runtime.frame_history();
    // Of the last frame that drew something: one that did not says nothing of it.
    const auto drew = std::ranges::find_if(frames | std::views::reverse, [](const omui::FrameStats& one) { return one.painted > 0; });
    if (drew == (frames | std::views::reverse).end()) return "null";
    return std::format(R"({{"all":{},"laid_out":{},"painted":{}}})", drew->nodes, drew->laid_out, drew->painted);
}

}  // namespace

WindowStatus window_status(Studio& studio, const omui::Runtime& runtime) {
    WindowStatus out;
    const mlibs::rhi::Device* const device = runtime.on_device() ? runtime.device() : nullptr;
    const auto [whole, seconds] = studio.pictured();
    out.runs = std::format(R"({{"frames":{},"nodes":{},"picture":{{"whole":{},"ms":{:.0f}}},"drawn_by":{}}})", frames_json(runtime), nodes_json(runtime), whole, seconds * 1000,
                           mlibs::quote::json(device ? std::string_view(device->caps().device) : std::string_view("CPU")));
    const std::string self = meng::agent::participant_of(studio.person());
    for (const omui::AgentNote& note : runtime.agent_notes()) {
        const std::string who = meng::agent::participant_of(note.actor);
        if (who != self && !note.hands_back) out.doing.push_back({.participant = who, .words = note.text, .at = note.node, .since = note.at, .under_way = note.under_way});
    }
    return out;
}

void Studio::read_status(double now) {
    if (now - status_read_ < read_every && now >= status_read_) return;
    status_read_ = now;
    if (std::string said = status_of(workbench(), meng::agent::participant_of(person())); said != status_said_) {
        status_said_ = std::move(said);
        if (auto value = omui::parse_json(status_said_)) status.set(std::move(*value));
    }
    // What only the time tells: said by signals of their own, so that nothing else is read again for it.
    const omui::Value* const doing = status.peek().get("activity");
    const omui::Value* const since = doing ? doing->get("since") : nullptr;
    const bool under_way = doing && doing->get("under_way") && doing->get("under_way")->as_bool();
    const double lasts = since ? now - since->as_double() : 0;
    quiet.set(!since || (!under_way && lasts > news_for));
    at_it_for.set(under_way ? std::max<std::int64_t>(1, static_cast<std::int64_t>(lasts)) : 0);
}

}  // namespace mstudio::editors
