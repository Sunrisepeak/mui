// The tempo (the pulse's autocorrelation at a period and its multiples, weighted toward 120 a minute)
// and the beats (the best path through the pulse at that period: dynamic programming, after Ellis
// 2007).
module mlibs.signal;

import std;
import mlibs.math;

namespace mlibs::signal {

namespace {

namespace det = mlibs::math::det;

constexpr double lowest_bpm = 30, highest_bpm = 300;
constexpr double preferred_bpm = 120;  // the weight's middle, an octave its deviation
constexpr double tightness = 100;      // what a step off the period costs: tightness · log²(step / period)

std::size_t next_power_of_two(std::size_t at_least) {
    std::size_t size = 1;
    while (size < at_least)
        size *= 2;
    return size;
}

// The autocorrelation of the values less their mean, lags 0 … values.size() − 1 (by FFT).
std::vector<double> autocorrelation(std::span<const double> values) {
    double mean = 0;
    for (const double value : values)
        mean += value;
    mean /= static_cast<double>(values.size());
    std::vector<double> padded(next_power_of_two(2 * values.size()), 0.0);
    for (std::size_t at = 0; at < values.size(); ++at)
        padded[at] = values[at] - mean;
    auto bins = rfft(padded);
    for (auto& bin : bins)
        bin = {bin.real() * bin.real() + bin.imag() * bin.imag(), 0.0};
    irfft(bins, padded);
    padded.resize(values.size());
    return padded;
}

double weight(double bpm) {
    const double octaves = det::log(bpm / preferred_bpm) / det::ln2;
    return det::exp(-0.5 * octaves * octaves);
}

}  // namespace

Tempo tempo(const Envelope& strength) {
    const std::vector<double>& values = strength.values;
    if (!(strength.rate > 0) || values.size() < 4)
        return {};
    const std::vector<double> correlation = autocorrelation(values);
    if (!(correlation[0] > 0))
        return {};
    const auto shortest = static_cast<std::size_t>(std::ceil(strength.rate * 60 / highest_bpm));
    const std::size_t longest = std::min(values.size() - 2, static_cast<std::size_t>(strength.rate * 60 / lowest_bpm));
    if (shortest < 1 || longest <= shortest)
        return {};
    // A period's comb: the autocorrelation at it and its first multiples — the k-th the largest within
    // k/2 frames of k · lag (a whole lag is up to half a frame off the period), weighted 1/k — so the
    // beat's period gathers them all and two thirds of it only every other one; then weighted toward
    // 120 a minute.
    const auto score = [&](std::size_t lag) {
        double comb = 0;
        for (std::size_t multiple = 1; multiple <= 4; ++multiple) {
            double most = 0;
            const std::size_t reach = multiple / 2;
            for (std::size_t near = multiple * lag - reach; near <= multiple * lag + reach && near < correlation.size(); ++near)
                most = std::max(most, correlation[near]);
            comb += most / static_cast<double>(multiple);
        }
        return comb * weight(strength.rate * 60 / static_cast<double>(lag));
    };
    std::size_t best = shortest;
    for (std::size_t lag = shortest; lag <= longest; ++lag)
        if (score(lag) > score(best))
            best = lag;
    if (!(score(best) > 0))
        return {};
    // Between frames: the parabola through the best and its neighbours.
    double lag = static_cast<double>(best);
    if (best > shortest && best < longest) {
        const double below = score(best - 1), at = score(best), above = score(best + 1);
        const double curve = below - 2 * at + above;
        if (curve < 0)
            lag += 0.5 * (below - above) / curve;
    }
    return {strength.rate * 60 / lag, std::clamp(correlation[best] / correlation[0], 0.0, 1.0)};
}

std::vector<Event> beats(const Envelope& strength) {
    return beats(strength, tempo(strength).bpm);
}

std::vector<Event> beats(const Envelope& strength, double bpm) {
    std::vector<Event> out;
    const std::vector<double>& values = strength.values;
    const std::size_t count = values.size();
    if (!(bpm > 0) || !(strength.rate > 0) || count < 2)
        return out;
    const double period = strength.rate * 60 / bpm;  // frames a beat
    // The strength in its standard deviations, smoothed by a Gaussian a 32nd of a period wide.
    double mean = 0;
    for (const double value : values)
        mean += value;
    mean /= static_cast<double>(count);
    double spread = 0;
    for (const double value : values)
        spread += (value - mean) * (value - mean);
    spread = std::sqrt(spread / static_cast<double>(count - 1));
    if (!(spread > 0))
        return out;
    const auto reach = static_cast<std::ptrdiff_t>(period + 0.5);
    std::vector<double> kernel(static_cast<std::size_t>(2 * reach + 1));
    for (std::ptrdiff_t at = -reach; at <= reach; ++at) {
        const double x = 32.0 * static_cast<double>(at) / period;
        kernel[static_cast<std::size_t>(at + reach)] = det::exp(-0.5 * x * x);
    }
    std::vector<double> local(count, 0.0);
    for (std::size_t at = 0; at < count; ++at) {
        double sum = 0;
        for (std::ptrdiff_t near = -reach; near <= reach; ++near) {
            const std::ptrdiff_t from = static_cast<std::ptrdiff_t>(at) - near;
            if (from >= 0 && from < static_cast<std::ptrdiff_t>(count))
                sum += values[static_cast<std::size_t>(from)] / spread * kernel[static_cast<std::size_t>(near + reach)];
        }
        local[at] = sum;
    }
    const double local_most = *std::ranges::max_element(local);
    // The best path: each frame's score its own and the best of a beat half a period to two before
    // it, less tightness · log²(step / period). Before the first frame steps are free of a score.
    const auto nearest = static_cast<std::ptrdiff_t>(period / 2 + 0.5), farthest = static_cast<std::ptrdiff_t>(2 * period + 0.5);
    std::vector<double> cost(static_cast<std::size_t>(farthest + 1), 0.0);
    for (std::ptrdiff_t step = nearest; step <= farthest; ++step) {
        const double ratio = det::log(static_cast<double>(step) / period);
        cost[static_cast<std::size_t>(step)] = -tightness * ratio * ratio;
    }
    std::vector<double> total(count, 0.0);
    std::vector<std::ptrdiff_t> back(count, -1);
    bool started = false;
    for (std::size_t at = 0; at < count; ++at) {
        double best = -std::numeric_limits<double>::infinity();
        std::ptrdiff_t from = -1;
        for (std::ptrdiff_t step = farthest; step >= nearest; --step) {
            const std::ptrdiff_t before = static_cast<std::ptrdiff_t>(at) - step;
            const double candidate = cost[static_cast<std::size_t>(step)] + (before >= 0 ? total[static_cast<std::size_t>(before)] : 0.0);
            if (candidate > best)
                best = candidate, from = before;
        }
        total[at] = local[at] + best;
        if (!started && local[at] < 0.01 * local_most) {
            back[at] = -1;
        } else {
            back[at] = from;
            started = true;
        }
    }
    // The last beat: the latest local maximum of the total at least half their median.
    std::vector<double> maxima;
    std::vector<bool> is_maximum(count, false);
    for (std::size_t at = 0; at < count; ++at) {
        const bool above_left = at == 0 || total[at] > total[at - 1];
        const bool above_right = at + 1 == count || total[at] >= total[at + 1];
        if (above_left && above_right && at > 0)
            is_maximum[at] = true, maxima.push_back(total[at]);
    }
    if (maxima.empty())
        return out;
    std::ranges::sort(maxima);
    const double median = maxima.size() % 2 ? maxima[maxima.size() / 2]
                                            : (maxima[maxima.size() / 2 - 1] + maxima[maxima.size() / 2]) / 2;
    std::ptrdiff_t last = -1;
    for (std::size_t at = 0; at < count; ++at)
        if (is_maximum[at] && 2 * total[at] > median)
            last = static_cast<std::ptrdiff_t>(at);
    if (last < 0)
        return out;
    std::vector<std::size_t> path;
    for (std::ptrdiff_t at = last; at >= 0; at = back[static_cast<std::size_t>(at)])
        path.push_back(static_cast<std::size_t>(at));
    std::ranges::reverse(path);
    // The weak beats at either end dropped: where the beats' local strength, smoothed over five, is
    // at most half its root mean square.
    std::vector<double> smooth(path.size(), 0.0);
    constexpr std::array<double, 5> hann{0.0, 0.5, 1.0, 0.5, 0.0};
    for (std::size_t at = 0; at < path.size(); ++at)
        for (std::ptrdiff_t near = -2; near <= 2; ++near) {
            const std::ptrdiff_t from = static_cast<std::ptrdiff_t>(at) + near;
            if (from >= 0 && from < static_cast<std::ptrdiff_t>(path.size()))
                smooth[at] += local[path[static_cast<std::size_t>(from)]] * hann[static_cast<std::size_t>(near + 2)];
        }
    double squares = 0;
    for (const double value : smooth)
        squares += value * value;
    const double threshold = 0.5 * std::sqrt(squares / static_cast<double>(smooth.size()));
    std::size_t first = 0, end = path.size();
    while (first < end && smooth[first] <= threshold)
        ++first;
    while (end > first && smooth[end - 1] <= threshold)
        --end;
    double most = 0;
    for (std::size_t at = first; at < end; ++at)
        most = std::max(most, local[path[at]]);
    for (std::size_t at = first; at < end; ++at)
        out.push_back({strength.seconds_at(path[at]), most > 0 ? std::max(0.0, local[path[at]]) / most : 0.0});
    return out;
}

}  // namespace mlibs::signal
