// Loudness in LUFS (ITU-R BS.1770-4): each channel K-weighted (a high shelf, then a high pass, their
// coefficients for any rate as libebur128 derives them from the analogue prototypes), mean squares
// over windows, summed over the channels.
module mlibs.signal;

import std;
import mlibs.math;

namespace mlibs::signal {

namespace {

namespace det = mlibs::math::det;

constexpr double ln10 = 2.302585092994045684;

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;  // transposed direct form II
    double step(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

double tan_of(double x) {
    return det::sin(x) / det::cos(x);
}

// BS.1770's two stages at `rate`.
std::array<Biquad, 2> k_weighting(double rate) {
    std::array<Biquad, 2> out;
    {
        const double f0 = 1681.974450955533, gain = 3.999843853973347, q = 0.7071752369554196;
        const double k = tan_of(det::pi * f0 / rate);
        const double vh = det::pow(10.0, gain / 20.0), vb = det::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        out[0] = {(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                  2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
    }
    {
        const double f0 = 38.13547087602444, q = 0.5003270373238773;
        const double k = tan_of(det::pi * f0 / rate);
        const double a0 = 1.0 + k / q + k * k;
        out[1] = {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
    }
    return out;
}

// The running sums of each frame's K-weighted squares, the channels added: sums[i] over frames < i.
std::vector<double> weighted_squares(const Audio& audio) {
    const std::size_t frames = audio.frames();
    const auto channels = static_cast<std::size_t>(audio.channels);
    std::vector<double> squares(frames, 0.0);
    for (std::size_t channel = 0; channel < channels; ++channel) {
        auto stages = k_weighting(audio.rate);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double y = stages[1].step(stages[0].step(static_cast<double>(audio.samples[frame * channels + channel])));
            squares[frame] += y * y;
        }
    }
    std::vector<double> sums(frames + 1, 0.0);
    for (std::size_t frame = 0; frame < frames; ++frame)
        sums[frame + 1] = sums[frame] + squares[frame];
    return sums;
}

double lufs(double mean_square) {
    if (!(mean_square > 0))
        return -std::numeric_limits<double>::infinity();
    return -0.691 + 10.0 * det::log(mean_square) / ln10;
}

bool usable(const Audio& audio) {
    return audio.rate > 0 && audio.channels > 0 && audio.frames() > 0;
}

// Each window's K-weighted mean square (the channels added), every step.
std::vector<double> powers(const Audio& audio, double window_seconds, double step_seconds) {
    std::vector<double> out;
    const std::vector<double> sums = weighted_squares(audio);
    const auto window = static_cast<std::size_t>(window_seconds * audio.rate + 0.5);
    const std::size_t frames = audio.frames();
    if (window == 0 || window > frames)
        return out;
    for (std::size_t index = 0;; ++index) {
        const auto from = static_cast<std::size_t>(static_cast<double>(index) * step_seconds * audio.rate + 0.5);
        if (from + window > frames)
            break;
        out.push_back((sums[from + window] - sums[from]) / static_cast<double>(window));
    }
    return out;
}

}  // namespace

Envelope loudness(const Audio& audio, double window_seconds, double step_seconds) {
    Envelope out;
    if (!usable(audio) || !(window_seconds > 0) || !(step_seconds > 0))
        return out;
    out.rate = 1.0 / step_seconds;
    out.start = window_seconds / 2;
    for (const double power : powers(audio, window_seconds, step_seconds))
        out.values.push_back(lufs(power));
    return out;
}

double integrated_loudness(const Audio& audio) {
    if (!usable(audio))
        return -std::numeric_limits<double>::infinity();
    const std::vector<double> blocks = powers(audio, 0.4, 0.1);
    // The mean of the blocks louder than `gate` LUFS.
    const auto mean_above = [&](double gate) {
        double sum = 0;
        std::size_t count = 0;
        for (const double block : blocks)
            if (lufs(block) > gate)
                sum += block, ++count;
        return count ? sum / static_cast<double>(count) : 0.0;
    };
    const double absolute = mean_above(-70.0);
    if (!(absolute > 0))
        return -std::numeric_limits<double>::infinity();
    return lufs(mean_above(lufs(absolute) - 10.0));
}

std::vector<float> peaks(const Audio& audio) {
    std::vector<float> out(audio.frames(), 0.0f);
    if (!usable(audio)) return out;
    // Between two samples the signal is their neighbours' sincs added up: twelve of them, eased out by a raised cosine.
    constexpr std::ptrdiff_t around = 6;
    constexpr std::size_t places = 3;
    static const auto weights = [] {
        std::array<std::array<float, 2 * around>, places> made{};
        for (std::size_t place = 0; place < places; ++place) {
            std::array<double, 2 * around> exact{};
            double whole = 0;
            for (std::ptrdiff_t near = 0; near < 2 * around; ++near) {
                const double off = static_cast<double>(near - (around - 1)) - static_cast<double>(place + 1) / static_cast<double>(places + 1);
                const double eased = 0.5 + 0.5 * det::cos(det::pi * off / static_cast<double>(around));
                whole += exact[static_cast<std::size_t>(near)] = det::sin(det::pi * off) / (det::pi * off) * eased;
            }
            for (std::size_t near = 0; near < exact.size(); ++near) made[place][near] = static_cast<float>(exact[near] / whole);
        }
        return made;
    }();
    const auto channels = static_cast<std::ptrdiff_t>(audio.channels), frames = static_cast<std::ptrdiff_t>(out.size());
    for (std::ptrdiff_t frame = 0; frame < frames; ++frame) {
        float farthest = 0;
        for (std::ptrdiff_t channel = 0; channel < channels; ++channel) {
            const auto sample = [&](std::ptrdiff_t at) { return at < 0 || at >= frames ? 0.0f : audio.samples[static_cast<std::size_t>(at * channels + channel)]; };
            farthest = std::max(farthest, std::abs(sample(frame)));
            for (const auto& weight : weights) {
                float between = 0;
                for (std::ptrdiff_t near = 0; near < 2 * around; ++near) between += weight[static_cast<std::size_t>(near)] * sample(frame + near - (around - 1));
                farthest = std::max(farthest, std::abs(between));
            }
        }
        out[static_cast<std::size_t>(frame)] = farthest;
    }
    return out;
}

float true_peak(const Audio& audio) {
    const std::vector<float> each = peaks(audio);
    return each.empty() ? 0.0f : std::ranges::max(each);
}

}  // namespace mlibs::signal
