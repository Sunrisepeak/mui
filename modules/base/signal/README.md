# mlibs.signal

What a sound says over time: onsets, beats and tempo, loudness, the FFTs under them, and WAV files. Label: **preview**.

```cpp
import mlibs.signal;
namespace sound = mlibs::signal;

const sound::Audio audio{samples, 44100, 2};          // interleaved, any rate, any channels
const auto heard = sound::analyze(audio);
for (const auto& beat : heard.beats) marker(beat.seconds, beat.strength);   // strength in (0, 1]
heard.tempo.bpm;                                       // with its confidence
heard.loudness;                                        // momentary LUFS every 100 ms; heard.integrated
```

- The same samples give the same bits on every platform (pocketfft, `mlibs::math::det`).
- Parts alone: `onsets`, `tempo`, `beats`, `loudness`, `integrated_loudness`, `rfft`, `irfft`, `fft`, `read_wav`, `write_wav`.
- Beats and onsets are level with librosa's on 120 GuitarSet recordings, the beats ahead by a ninth <!-- claim:mlibs.signal.beats -->.
- Limits: one tempo a sound; no bar or downbeat; off-beat accents can shift the beat's phase.

A library with no catalog: an agent reads its events through the program that imported the sound. Details: [sound analysis](../../mlibs/docs/signal.md). Test: `mcpp test -p mlibs.signal`.
