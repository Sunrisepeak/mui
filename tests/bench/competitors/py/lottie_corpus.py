# ThorVG's side of `omui-bench-lottie --corpus DIR`: each animation of a Lottie corpus drawn by ThorVG (its C library,
# pinned in requirements.txt) at five moments of its course — its first frame, a quarter, half and three quarters of
# the way, its last — at the composition's size (scaled to at most 512 on its longer side), premultiplied RGBA. Writes
# DIR/<name>.<frame>.rgba and DIR/manifest.json (each file, its size, its frames and ThorVG's version), which the C++
# side reads, draws the same frames with hanim and compares pixel by pixel. Each file is drawn in a process of its own:
# a file ThorVG crashes on is recorded as such, not the end of the run.
#
#   python lottie_corpus.py DIR FILE.json …
import json
import pathlib
import subprocess
import sys

from thorvg_python import Engine, LottieAnimation as ThorvgLottie, SwCanvas
from thorvg_python.base import Colorspace

LONGEST = 512


def draw_one(out: pathlib.Path, path: pathlib.Path) -> dict:
    engine = Engine(threads=0)
    data = json.loads(path.read_bytes())
    width, height = int(data["w"]), int(data["h"])
    scale = min(1.0, LONGEST / max(width, height))
    side = (max(1, round(width * scale)), max(1, round(height * scale)))
    first, last = float(data["ip"]), max(float(data["ip"]), float(data["op"]) - 1)
    frames = [first + (last - first) * part / 4 for part in range(5)]
    canvas = SwCanvas(engine)
    canvas.set_target(side[0], side[1], cs=Colorspace.ABGR8888)
    animation = ThorvgLottie(engine)
    picture = animation.get_picture()
    if picture.load_data(path.read_bytes(), "lottie", None, True) != 0:
        return {"file": path.name, "loaded": False}
    picture.set_size(side[0], side[1])
    canvas.add(picture)
    for index, frame in enumerate(frames):
        # ThorVG's frames count from the animation's in point.
        animation.set_frame(frame - first)
        canvas.update()
        canvas.draw(True)
        canvas.sync()
        (out / f"{path.stem}.{index}.rgba").write_bytes(bytes(canvas.buffer_arr))
    return {"file": path.name, "loaded": True, "width": side[0], "height": side[1], "frames": frames, "version": engine.version()[4]}


def main() -> None:
    if sys.argv[1] == "--one":
        out, path = pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3])
        print(json.dumps(draw_one(out, path)))
        return
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    manifest = {"player": "thorvg", "animations": []}
    for name in sys.argv[2:]:
        run = subprocess.run([sys.executable, __file__, "--one", str(out), name], capture_output=True, text=True)
        if run.returncode != 0 or not run.stdout.strip():
            manifest["animations"].append({"file": pathlib.Path(name).name, "loaded": False, "crashed": run.returncode})
            continue
        one = json.loads(run.stdout.strip().splitlines()[-1])
        if "version" in one:
            manifest["player"] = f"thorvg {one.pop('version')}"
        manifest["animations"].append(one)
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))


if __name__ == "__main__":
    main()
