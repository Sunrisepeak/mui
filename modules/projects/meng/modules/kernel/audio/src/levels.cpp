// How loud a mix is and where its energy lies: the peak, the RMS, the integrated loudness
// (mlibs.signal's, ITU-R BS.1770-4) and five bands (Linkwitz–Riley crossovers), with the
// channels' correlation. Offline, for tools and tests; the same numbers everywhere (the
// shared deterministic transcendentals).
module meng.audio;

import std;
import mlibs.math;
import mlibs.signal;
import :dsp;

namespace meng::audio {

namespace {

namespace dm = mlibs::math::det;
using dsp::Biquad;
using dsp::BiquadState;

constexpr double ln10 = 2.302585092994046;

double db(double power) noexcept { return power > 0 ? 10 * dm::log(power) / ln10 : -200.0; }

}  // namespace

Levels levels(std::span<const float> lr, std::int32_t rate_) {
    Levels out;
    const std::size_t frames = lr.size() / 2;
    if (frames == 0) return out;
    const double rate = rate_;
    double sum = 0, ll = 0, rr = 0, lrs = 0;
    for (std::size_t i = 0; i < frames; ++i) {
        const double l = lr[2 * i], r = lr[2 * i + 1];
        sum += l * l + r * r;
        ll += l * l, rr += r * r, lrs += l * r;
    }
    out.peak = peak(lr);
    out.rms = db(sum / static_cast<double>(2 * frames));
    out.correlation = ll > 0 && rr > 0 ? lrs / dm::sqrt(ll * rr) : 1.0;

    if (const double heard = mlibs::signal::integrated_loudness({.samples = lr, .rate = static_cast<double>(rate), .channels = 2}); std::isfinite(heard)) out.loudness = heard;

    // Bands: Linkwitz–Riley (two Butterworths) high- and lowpasses at the crossovers.
    constexpr std::array<double, 6> edges{0, 80, 250, 2000, 6000, 0};
    std::array<double, 5> energy{};
    double total = 0;
    for (std::size_t band = 0; band < 5; ++band) {
        Biquad hp, lp;
        if (edges[band] > 0) hp.set(FilterKind::highpass, edges[band], 0.7071067811865476, rate);
        if (edges[band + 1] > 0) lp.set(FilterKind::lowpass, edges[band + 1], 0.7071067811865476, rate);
        std::array<std::array<BiquadState, 4>, 2> s{};
        double e = 0;
        for (std::size_t i = 0; i < frames; ++i)
            for (std::size_t c = 0; c < 2; ++c) {
                double y = lr[2 * i + c];
                if (edges[band] > 0) y = s[c][1].run(hp, s[c][0].run(hp, y));
                if (edges[band + 1] > 0) y = s[c][3].run(lp, s[c][2].run(lp, y));
                e += y * y;
            }
        energy[band] = e;
        total += e;
    }
    for (std::size_t band = 0; band < 5; ++band) out.bands[band] = total > 0 ? db(energy[band] / total) : -200.0;
    return out;
}

}  // namespace meng::audio
