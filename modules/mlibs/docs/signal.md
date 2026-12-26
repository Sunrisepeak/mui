# Sound analysis

[`mlibs.signal`](../../base/signal) (preview) says what a sound says over time: onsets, beat and tempo, loudness (ITU-R BS.1770), the Fourier transforms under them, and WAV files (8-, 16-, 24-bit PCM and 32-bit float, every channel kept). Every result is a function of the samples alone, with the same bits on every platform: transforms are pocketfft's, built without contraction, and elementary functions `mlibs::math::det`'s.

Levels: `analyze` (L0); each part alone (`onset_strength`, `onsets`, `pulse_strength`, `tempo`, `beats`, `loudness`, `integrated_loudness`; L1); `rfft`, `irfft` and `fft` below.

## How it hears

- **Onsets.** A spectrogram at 100 frames a second (Hann, about 46 ms), magnitudes through twelve bands an octave from 30 Hz to 16 kHz, compressed by a logarithm. The strength is each band's rise over the previous frame's largest neighbour, summed (SuperFlux, Böck and Widmer 2013), so a vibrato's slide is not a new note. Onsets are peaks above their neighbourhood's mean, at least 30 ms apart.
- **The pulse** is followed on the onset strength and that of the bass (bands at or below 200 Hz) four times over, both in standard deviations, since the beat falls where the low notes and the kick fall.
- **Tempo** is the autocorrelation of the pulse at a period and its first three multiples, the k-th weighted 1/k, weighted toward 120 a minute an octave either way, the peak refined between frames.
- **Beats** are the best path through the pulse at that period, a step off it paid by the square of its logarithm (dynamic programming, Ellis 2007, as librosa does), the weak beats at either end dropped.
- **Loudness** is K-weighting at any rate, mean squares summed over channels, integrated loudness gated at −70 LUFS and 10 LU below the mean (BS.1770-4).

## Against the field

On 120 recordings of GuitarSet (Xi et al., ISMIR 2018; CC BY 4.0; 60 accompaniments and 60 solos), scored as mir_eval scores, beside librosa 0.11 at its defaults (`tests/bench/competitors`). The pulse's defaults were chosen on the accompaniments and checked on the solos.

| | mlibs.signal | librosa 0.11 | |
|---|---|---|---|
| beats, mean F-measure | 0.571 | 0.514 | 1.11×, par <!-- claim:mlibs.signal.beats --> |
| onsets, mean F-measure | 0.746 | 0.726 | 1.03×, par <!-- claim:mlibs.signal.beats --> |
| tempo within 4 % | 68 % | 60 % | |
| seconds of sound a second | about 700 | about 190 | one thread each |

## Evidence

The transforms equal the discrete Fourier sums within 1e-9 (sizes 1 to 1000). Loudness matches BS.1770's figures and EBU Tech 3341's case 1. On sounds made in the tests, every note is found within 20 ms; 96, 129 and 152 a minute within 1 % and every beat within 30 ms. One whole analysis hashes the same under GCC, LLVM and wasm32.

## Limits

One tempo a sound (a piece that speeds up is followed by the beats' path); no bar or downbeat; in music whose accents fall off the beat the beat's phase is often half a beat off, as it is for librosa.
