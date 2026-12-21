// The onset strength (a log-filtered spectrogram's rises, SuperFlux) and its peaks.
module mlibs.signal;

import std;
import mlibs.math;

namespace mlibs::signal {

namespace {

namespace det = mlibs::math::det;

// The channels mixed to one, as doubles.
std::vector<double> mono(const Audio& audio) {
    const std::size_t frames = audio.frames();
    std::vector<double> out(frames);
    if (audio.channels <= 0)
        return out;
    const auto channels = static_cast<std::size_t>(audio.channels);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        double sum = 0;
        for (std::size_t channel = 0; channel < channels; ++channel)
            sum += static_cast<double>(audio.samples[frame * channels + channel]);
        out[frame] = sum / static_cast<double>(channels);
    }
    return out;
}

// The power of two nearest `wanted` (at least 64).
std::size_t nearest_power_of_two(double wanted) {
    std::size_t size = 64;
    while (static_cast<double>(size * 2) - wanted < wanted - static_cast<double>(size))
        size *= 2;
    return size;
}

// A triangle over bins [left, right], 1 at `center`, its weights summing to 1.
struct Band {
    std::size_t first = 0;
    double hz = 0;  // its centre's
    std::vector<double> weights;
};

// Bands `bands_per_octave` an octave from `lowest` to `highest` Hz over the bins of a frame of
// `size` at `rate`: the frequencies a step apart turned into bins, the bins kept once each, a
// triangle from each kept bin's neighbour below to its neighbour above.
std::vector<Band> filterbank(std::size_t size, double rate, const Spectral& spectral) {
    const std::size_t last_bin = size / 2;
    std::vector<std::size_t> bins;
    const double step = 1.0 / static_cast<double>(spectral.bands_per_octave);
    for (int index = -1;; ++index) {
        const double hz = spectral.lowest_hz * det::pow(2.0, static_cast<double>(index) * step);
        if (hz > spectral.highest_hz * det::pow(2.0, step) || hz >= rate / 2)
            break;
        const auto bin = static_cast<std::size_t>(
            std::min<double>(static_cast<double>(last_bin), hz * static_cast<double>(size) / rate + 0.5));
        if (bins.empty() || bin != bins.back())
            bins.push_back(bin);
    }
    std::vector<Band> out;
    for (std::size_t at = 1; at + 1 < bins.size(); ++at) {
        const std::size_t left = bins[at - 1], center = bins[at], right = bins[at + 1];
        Band band;
        band.first = left;
        band.hz = static_cast<double>(center) * rate / static_cast<double>(size);
        double total = 0;
        for (std::size_t bin = left; bin <= right; ++bin) {
            double weight = 0;
            if (bin < center)
                weight = static_cast<double>(bin - left) / static_cast<double>(center - left);
            else if (bin == center)
                weight = 1;
            else
                weight = static_cast<double>(right - bin) / static_cast<double>(right - center);
            band.weights.push_back(weight);
            total += weight;
        }
        for (double& weight : band.weights)
            weight /= total;
        out.push_back(std::move(band));
    }
    return out;
}

}  // namespace

// The onset strength of all the bands, and of those centred at or below `low_hz` (the bass: where
// the beat is).
std::pair<Envelope, Envelope> onset_strengths(const Audio& audio, const Spectral& spectral, double low_hz) {
    std::pair<Envelope, Envelope> both;
    Envelope& out = both.first;
    Envelope& low = both.second;
    out.rate = low.rate = spectral.frames_per_second;
    if (!(audio.rate > 0) || !(spectral.frames_per_second > 0) || audio.frames() == 0 ||
        spectral.bands_per_octave <= 0 || !(spectral.lowest_hz > 0) ||
        !(spectral.highest_hz > spectral.lowest_hz))
        return both;
    const std::vector<double> samples = mono(audio);
    const std::size_t size = nearest_power_of_two(audio.rate * 0.0464);
    const std::vector<Band> bands = filterbank(size, audio.rate, spectral);
    if (bands.empty())
        return both;
    // A periodic Hann window; magnitudes scaled so that a full-scale sine's peak is 1.
    std::vector<double> window(size);
    for (std::size_t index = 0; index < size; ++index)
        window[index] = 0.5 - 0.5 * det::cos(det::two_pi * static_cast<double>(index) / static_cast<double>(size));
    const double scale = 4.0 / static_cast<double>(size);
    const double hop = audio.rate / spectral.frames_per_second;
    const auto frames = static_cast<std::size_t>(audio.seconds() * spectral.frames_per_second) + 1;
    std::vector<double> frame(size);
    std::vector<std::complex<double>> bins(size / 2 + 1);
    std::vector<double> previous(bands.size(), 0.0), current(bands.size()), widest(bands.size());
    out.values.resize(frames);
    low.values.resize(frames);
    for (std::size_t index = 0; index < frames; ++index) {
        // The frame centred on its time (zero beyond the sound).
        const auto center = static_cast<std::int64_t>(static_cast<double>(index) * hop + 0.5);
        const std::int64_t from = center - static_cast<std::int64_t>(size / 2);
        for (std::size_t at = 0; at < size; ++at) {
            const std::int64_t sample = from + static_cast<std::int64_t>(at);
            frame[at] = sample >= 0 && sample < static_cast<std::int64_t>(samples.size())
                            ? samples[static_cast<std::size_t>(sample)] * window[at]
                            : 0.0;
        }
        rfft(frame, bins);
        for (std::size_t band = 0; band < bands.size(); ++band) {
            double sum = 0;
            for (std::size_t at = 0; at < bands[band].weights.size(); ++at) {
                // |z| as √(re² + im²): std::abs is hypot, whose last bit each library rounds its own way.
                const std::complex<double> bin = bins[bands[band].first + at];
                sum += std::sqrt(bin.real() * bin.real() + bin.imag() * bin.imag()) * bands[band].weights[at];
            }
            current[band] = det::log(1.0 + 1000.0 * scale * sum);
        }
        // The rise over the previous frame's largest of each band and its two neighbours.
        for (std::size_t band = 0; band < bands.size(); ++band) {
            double most = previous[band];
            if (band > 0)
                most = std::max(most, previous[band - 1]);
            if (band + 1 < bands.size())
                most = std::max(most, previous[band + 1]);
            widest[band] = most;
        }
        double rise = 0, low_rise = 0;
        for (std::size_t band = 0; band < bands.size(); ++band) {
            const double up = std::max(0.0, current[band] - widest[band]);
            rise += up;
            if (bands[band].hz <= low_hz)
                low_rise += up;
        }
        out.values[index] = rise;
        low.values[index] = low_rise;
        std::swap(previous, current);
    }
    return both;
}

Envelope onset_strength(const Audio& audio, const Spectral& spectral) {
    return onset_strengths(audio, spectral, 0).first;
}

Envelope pulse_strength(const Envelope& strength, const Envelope& bass) {
    Envelope out;
    out.rate = strength.rate;
    out.start = strength.start;
    if (strength.values.size() != bass.values.size() || strength.values.size() < 2)
        return out;
    const auto spread = [](const std::vector<double>& values) {
        double mean = 0;
        for (const double value : values)
            mean += value;
        mean /= static_cast<double>(values.size());
        double squares = 0;
        for (const double value : values)
            squares += (value - mean) * (value - mean);
        return std::sqrt(squares / static_cast<double>(values.size()));
    };
    // Both in the onset strength's deviations: a sound with no bass (a solo line) keeps its weak bass
    // weak instead of scaling its noise up to the size of the rest.
    const double all = spread(strength.values);
    out.values.resize(strength.values.size());
    if (!(all > 0))
        return out;
    for (std::size_t at = 0; at < out.values.size(); ++at)
        out.values[at] = (strength.values[at] + bass_weight * bass.values[at]) / all;
    return out;
}

Envelope pulse_strength(const Audio& audio, const Spectral& spectral) {
    const auto [strength, bass] = onset_strengths(audio, spectral, bass_hz);
    return pulse_strength(strength, bass);
}

std::vector<Event> onsets(const Envelope& strength) {
    std::vector<Event> out;
    const std::vector<double>& values = strength.values;
    if (values.empty() || !(strength.rate > 0))
        return out;
    const auto frames_of = [&](double seconds) {
        return static_cast<std::ptrdiff_t>(seconds * strength.rate + 0.5);
    };
    const std::ptrdiff_t around = std::max<std::ptrdiff_t>(1, frames_of(0.03));
    const std::ptrdiff_t before = frames_of(0.10), after = frames_of(0.07);
    const std::ptrdiff_t apart = std::max<std::ptrdiff_t>(1, frames_of(0.03));
    const auto count = static_cast<std::ptrdiff_t>(values.size());
    double total = 0, most = 0;
    for (const double value : values)
        total += value, most = std::max(most, value);
    if (!(most > 0))
        return out;
    // Above the neighbourhood's mean by half the whole sound's mean.
    const double margin = 0.5 * total / static_cast<double>(values.size());
    std::ptrdiff_t last = -apart;
    for (std::ptrdiff_t at = 0; at < count; ++at) {
        const double value = values[static_cast<std::size_t>(at)];
        if (!(value > 0) || at - last < apart)
            continue;
        bool peak = true;
        for (std::ptrdiff_t near = std::max<std::ptrdiff_t>(0, at - around);
             near <= std::min(count - 1, at + around) && peak; ++near)
            peak = values[static_cast<std::size_t>(near)] <= value;
        if (!peak)
            continue;
        double sum = 0;
        const std::ptrdiff_t from = std::max<std::ptrdiff_t>(0, at - before),
                             to = std::min(count - 1, at + after);
        for (std::ptrdiff_t near = from; near <= to; ++near)
            sum += values[static_cast<std::size_t>(near)];
        if (value < sum / static_cast<double>(to - from + 1) + margin)
            continue;
        out.push_back({strength.seconds_at(static_cast<std::size_t>(at)), value / most});
        last = at;
    }
    return out;
}

}  // namespace mlibs::signal
