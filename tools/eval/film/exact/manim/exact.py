# The two scenes of `mstudio-devtools eval exact`, a unit a pixel: manim render --disable_caching --media_dir OUT exact.py disc
# Every frame Manim gives its encoder is kept beside its film (its own PNG format keeps the last alone): frames/<scene>/00.png …
import pathlib

import manim.scene.scene_file_writer as writer
import PIL.Image as Image
from manim import PI, Circle, Rectangle, Rotate, Scene, config, linear

config.pixel_width, config.pixel_height, config.frame_rate = 640, 360, 30
config.frame_width, config.frame_height = 640, 360
config.background_color = "#ffffff"


class disc(Scene):
    def construct(self):
        shape = Circle(radius=40, fill_color="#3366ff", fill_opacity=1, stroke_width=0).move_to([120 - 320, 0, 0])
        self.add(shape)
        self.play(shape.animate(run_time=2, rate_func=linear).move_to([520 - 320, 0, 0]))


class needle(Scene):
    def construct(self):
        shape = Rectangle(width=240, height=2, fill_color="#111111", fill_opacity=1, stroke_width=0)
        self.add(shape)
        self.play(Rotate(shape, -PI / 2, run_time=2, rate_func=linear))


given, kept = writer.SceneFileWriter.write_frame, [0]


def keep(self, frame, *rest, repeat=1, **more):
    folder = pathlib.Path("frames") / self.output_name if hasattr(self, "output_name") else pathlib.Path("frames")
    folder.mkdir(parents=True, exist_ok=True)
    pixels = frame.get_frame() if hasattr(frame, "get_frame") else frame
    for _ in range(repeat):
        Image.fromarray(pixels).save(folder / f"{kept[0]:02d}.png")
        kept[0] += 1
    return given(self, frame, *rest, repeat=repeat, **more)


writer.SceneFileWriter.write_frame = keep
