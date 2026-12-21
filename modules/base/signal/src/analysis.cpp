// All of a sound's analysis at once.
module mlibs.signal;

import std;

namespace mlibs::signal {

Analysis analyze(const Audio& audio, const Spectral& spectral) {
    Analysis out;
    auto [strength, bass] = onset_strengths(audio, spectral, bass_hz);
    out.pulse = pulse_strength(strength, bass);
    out.strength = std::move(strength);
    out.onsets = onsets(out.strength);
    out.tempo = tempo(out.pulse);
    out.beats = beats(out.pulse, out.tempo.bpm);
    out.loudness = loudness(audio);
    out.integrated = integrated_loudness(audio);
    return out;
}

}  // namespace mlibs::signal
