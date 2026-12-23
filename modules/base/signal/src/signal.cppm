// mlibs.signal — what a sound says over time: when its notes start (onsets), its beat and tempo,
// how loud it is (ITU-R BS.1770); the Fourier transforms under them (pocketfft); and WAV files,
// the samples read in and written out.
//
//     const mlibs::signal::Audio audio{samples, 44100, 2};      // interleaved, any rate
//     const auto heard = mlibs::signal::analyze(audio);
//     for (const auto& beat : heard.beats) marker(beat.seconds, beat.strength);
//     heard.tempo.bpm;                                            // 129.0
//
// Every result is a function of the samples alone, computed with the same bits on every platform:
// the transforms are pocketfft's (twiddles exact everywhere, built without contraction), the
// elementary functions are mlibs::math::det's, and nothing here contracts or reorders arithmetic.
//
// How: a spectrogram at 100 frames a second (a Hann window of about 46 ms), its magnitudes through
// a filterbank of twelve bands an octave and compressed by a logarithm; the onset strength is each
// band's rise over the previous frame's largest neighbour (SuperFlux: a vibrato's slide is not a
// new note), summed. Onsets are its peaks above the local mean. The beat is followed on the pulse:
// that strength and its bass's (below 200 Hz) four times over, since the beat is where the low
// notes fall rather than every accent. The tempo is the period whose autocorrelation, at it and its
// first three multiples (by FFT), is greatest, weighted toward 120 a minute an octave either way;
// the beats are the best path through the pulse at that period, a step off it paid for by the
// square of its logarithm (dynamic programming, Ellis 2007). Loudness is K-weighted mean square in
// LUFS.
export module mlibs.signal;

import std;

export namespace mlibs::signal {

// ── transforms ─────────────────────────────────────────────────────────────

// The spectrum of real values: values.size() / 2 + 1 bins, e^(−2πikn/N), unscaled. `bins` must hold
// that many; nothing is done for no values.
void rfft(std::span<const double> values, std::span<std::complex<double>> bins);
[[nodiscard]] std::vector<std::complex<double>> rfft(std::span<const double> values);
// The values again from their bins (values.size() / 2 + 1 of them): rfft's inverse, divided by N.
void irfft(std::span<const std::complex<double>> bins, std::span<double> values);
// In place: forward (e^(−2πikn/N), unscaled) or inverse (e^(+2πikn/N), divided by N).
void fft(std::span<std::complex<double>> values, bool inverse = false);

// ── what is analysed ───────────────────────────────────────────────────────

// Samples, interleaved when there are several channels, at `rate` a second. A view: the caller
// keeps the samples.
struct Audio {
    std::span<const float> samples;
    double rate = 0;
    int channels = 1;

    [[nodiscard]] std::size_t frames() const noexcept {
        return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0;
    }
    [[nodiscard]] double seconds() const noexcept {
        return rate > 0 ? static_cast<double>(frames()) / rate : 0;
    }
};

// Samples as a WAV file holds them: interleaved, every channel kept.
struct Pcm {
    std::vector<float> samples;
    std::int32_t rate = 0;
    int channels = 1;
    [[nodiscard]] Audio audio() const noexcept { return {samples, static_cast<double>(rate), channels}; }
};
// A WAV file's samples: 8-, 16-, 24-bit PCM or 32-bit float (WAVE_FORMAT_EXTENSIBLE too), each channel kept, in
// −1…1. Error: what is wrong, where.
[[nodiscard]] std::expected<Pcm, std::string> read_wav(std::span<const std::byte> file);
// Interleaved samples as a WAV file: 16-bit PCM (clipped, rounded to the nearest level) or 32-bit float.
[[nodiscard]] std::vector<std::byte> write_wav(std::span<const float> interleaved, std::int32_t rate, int channels, bool float32 = false);

// A quantity over time: values[k] at start + k / rate seconds.
struct Envelope {
    double rate = 0;
    double start = 0;
    std::vector<double> values;

    [[nodiscard]] double seconds_at(std::size_t index) const noexcept {
        return start + static_cast<double>(index) / rate;
    }
};

// A moment: an onset or a beat, at `seconds`, `strength` in (0, 1] relative to the strongest of its
// kind in the same sound.
struct Event {
    double seconds = 0;
    double strength = 0;
    friend bool operator==(const Event&, const Event&) = default;
};

struct Tempo {
    double bpm = 0;         // 0: no pulse found
    double confidence = 0;  // 0…1: how far the chosen period's autocorrelation stands above the rest
};

// The spectrogram's settings (the defaults are what the rest is tuned for).
struct Spectral {
    double frames_per_second = 100;
    double lowest_hz = 30, highest_hz = 16000;
    int bands_per_octave = 12;
};

// ── onsets, tempo, beats ───────────────────────────────────────────────────

// How strongly something starts at each frame (the channels mixed to one): its rate is
// frames_per_second, its first value at 0 s.
[[nodiscard]] Envelope onset_strength(const Audio& audio, const Spectral& spectral = {});
// What the beat is followed on: the onset strength and that of the bass (the bands centred at or
// below bass_hz) weighted bass_weight times, in the strength's standard deviations — the beat is
// where the low notes and the kick fall, not every strum's accent.
inline constexpr double bass_hz = 200, bass_weight = 4;
[[nodiscard]] Envelope pulse_strength(const Audio& audio, const Spectral& spectral = {});
// Its peaks that stand above their neighbourhood: a note's start, a drum's hit. At least 30 ms apart.
[[nodiscard]] std::vector<Event> onsets(const Envelope& strength);
// The pulse: the period between 30 and 300 beats a minute that best repeats the strength (best with
// pulse_strength's).
[[nodiscard]] Tempo tempo(const Envelope& strength);
// Beats at that tempo, or at `bpm`: as regular as the music allows and on its strongest onsets (of
// pulse_strength's for music).
[[nodiscard]] std::vector<Event> beats(const Envelope& strength);
[[nodiscard]] std::vector<Event> beats(const Envelope& strength, double bpm);

// ── loudness ───────────────────────────────────────────────────────────────

// K-weighted loudness in LUFS (ITU-R BS.1770-4; the channels' mean squares summed, each weighted 1):
// of each `window_seconds` (0.4: momentary; 3: short-term) every `step_seconds`, each value at its
// window's middle. Silence is −∞.
[[nodiscard]] Envelope loudness(const Audio& audio, double window_seconds = 0.4, double step_seconds = 0.1);
// The programme's loudness: 400 ms blocks, 75 % overlapped, gated at −70 LUFS and then 10 LU below
// their mean (BS.1770-4 §2.8). −∞ for silence.
[[nodiscard]] double integrated_loudness(const Audio& audio);
// How far each frame goes from nothing, its channels' farthest: at it, or between it and the next, where what is heard
// may go beyond every sample (BS.1770-4 annex 2: four places a sample). 1 is full scale.
[[nodiscard]] std::vector<float> peaks(const Audio& audio);
// The farthest of them, the true peak: 20 log10 of it is in dBTP. 0 for silence.
[[nodiscard]] float true_peak(const Audio& audio);

// ── all of it ──────────────────────────────────────────────────────────────

struct Analysis {
    Envelope strength;  // onset_strength's
    Envelope pulse;     // pulse_strength's: the tempo's and the beats'
    std::vector<Event> onsets;
    Tempo tempo;
    std::vector<Event> beats;
    Envelope loudness;  // momentary
    double integrated = 0;
};
[[nodiscard]] Analysis analyze(const Audio& audio, const Spectral& spectral = {});

}  // namespace mlibs::signal

namespace mlibs::signal {
// Both envelopes from one spectrogram: all the bands', and those centred at or below `low_hz`.
std::pair<Envelope, Envelope> onset_strengths(const Audio& audio, const Spectral& spectral, double low_hz);
Envelope pulse_strength(const Envelope& strength, const Envelope& bass);
}  // namespace mlibs::signal
