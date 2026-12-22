# mlibs.stats

What a run of measurements says — the one implementation (D-403; lint `owner`).

| | |
|---|---|
| `quantile`, `quantile_of` | The nearest rank, ⌈q·N⌉: always a value that was measured, never one between two, so it can be followed to its sample |
| `summary` | Count, total, mean, least, p50, p90, p95, p99, p99.9, most |
| `pacing` | Frames as a display showed them: the average rate, the 1% and 0.1% lows (the mean of the slowest hundredth and thousandth, not a percentile), the refreshes missed and the longest run of them |
| `Pacing::wrong` | What of the frames' gate does not hold (D-402): average ≥ 0.99, 1% low ≥ 0.95, 0.1% low ≥ 0.5 of the refresh; too few frames are said, and are no pass |
| `drift` | How evenly what is shown moves: how far a picture's own time advanced from how far the display did |

A low is judged from 1,000 frames on (the 1%) and from 10,000 (the 0.1%): fewer than ten frames in the tail are no measurement. Only stretches that were to be continuous are given to it: an interface at rest shows no frames, and that is no low.
