# librosa's side of src/beats.cpp: the same 120 GuitarSet excerpts (DIR, fetched by
# `omui-bench-beats --corpus DIR --fetch`) through librosa's beat tracker and onset detector at their
# defaults (pinned in beats-requirements.txt), scored by mir_eval as omui-bench-beats scores
# mlibs.signal: beats within 70 ms, both lists from 5 s on (mir_eval.beat's default trimming); onsets
# within 50 ms against the annotated notes of all strings, one kept of those under 30 ms apart; the
# mean of the excerpts' F-measures.
#
#   python beats.py DIR [--each]      one JSON line (and a line an excerpt with --each)
import json
import pathlib
import sys
import time

import librosa
import mir_eval
import numpy


def truth(path: pathlib.Path):
    document = json.loads(path.read_text())
    beats, onsets = [], []
    for annotation in document["annotations"]:
        data = annotation["data"]
        if annotation["namespace"] == "beat_position":
            beats += [item["time"] for item in data]
        elif annotation["namespace"] == "note_midi":
            onsets += [item["time"] for item in data]
    merged = []
    for time_ in sorted(onsets):
        if not merged or time_ - merged[-1] >= 0.03:
            merged.append(time_)
    return numpy.array(sorted(beats)), numpy.array(merged)


def main():
    directory = pathlib.Path(sys.argv[1])
    each = "--each" in sys.argv[2:]
    names = sorted(path.stem for path in directory.glob("*.jams"))
    if not names:
        sys.exit(f"beats.py: no excerpts in {directory}")
    beat_scores, onset_scores, right, analysed, spent = [], [], 0, 0.0, 0.0
    for name in names:
        beats, onsets = truth(directory / f"{name}.jams")
        samples, rate = librosa.load(directory / f"{name}.wav", sr=None, mono=True)
        begun = time.perf_counter()
        tempo, found_beats = librosa.beat.beat_track(y=samples, sr=rate, units="time")
        found_onsets = librosa.onset.onset_detect(y=samples, sr=rate, units="time")
        spent += time.perf_counter() - begun
        analysed += len(samples) / rate
        beat = mir_eval.beat.f_measure(mir_eval.beat.trim_beats(beats), mir_eval.beat.trim_beats(found_beats), f_measure_threshold=0.07)
        onset = mir_eval.onset.f_measure(onsets, found_onsets, window=0.05)[0]
        tempo = float(numpy.atleast_1d(tempo)[0])
        annotated = 60 / numpy.median(numpy.diff(beats)) if len(beats) > 1 else 0
        right += abs(tempo - annotated) <= 0.04 * annotated
        beat_scores.append(beat)
        onset_scores.append(onset)
        if each:
            print(json.dumps({"excerpt": name, "beat_f_measure": round(beat, 4), "onset_f_measure": round(onset, 4), "tempo": round(tempo, 2),
                              "annotated_tempo": round(annotated, 2)}))
    print(json.dumps({"analyser": "librosa", "engine": f"librosa {librosa.__version__}", "scene": "guitarset-120", "excerpts": len(names),
                      "beat_f_measure": round(float(numpy.mean(beat_scores)), 4), "onset_f_measure": round(float(numpy.mean(onset_scores)), 4),
                      "tempo_within_4_percent": round(right / len(names), 4), "seconds_analysed_per_second": round(analysed / spent, 1)}))


if __name__ == "__main__":
    main()
