// mlibs.signal: the transforms against the sums they stand for; loudness against BS.1770's
// reference figures (a 997 Hz sine at full scale in one channel is −3.01 LUFS; EBU Tech 3341's
// −23 dBFS stereo sine is −23 LUFS); onsets, tempo and beats of sounds made here whose notes and
// beats are known; and the analysis of one sound pinned by a digest of its bits (the same under
// every compiler and platform the package builds for).
import std;
import mcpplibs.mtest;
import mlibs.signal;
import mlibs.hash;
import mlibs.math;

using namespace mcpplibs::mtest;
namespace sound = mlibs::signal;
namespace det = mlibs::math::det;

namespace {

constexpr double pi = 3.14159265358979311600;

// A sine of `amplitude` at `hz` for `seconds`, interleaved into `channels` alike.
std::vector<float> sine(double hz, double amplitude, double seconds, double rate, int channels = 1) {
    const auto frames = static_cast<std::size_t>(seconds * rate);
    std::vector<float> out(frames * static_cast<std::size_t>(channels));
    for (std::size_t frame = 0; frame < frames; ++frame)
        for (int channel = 0; channel < channels; ++channel)
            out[frame * static_cast<std::size_t>(channels) + static_cast<std::size_t>(channel)] =
                static_cast<float>(amplitude * std::sin(2 * pi * hz * static_cast<double>(frame) / rate));
    return out;
}

// Plucked notes: each at its time a decaying tone with a noisy attack (a fixed sequence of noise),
// over a quiet hum faded in, at 44.1 kHz; made with det's functions, so the same samples everywhere.
std::vector<float> plucks(std::span<const double> times, double seconds, std::span<const double> gains = {}, double rate = 44100) {
    std::vector<float> out(static_cast<std::size_t>(seconds * rate));
    std::uint32_t state = 12345;
    const auto noise = [&] {
        state = state * 1664525u + 1013904223u;
        return static_cast<double>(state >> 8) / 8388608.0 - 1.0;
    };
    for (std::size_t at = 0; at < out.size(); ++at)
        out[at] = static_cast<float>(0.01 * std::min(1.0, static_cast<double>(at) / (0.3 * rate)) * det::sin(2 * pi * 110 * static_cast<double>(at) / rate));
    int note = 0;
    for (std::size_t index = 0; index < times.size(); ++index) {
        const double time = times[index], gain = index < gains.size() ? gains[index] : 1.0;
        const double hz = 220.0 * det::pow(2.0, static_cast<double>((note++ * 5) % 12) / 12.0);
        const auto first = static_cast<std::size_t>(time * rate);
        for (std::size_t at = first; at < out.size() && at < first + static_cast<std::size_t>(1.5 * rate); ++at) {
            const double t = static_cast<double>(at - first) / rate;
            const double attack = t < 0.005 ? noise() * (1 - t / 0.005) : 0.0;
            out[at] += static_cast<float>(gain * (0.5 * det::exp(-t * 8) * det::sin(2 * pi * hz * t) + 0.3 * attack));
        }
    }
    return out;
}

// How many of `found` lie within `window` seconds of one of `wanted`, each matched once.
std::size_t matched(std::span<const sound::Event> found, std::span<const double> wanted, double window) {
    std::vector<bool> used(wanted.size(), false);
    std::size_t count = 0;
    for (const auto& event : found)
        for (std::size_t at = 0; at < wanted.size(); ++at)
            if (!used[at] && std::abs(event.seconds - wanted[at]) <= window) {
                used[at] = true, ++count;
                break;
            }
    return count;
}

}  // namespace

static UTest transforms{
    "signal.fft", [] {
        "rfft and fft are the discrete Fourier sums; irfft and the inverse give the values back"_test = [] {
            for (const std::size_t size : {1u, 2u, 7u, 16u, 45u, 1000u}) {
                std::vector<double> values(size);
                for (std::size_t at = 0; at < size; ++at)
                    values[at] = std::sin(0.37 * static_cast<double>(at * at % 97)) + 0.25;
                const auto bins = sound::rfft(values);
                expect(eq(bins.size(), size / 2 + 1));
                double worst = 0;
                for (std::size_t bin = 0; bin < bins.size(); ++bin) {
                    std::complex<double> sum = 0;
                    for (std::size_t at = 0; at < size; ++at)
                        sum += values[at] * std::polar(1.0, -2 * pi * static_cast<double>(bin * at % size) / static_cast<double>(size));
                    worst = std::max(worst, std::abs(sum - bins[bin]));
                }
                std::vector<double> back(size);
                sound::irfft(bins, back);
                std::vector<std::complex<double>> complex(values.begin(), values.end());
                sound::fft(complex);
                sound::fft(complex, true);
                for (std::size_t at = 0; at < size; ++at)
                    worst = std::max({worst, std::abs(back[at] - values[at]), std::abs(complex[at] - values[at])});
                expect(worst < 1e-9) << std::format("size {}: off by {}", size, worst);
            }
        };
    }};

static UTest loudness{
    "signal.loudness", [] {
        "BS.1770's figures: a full-scale 997 Hz sine in one channel is −3.01 LUFS, at 48 and 44.1 kHz"_test = [] {
            for (const double rate : {48000.0, 44100.0}) {
                const auto samples = sine(997, 1.0, 10, rate);
                const sound::Audio audio{samples, rate, 1};
                const double integrated = sound::integrated_loudness(audio);
                expect(std::abs(integrated + 3.01) < 0.02) << std::format("{} Hz: {} LUFS", rate, integrated);
                const auto momentary = sound::loudness(audio);
                expect(momentary.values.size() == 97 && std::abs(momentary.values[50] + 3.01) < 0.02);
                expect(std::abs(momentary.seconds_at(0) - 0.2) < 1e-12 && std::abs(momentary.seconds_at(1) - 0.3) < 1e-12);
            }
        };
        "EBU Tech 3341, case 1: a 1 kHz sine at −23 dBFS in both channels is −23 LUFS"_test = [] {
            const auto samples = sine(1000, std::pow(10.0, -23.0 / 20.0), 20, 48000, 2);
            const double integrated = sound::integrated_loudness({samples, 48000, 2});
            expect(std::abs(integrated + 23.0) < 0.1) << std::format("{} LUFS", integrated);
        };
        "the gates: a loud half and a silent one measure as the loud half, the silence left out by the gates"_test = [] {
            auto samples = sine(997, 0.5, 10, 48000);
            std::fill(samples.begin() + static_cast<std::ptrdiff_t>(samples.size() / 2), samples.end(), 0.0f);
            const auto half = std::span<const float>(samples).first(samples.size() / 2);
            const double whole = sound::integrated_loudness({samples, 48000, 1});
            const double loud = sound::integrated_loudness({half, 48000, 1});
            // Ungated, the silent blocks would halve the mean power (−3 LU); the gates keep the loud blocks
            // and the three that straddle the edge.
            double power = 0;
            const auto blocks = sound::loudness({samples, 48000, 1});
            for (const double block : blocks.values)
                power += std::isinf(block) ? 0.0 : std::pow(10.0, (block + 0.691) / 10);
            const double ungated = -0.691 + 10 * std::log10(power / static_cast<double>(blocks.values.size()));
            std::println("  gated {:.3f}, the loud half alone {:.3f}, ungated {:.3f} LUFS", whole, loud, ungated);
            expect(std::abs(whole - loud) < 0.2 && whole - ungated > 2.5);
            const std::vector<float> quiet(48000, 0.0f);
            expect(std::isinf(sound::integrated_loudness({quiet, 48000, 1})));
            // A quarter of the rate, an eighth of a turn on: no sample is past 0.707, what is heard goes to 1 (EBU Tech 3341, case 15 on).
            std::vector<float> between(2 * 4800);
            for (std::size_t at = 0; at < 4800; ++at) between[2 * at + 1] = 0.5f * (between[2 * at] = static_cast<float>(std::sin(std::numbers::pi * (0.5 * static_cast<double>(at) + 0.25))));
            const float highest = sound::true_peak({between, 48000, 2});
            expect(std::abs(highest - 1.0f) < 0.03f) << highest;
            expect(std::ranges::max(between) < 0.71f && sound::peaks({between, 48000, 2}).size() == 4800u && sound::true_peak({quiet, 48000, 1}) == 0.0f);
            expect(sound::loudness({}).values.empty());
        };
    }};

static UTest events{
    "signal.events", [] {
        "onsets: every note of a sound made here within 20 ms, nothing else"_test = [] {
            std::vector<double> times;
            for (double time = 0.5; time < 9.5; time += 0.29 + 0.11 * std::sin(time * 3))
                times.push_back(time);
            const auto samples = plucks(times, 10);
            const auto strength = sound::onset_strength({samples, 44100, 1});
            expect(eq(strength.values.size(), std::size_t{1001}) && eq(strength.rate, 100.0));
            const auto found = sound::onsets(strength);
            const std::size_t hits = matched(found, times, 0.02);
            std::println("  {} notes, {} onsets, {} within 20 ms", times.size(), found.size(), hits);
            expect(eq(hits, times.size()) && eq(found.size(), times.size()));
            expect(std::ranges::all_of(found, [](const sound::Event& event) { return event.strength > 0 && event.strength <= 1; }));
        };
        "tempo and beats of a steady pulse with softer eighths between: the tempo within 1 %, every beat within 30 ms"_test = [] {
            for (const double bpm : {96.0, 129.0, 152.0}) {
                const double period = 60 / bpm;
                std::vector<double> notes, gains, wanted;
                for (double time = 0.3; time < 19.5; time += period) {
                    notes.push_back(time), gains.push_back(1.0), wanted.push_back(time);
                    notes.push_back(time + period / 2), gains.push_back(0.4);
                }
                const auto samples = plucks(notes, 20, gains);
                const auto heard = sound::analyze({samples, 44100, 1});
                std::erase_if(wanted, [](double time) { return time < 5; });  // as beat evaluation does: from 5 s
                std::vector<sound::Event> late;
                std::ranges::copy_if(heard.beats, std::back_inserter(late), [](const sound::Event& beat) { return beat.seconds >= 5; });
                const std::size_t hits = matched(late, wanted, 0.03);
                std::println("  {} bpm: tempo {:.2f} (confidence {:.2f}), {} of {} beats within 30 ms, {} beats from 5 s", bpm, heard.tempo.bpm,
                             heard.tempo.confidence, hits, wanted.size(), late.size());
                expect(std::abs(heard.tempo.bpm - bpm) < bpm * 0.01);
                expect(eq(hits, wanted.size()) && eq(late.size(), wanted.size()));
            }
        };
        "nothing to hear: no samples, no rate, silence"_test = [] {
            expect(sound::onset_strength({}).values.empty());
            const std::vector<float> quiet(44100, 0.0f);
            const auto heard = sound::analyze({quiet, 44100, 1});
            expect(heard.onsets.empty() && heard.beats.empty() && eq(heard.tempo.bpm, 0.0));
            expect(sound::analyze({quiet, 0, 1}).strength.values.empty());
        };
    }};

static UTest determinism{
    "signal.determinism", [] {
        "one sound's analysis: the same bits twice, and the digest pinned for every compiler and platform"_test = [] {
            std::vector<double> notes;
            for (double time = 0.25; time < 7.5; time += 0.41)
                notes.push_back(time);
            const auto samples = plucks(notes, 8);
            const auto digest = [&] {
                const auto heard = sound::analyze({samples, 44100, 1});
                mlibs::hash::Fnv1a hash;
                for (const double value : heard.strength.values)
                    hash.f64(value);
                for (const auto& event : heard.onsets)
                    hash.f64(event.seconds).f64(event.strength);
                hash.f64(heard.tempo.bpm).f64(heard.tempo.confidence);
                for (const auto& event : heard.beats)
                    hash.f64(event.seconds).f64(event.strength);
                for (const double value : heard.loudness.values)
                    hash.f64(value);
                hash.f64(heard.integrated);
                return hash.value();
            };
            const std::uint64_t first = digest();
            expect(eq(first, digest()));
            std::println("  digest {:016x}", first);
            // GCC 16 and LLVM 23 on x86-64, and wasm32 under node, alike.
            expect(eq(first, std::uint64_t{0xb15a416dbeb8cac0}));
        };

        "a WAV file written and read back: 16-bit to the nearest level, 32-bit float exactly, every channel kept"_test = [] {
            const std::vector<float> stereo{0.0f, 0.5f, -0.25f, 1.0f, 0.75f, -1.0f};
            const auto floats = sound::read_wav(sound::write_wav(stereo, 48000, 2, true));
            expect(fatal(floats.has_value())) << (floats ? "" : floats.error());
            expect(floats->samples == stereo && floats->rate == 48000 && floats->channels == 2);
            expect(eq(floats->audio().frames(), std::size_t{3}));
            const auto shorts = sound::read_wav(sound::write_wav(stereo, 44100, 2));
            expect(fatal(shorts.has_value()));
            bool near = shorts->samples.size() == stereo.size();
            for (std::size_t index = 0; near && index < stereo.size(); ++index) near = std::abs(shorts->samples[index] - stereo[index]) <= 1.0f / 32767.0f;
            expect(near) << "within one level of 16 bits";
            const std::array<std::byte, 4> not_wav{std::byte{'R'}, std::byte{'I'}, std::byte{'F'}, std::byte{'X'}};
            expect(!sound::read_wav(not_wav).has_value());
        };
    }};
