// mlibs.stats — what a run of measurements says (the one implementation, D-403): quantiles by the nearest rank, a
// run's summary, and frames as a display showed them — the average rate, the lows, the refreshes missed.
//
//     const auto shown = mlibs::stats::pacing(intervals, 120);   // milliseconds between frames, the display's rate
//     if (auto wrong = shown.wrong(); !wrong.empty()) …          // what does not hold of the frames' gate (D-402)
export module mlibs.stats;

import std;

export namespace mlibs::stats {

// The value `share` of the way up `sorted` (ascending), by the nearest rank: the ⌈share · N⌉-th smallest. Always one of
// those measured, never between two, so it can be followed to the sample it is. NaN of no values.
[[nodiscard]] double quantile(std::span<const double> sorted, double share) noexcept;
// The same of values in any order.
[[nodiscard]] double quantile_of(std::vector<double> values, double share);

struct Summary {
    std::size_t count = 0;
    double      total = 0, mean = 0, min = 0, p50 = 0, p90 = 0, p95 = 0, p99 = 0, p999 = 0, max = 0;
};
[[nodiscard]] Summary summary(std::vector<double> values);

// The frames of the stretches that were to be continuous, as a display showed them.
struct Pacing {
    double      refresh = 0;              // the display's rate, a second
    std::size_t intervals = 0;
    double      seconds = 0;
    double      average = 0;              // frames a second
    double      p99_ms = 0, worst_ms = 0;
    double      worst_at = 0;             // the second the longest interval began at
    double      p1 = 0;                   // 1000 / p99: the 1st percentile's rate, as other tools give it
    // The rate of the slowest hundredth's (thousandth's) mean interval: what a percentile does not say, how long the
    // frames past it were. None where it would be the mean of fewer than ten frames.
    std::optional<double> low1, low01;
    std::size_t missed = 0;               // refreshes that showed no new frame
    double      missed_share = 0;         // … of all there were
    std::size_t missed_in_a_row = 0;      // the longest run of them

    // What of the gate does not hold, a line each: the average ≥ 0.99 of the refresh, the 1% low ≥ 0.95, the 0.1% low ≥ 0.5.
    // A low there are too few frames for is said here too: it is no pass.
    [[nodiscard]] std::vector<std::string> wrong() const;
    [[nodiscard]] std::string text() const;   // one line for a person
};
inline constexpr std::size_t frames_for_low1 = 1000, frames_for_low01 = 10000;
[[nodiscard]] Pacing pacing(std::span<const double> intervals_ms, double refresh);
// The same of the refreshes that showed a new frame, by the display's own count of them (ascending): from one to the next
// is a whole number of refreshes, with no clock read.
[[nodiscard]] Pacing pacing_by_refresh(std::span<const std::uint64_t> refreshes, double refresh);

// How evenly what is shown moves: for each frame after the first, how far the time its picture is of advanced from how far
// the display did (milliseconds, absolute), the 99th percentile.
[[nodiscard]] double drift(std::span<const double> pictured_ms, std::span<const double> shown_ms);

}  // namespace mlibs::stats
