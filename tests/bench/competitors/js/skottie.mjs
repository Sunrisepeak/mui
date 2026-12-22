// Skottie's side of `omui-bench-lottie --corpus DIR`, beside ThorVG's (py/lottie_corpus.py, which goes first and writes
// DIR/manifest.json): each animation at the same frames and size, drawn by Skia's own Lottie player (CanvasKit's full
// build, its CPU raster), premultiplied RGBA. The corpus is that player's test files, so where ThorVG parts from the
// format this says which picture the format means. Writes DIR/<name>.<frame>.skottie.rgba; a file it does not load is
// left out.
//
//   node skottie.mjs DIR FILES
import CanvasKitInit from "canvaskit-wasm/full";
import { existsSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join } from "node:path";

const [dir, files] = process.argv.slice(2);
const bin = dirname(createRequire(import.meta.url).resolve("canvaskit-wasm/full"));
const kit = await CanvasKitInit({ locateFile: (name) => join(bin, name) });
const manifest = JSON.parse(readFileSync(join(dir, "manifest.json")));
const under = (at) => readdirSync(at, { withFileTypes: true }).flatMap((entry) => (entry.isDirectory() ? under(join(at, entry.name)) : [join(at, entry.name)]));
const paths = under(files);
let drawn = 0;
for (const one of manifest.animations) {
  const path = paths.find((each) => each.endsWith("/" + one.file));
  if (!one.loaded || !path || !existsSync(path)) continue;
  const text = readFileSync(path, "utf8");
  const animation = kit.MakeManagedAnimation(text, {});
  if (!animation) continue;
  const surface = kit.MakeSurface(one.width, one.height), canvas = surface.getCanvas();
  const first = JSON.parse(text).ip;
  one.frames.forEach((frame, index) => {
    animation.seekFrame(frame - first);  // its frames count from the in point
    canvas.clear(kit.TRANSPARENT);
    animation.render(canvas, kit.LTRBRect(0, 0, one.width, one.height));
    surface.flush();
    const pixels = canvas.readPixels(0, 0, { width: one.width, height: one.height, colorType: kit.ColorType.RGBA_8888, alphaType: kit.AlphaType.Premul, colorSpace: kit.ColorSpace.SRGB });
    writeFileSync(join(dir, `${one.file.replace(/\.json$/, "")}.${index}.skottie.rgba`), pixels);
    ++drawn;
  });
  animation.delete(), surface.delete();
}
console.log(JSON.stringify({ player: "skottie", canvaskit: JSON.parse(readFileSync(join(bin, "../../package.json"))).version, frames: drawn }));
