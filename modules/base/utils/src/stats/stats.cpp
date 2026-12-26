module mlibs.stats;

import std;

namespace mlibs::stats {

double quantile(std::span<const double> sorted, double share) noexcept {
    if (sorted.empty()) return std::numeric_limits<double>::quiet_NaN();
    const auto count = static_cast<double>(sorted.size());
    // A share written in decimals times a count may land a hair over the rank it means (0.07 · 100): a hair is not a rank.
    const auto rank = static_cast<std::size_t>(std::clamp(std::ceil(share * count - 1e-9 * count), 1.0, count));
    return sorted[rank - 1];
}

double quantile_of(std::vector<double> values, double share) {
    std::ranges::sort(values);
    return quantile(values, share);
}

Summary summary(std::vector<double> values) {
    if (values.empty()) return {};
    std::ranges::sort(values);
    const double total = std::ranges::fold_left(values, 0.0, std::plus{});
    return {values.size(), total, total / static_cast<double>(values.size()), values.front(), quantile(values, 0.5), quantile(values, 0.9),
            quantile(values, 0.95), quantile(values, 0.99), quantile(values, 0.999), values.back()};
}

Pacing pacing(std::span<const double> intervals_ms, double refresh) {
    Pacing out;
    out.refresh = refresh;
    out.intervals = intervals_ms.size();
    if (intervals_ms.empty() || refresh <= 0) return out;
    std::size_t run = 0;
    for (const double interval : intervals_ms) {
        if (interval > out.worst_ms) out.worst_ms = interval, out.worst_at = out.seconds;
        out.seconds += interval / 1000;
        const auto refreshes = std::llround(interval * refresh / 1000);
        const auto missed = static_cast<std::size_t>(std::max(refreshes - 1, 0ll));
        out.missed += missed;
        run = missed > 0 ? run + missed : 0;
        out.missed_in_a_row = std::max(out.missed_in_a_row, run);
    }
    out.missed_share = static_cast<double>(out.missed) / static_cast<double>(out.intervals + out.missed);
    out.average = static_cast<double>(out.intervals) / out.seconds;
    std::vector<double> sorted(intervals_ms.begin(), intervals_ms.end());
    std::ranges::sort(sorted);
    out.p99_ms = quantile(sorted, 0.99), out.p1 = 1000 / out.p99_ms;
    const auto low = [&](std::size_t part, std::size_t needed) -> std::optional<double> {
        if (sorted.size() < needed) return std::nullopt;
        const std::size_t slowest = (sorted.size() + part - 1) / part;
        return 1000 * static_cast<double>(slowest) / std::ranges::fold_left(sorted | std::views::reverse | std::views::take(slowest), 0.0, std::plus{});
    };
    out.low1 = low(100, frames_for_low1), out.low01 = low(1000, frames_for_low01);
    return out;
}

Pacing pacing_by_refresh(std::span<const std::uint64_t> refreshes, double refresh) {
    std::vector<double> intervals;
    for (std::size_t frame = 1; frame < refreshes.size(); ++frame)
        intervals.push_back(static_cast<double>(refreshes[frame] - refreshes[frame - 1]) * 1000 / refresh);
    return pacing(intervals, refresh);
}

std::vector<std::string> Pacing::wrong() const {
    std::vector<std::string> out;
    if (average < 0.99 * refresh) out.push_back(std::format("{:.1f} frames a second on average, at least {:.1f}", average, 0.99 * refresh));
    const auto held = [&](std::string_view name, const std::optional<double>& low, double share, std::size_t needed) {
        if (!low) out.push_back(std::format("the {} is not judged: {} frames of the {} it takes", name, intervals, needed));
        else if (*low < share * refresh) out.push_back(std::format("the {} is {:.1f} frames a second, at least {:.1f}", name, *low, share * refresh));
    };
    held("1% low", low1, 0.95, frames_for_low1);
    held("0.1% low", low01, 0.5, frames_for_low01);
    return out;
}

std::string Pacing::text() const {
    const auto rate = [](const std::optional<double>& low) { return low ? std::format("{:.1f}", *low) : std::string("too few frames"); };
    return std::format("{} frames in {:.1f} s: average {:.1f}, 1% low {}, 0.1% low {} (of {:.0f}); p99 {:.2f} ms, longest {:.2f} at {:.1f} s; {} refreshes missed ({:.3f}%), {} in a row at most",
                       intervals, seconds, average, rate(low1), rate(low01), refresh, p99_ms, worst_ms, worst_at, missed, 100 * missed_share, missed_in_a_row);
}

double drift(std::span<const double> pictured_ms, std::span<const double> shown_ms) {
    std::vector<double> apart;
    for (std::size_t frame = 1; frame < std::min(pictured_ms.size(), shown_ms.size()); ++frame)
        apart.push_back(std::abs((pictured_ms[frame] - pictured_ms[frame - 1]) - (shown_ms[frame] - shown_ms[frame - 1])));
    return apart.empty() ? 0 : quantile_of(std::move(apart), 0.99);
}

}  // namespace mlibs::stats
