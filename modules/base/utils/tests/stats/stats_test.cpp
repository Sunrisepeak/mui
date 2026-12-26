// mlibs.stats: a quantile is a value that was measured, the ⌈qN⌉-th; frames as a display showed them, each of the gate's
// quantities worked out by hand; too few frames judge nothing.
import std;
import mlibs.stats;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace stats = mlibs::stats;

namespace {
bool near(double one, double other) { return std::abs(one - other) < 1e-9; }
}  // namespace

static UTest cases{"stats", [] {
    "a quantile is the nearest rank's: a value that was there, the same in any order"_test = [] {
        std::vector<double> values;
        for (int value = 1; value <= 100; ++value) values.push_back(value);
        for (const auto& [share, value] : {std::pair{0.0, 1.0}, {0.01, 1.0}, {0.07, 7.0}, {0.5, 50.0}, {0.501, 51.0}, {0.95, 95.0}, {0.99, 99.0}, {0.999, 100.0}, {1.0, 100.0}})
            expect(near(stats::quantile(values, share), value)) << share << ": " << stats::quantile(values, share);
        std::ranges::reverse(values);
        expect(near(stats::quantile_of(values, 0.99), 99));
        expect(near(stats::quantile_of({3, 1, 2}, 0.5), 2) && near(stats::quantile_of({4}, 0.99), 4) && std::isnan(stats::quantile_of({}, 0.5)));
        const stats::Summary all = stats::summary(values);
        expect(eq(all.count, std::size_t{100}) && near(all.mean, 50.5) && near(all.min, 1) && near(all.p90, 90) && near(all.p999, 100) && near(all.max, 100));
    };

    "frames as shown: ten thousand at 120 Hz with five refreshes missed hold the gate, six do not"_test = [] {
        const double refresh = 1000.0 / 120;
        const auto with = [&](int missed) {
            std::vector<double> intervals(10000, refresh);
            for (int each = 0; each < missed; ++each) intervals[static_cast<std::size_t>(each) * 1500 + 7] = 2 * refresh;
            return stats::pacing(intervals, 120);
        };
        const stats::Pacing five = with(5);
        expect(eq(five.missed, std::size_t{5}) && eq(five.missed_in_a_row, std::size_t{1}) && near(five.missed_share, 5.0 / 10005));
        // The slowest hundred: five of two refreshes, ninety-five of one.
        expect(five.low1 && near(*five.low1, 120 * 100.0 / 105) && five.low01 && near(*five.low01, 120 * 10.0 / 15));
        expect(near(five.p99_ms, refresh) && near(five.worst_ms, 2 * refresh) && near(five.average, 120 * 10000.0 / 10005));
        expect(five.wrong().empty()) << five.text();
        const stats::Pacing six = with(6);
        expect(eq(six.wrong().size(), std::size_t{1}) && six.wrong()[0].contains("1% low")) << six.text();
    };

    "a freeze: what a percentile does not see the lows do; missed in a row are counted together"_test = [] {
        const double refresh = 1000.0 / 60;
        std::vector<double> intervals(10000, refresh);
        intervals[5000] = 4 * refresh, intervals[5001] = 3 * refresh;
        const stats::Pacing shown = stats::pacing(intervals, 60);
        expect(eq(shown.missed, std::size_t{5}) && eq(shown.missed_in_a_row, std::size_t{5}));
        expect(near(shown.p1, 60)) << "the percentile sees nothing";
        expect(near(*shown.low01, 60 * 10.0 / 15));
        std::ranges::fill(intervals | std::views::take(10), 3 * refresh);
        expect(stats::pacing(intervals, 60).wrong().size() == 2u) << stats::pacing(intervals, 60).text();
    };

    "too few frames judge nothing, and are no pass"_test = [] {
        const stats::Pacing few = stats::pacing(std::vector<double>(999, 1000.0 / 120), 120);
        expect(!few.low1 && !few.low01 && eq(few.wrong().size(), std::size_t{2}) && few.wrong()[0].contains("not judged")) << few.text();
        expect(stats::pacing({}, 120).wrong().size() == 3u) << "nothing was shown";
    };

    "by the display's own count of refreshes: one with no new frame is missed, and no clock's jitter is"_test = [] {
        std::vector<std::uint64_t> refreshes(10001);
        std::ranges::iota(refreshes, std::uint64_t{70000});
        const stats::Pacing every = stats::pacing_by_refresh(refreshes, 120);
        expect(eq(every.missed, std::size_t{0}) && eq(every.intervals, std::size_t{10000}) && near(*every.low1, 120) && near(*every.low01, 120) && every.wrong().empty()) << every.text();
        for (std::uint64_t& later : refreshes | std::views::drop(400)) later += 2;
        const stats::Pacing held = stats::pacing_by_refresh(refreshes, 120);
        expect(eq(held.missed, std::size_t{2}) && eq(held.missed_in_a_row, std::size_t{2}) && near(held.worst_ms, 25) && near(held.worst_at, 399.0 / 120)) << held.text();
        expect(eq(stats::pacing_by_refresh(std::vector<std::uint64_t>{5}, 120).intervals, std::size_t{0}));
    };

    "drift: a picture's time that advances as the display does has none"_test = [] {
        const std::vector<double> shown{0, 8, 16, 32, 40}, even{100, 108, 116, 132, 140}, stepped{0, 8, 16, 24, 32};
        expect(near(stats::drift(even, shown), 0) && near(stats::drift(stepped, shown), 8));
    };
}};
