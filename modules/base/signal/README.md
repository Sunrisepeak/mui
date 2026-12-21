# mlibs.signal

What a sound says over time, for every program of the repository: when its notes start (onsets), its beat and tempo, how loud it is (ITU-R BS.1770), and the Fourier transforms under them; and WAV files, the samples read in (8-, 16-, 24-bit PCM, 32-bit float, every channel kept) and written out (`read_wav`, `write_wav`: meng.audio's recordings and Meng Studio's sound imports read with the one reader). A timeline's markers and a game's response to its music read the same analysis. Every result is a function of the samples alone, with the same bits on every platform: the transforms are pocketfft's (mwrap's collection, its twiddles exact everywhere, built without contraction), the elementary functions `mlibs::math::det`'s, and nothing here contracts floating point.

```cpp
import mlibs.signal;
namespace sound = mlibs::signal;

const sound::Audio audio{samples, 44100, 2};          // interleaved, any rate, any channels
const auto heard = sound::analyze(audio);
for (const auto& beat : heard.beats) marker(beat.seconds, beat.strength);   // strength in (0, 1]
heard.tempo.bpm;                                       // 129.0, its confidence beside
heard.onsets;                                          // each note's start, the same way
heard.loudness;                                        // momentary LUFS every 100 ms; heard.integrated
```

L0 is `analyze`. L1 is each part alone: `onset_strength`, `onsets`, `pulse_strength`, `tempo`, `beats` (at the tempo found or a given one), `loudness` (any window and step: 0.4 s momentary, 3 s short-term) and `integrated_loudness`. Under them `rfft`, `irfft` and `fft` (double precision) are the repository's FFT (lint `owner`).

How it hears:
- **Onsets.** A spectrogram at 100 frames a second (Hann, about 46 ms), its magnitudes through twelve bands an octave from 30 Hz to 16 kHz and compressed by a logarithm. The onset strength is each band's rise over the previous frame's largest neighbour, summed (SuperFlux, Böck and Widmer 2013): a vibrato's slide is not a new note. Onsets are its peaks above their neighbourhood's mean, at least 30 ms apart.
- **The pulse.** The beat is followed on the onset strength and that of the bass — the bands centred at or below 200 Hz — four times over, both in the strength's standard deviations: the beat is where the low notes and the kick fall, not every accent; a line with no bass keeps its weak bass weak. On GuitarSet's accompaniments (below) that took the beats' F-measure from 0.54 to 0.61, its solos unchanged (0.53).
- **Tempo.** The pulse's autocorrelation (by FFT) at a period and its first three multiples, the k-th weighted 1/k: the beat's period gathers all four, two thirds of it (a triplet feel) only every other one. Weighted toward 120 a minute, an octave either way; the peak refined between frames.
- **Beats.** The best path through the pulse at that period, a step off it paid for by the square of its logarithm (dynamic programming, Ellis 2007, as librosa does it); the weak beats at either end dropped.
- **Loudness.** K-weighting for any rate (the analogue prototypes' coefficients, as libebur128 derives them), mean squares summed over the channels; integrated loudness gated at −70 LUFS and 10 LU below the mean (BS.1770-4).

## Against the field

On 120 recordings of GuitarSet (Xi et al., ISMIR 2018; CC BY 4.0; solo guitar played to a click — the beats annotated are the click's, the onsets every string's notes from a hexaphonic pickup; every third excerpt by name, sixty accompaniments and sixty solos), scored as MIREX and mir_eval score, beside librosa 0.11 at its defaults (`tests/bench/competitors`: `omui-bench-beats` and `py/beats.py`; the lead ledger's `signal.beats.guitarset.f_measure` and `signal.onsets.guitarset.f_measure`). The pulse's defaults (200 Hz, four times, four multiples) were chosen among a few on the accompaniments and checked on the solos, where the first choice (each part in its own deviations) had made the beats worse and was dropped.

| | mlibs.signal | librosa 0.11 | |
|---|---|---|---|
| beats, mean F-measure | 0.571 | 0.514 | 1.11×, par |
| onsets, mean F-measure | 0.746 | 0.726 | 1.03×, par |
| tempo within 4 % | 68 % | 60 % | |
| seconds of sound a second | about 700 | about 190 | one thread each |

Beats level with librosa's on this corpus, ahead of it by a ninth <!-- claim:mlibs.signal.beats -->. The ledger's rule for ahead is 1.2×: the gap that remains is the beat's phase in off-beat accompaniments and the metrical level of triplet feels (a tempo a third off), both where librosa fails too.

## Agent surface

A library: a sound's events are data (times in seconds, strengths, LUFS). An agent reads them through the catalog of the program that imported the sound (mstudio's assets put beats and onsets on the timeline as markers).

## State

Preview. Done:
- The transforms equal the discrete Fourier sums within 1e-9 (sizes 1 to 1000, prime ones too), and come back through their inverses.
- Loudness at BS.1770's figures: a full-scale 997 Hz sine in one channel −3.01 LUFS at 48 and 44.1 kHz; EBU Tech 3341's case 1 (a −23 dBFS 1 kHz sine in both channels) −23 LUFS; the gates leave silence out.
- Onsets, tempo and beats of sounds made in the test with known notes: every note within 20 ms and nothing else; 96, 129 and 152 a minute within 1 %, every beat within 30 ms.
- One sound's whole analysis hashed: the same digest under gcc 16.1 and llvm 23.1.3 on x86-64 and on wasm32 under node.

Known limits: one tempo a sound (a piece that speeds up is followed by the beats' path, not by the tempo); the bar and its downbeat are not found; the beat's phase in music whose accents fall off the beat (bossa nova's comping) is still often half a beat off, as it is for librosa.

Run `mcpp test -p mlibs.signal`.
