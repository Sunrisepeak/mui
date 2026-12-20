# Manim's side of src/formula.cpp: the formula animation omui-bench-formula describes (DIR/formula-morph.json: the two
# formulas, the frame's size, the formula's width in pixels, the frames) played by Manim Community's Cairo renderer on
# the CPU — TransformMatchingTex from one formula to the other over one second — at the same size, the formula as wide.
# The clock runs from one frame handed to the file writer to the next (the animation interpolated, the frame drawn and
# read back), nothing written to a movie; setting the formulas (LaTeX, dvisvgm, the SVG read) is timed apart, warm.
# Frame 30 is written, straight RGBA, as DIR/formula-morph.manim.rgba.
#
#   python formula.py DIR [--runs N]      one JSON line
import json
import math
import pathlib
import sys
import time

directory = pathlib.Path(sys.argv[1])


def main():
    runs = int(sys.argv[sys.argv.index("--runs") + 1]) if "--runs" in sys.argv else 3
    scene_of = json.loads((directory / "formula-morph.json").read_text())
    import manim
    from manim import MathTex, Scene, TransformMatchingTex, config, tempconfig

    width, height, frames = scene_of["width"], scene_of["height"], scene_of["frames"]
    times, setup, kept = [], [], {}

    class Morph(Scene):
        def construct(self):
            begun = time.perf_counter_ns()
            first = MathTex(*scene_of["from_parts"])
            second = MathTex(*scene_of["to_parts"])
            setup.append((time.perf_counter_ns() - begun) / 1e6)
            unit = config.frame_width / width  # scene units a pixel
            for formula in (first, second):
                formula.scale_to_fit_width(scene_of["formula_width"] * unit)
            second.align_to(first, manim.LEFT)
            self.add(first)
            renderer = self.renderer
            original = renderer.add_frame
            stamps = []

            def add_frame(frame, num_frames=1):
                stamps.append(time.perf_counter_ns())
                if len(stamps) == 31:
                    kept["frame"] = bytes(frame)
                return original(frame, num_frames)

            renderer.add_frame = add_frame
            stamps.append(time.perf_counter_ns())
            self.play(TransformMatchingTex(first, second), run_time=frames / scene_of["rate"], rate_func=manim.linear)
            times.append([(after - before) / 1e6 for before, after in zip(stamps, stamps[1:])])

    for run in range(1 + runs):
        with tempconfig({"pixel_width": width, "pixel_height": height, "frame_rate": scene_of["rate"], "write_to_movie": False,
                         "save_last_frame": False, "disable_caching": True, "renderer": "cairo", "verbosity": "ERROR", "progress_bar": "none",
                         "media_dir": str(directory / "manim-media")}):
            Morph().render()
    every = sorted(spent for run in times[1:] for spent in run)
    at = lambda percent: every[min(len(every) - 1, math.ceil(percent / 100 * len(every)) - 1)]
    if "frame" in kept:
        (directory / "formula-morph.manim.rgba").write_bytes(kept["frame"])
    print(json.dumps({"player": "manim", "engine": f"manim {manim.__version__} (cairo)", "scene": "formula-morph", "frames": len(every),
                      "median_ms": round(at(50), 3), "p95_ms": round(at(95), 3), "mean_ms": round(sum(every) / len(every), 3),
                      "setup_ms": round(sorted(setup[1:])[len(setup[1:]) // 2], 3)}))


if __name__ == "__main__":
    main()
