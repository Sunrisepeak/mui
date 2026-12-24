// mrender's operations (convergence plan §10.3): what an Agent does with the
// renderer without a GUI, through the `mrender` command — the subject `mrender`
// behind the tool kernel's entries (`mrender effect.check --files a.json`,
// `mrender mcp`; records out, exit 0 done, 1 failed with why). ops-gen makes
// the catalog (src/catalog/catalog.cppm), the listing (mrender.ops.json) and the
// reference (mrender.ops.md); effects are openas's. Drawing itself is the
// library's (a display list into the CPU or GPU renderer); a running
// application's pixels are its host's `capture`.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "mrender",
  module: "mrender.tool",
  namespace: "mrender::tool",
  doc: "Check and preview pixel effects through the real GPU renderer, run the render contract's conformance suite on this machine's device, describe the device, look at a glTF model beside another renderer's picture of it. Each operation is the `mrender` command (`effect.check` is `mrender effect.check --files FILE …`, `conformance.run` is `mrender conformance.run`): one JSON answer, exit 0 done, 1 failed with why, 2 a wrong command. Drawing an application is its host's (its `capture`); the renderer's API is the library's, and effects are compiled by mlibs.shader.",
  generated: "src/catalog",
  operations: [
    {
      name: "effect.check",
      effect: "read",
      summary: "Read each effect file, compile its shader for the device formats and register it: its parameters, or every problem at file, line and column",
      params: [{ name: "files", type: "json", doc: "the <name>.effect.xdef.json files (what a .effect.xdef.ts evaluates to)" }],
      result: "json",
      cost: "bounded",
    },
    {
      name: "effect.preview",
      effect: "reversible",
      summary: "Draw an effect with the GPU renderer over a picture (a test card when none), before | after side by side, as PNG",
      params: [
        { name: "file", type: "path", doc: "the effect file" },
        { name: "out", type: "path", doc: "the PNG written" },
        { name: "image", type: "path", doc: "a PNG to apply it to", optional: true },
        { name: "size", type: "string", doc: "WxH of the test card", optional: true },
        { name: "param", type: "json", doc: "NAME=VALUE overrides, clamped to each parameter's range", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the written picture",
    },
    {
      name: "conformance.run",
      effect: "read",
      summary: "The render contract's conformance suite on this machine's device: each case against the CPU reference within its tolerance; failing pictures kept",
      params: [{ name: "report", type: "path", doc: "write the full *.cts.xdef.json report here", optional: true }],
      result: "json",
      cost: "heavy",
    },
    {
      name: "model.look",
      effect: "reversible",
      summary: "Draw a glTF model with the CPU reference as a viewer of products frames it, lit by an HDR picture of the surroundings, as PNG; say how far it is from another renderer's picture of the same (the render-fidelity suite's measure) and from the light followed way by way. Look at the PNG written, and read the answer's `left_out` (under `model`) before judging the picture: it lists what the model says that was not drawn as it says — where in the document, what, and what was done instead. The other picture's camera is given by `orbit`, `target`, `upright` and `size`; `light` is an HDR picture of the surroundings",
      params: [
        { name: "model", type: "path", doc: "a .gltf or .glb" },
        { name: "out", type: "path", doc: "the PNG written: nothing where the model is not" },
        { name: "light", type: "path", doc: "a Radiance .hdr of the surroundings", optional: true },
        { name: "orbit", type: "string", doc: "THETA,PHI,RADIUS: degrees about the way up from +z, degrees down from it, how far", optional: true },
        { name: "target", type: "string", doc: "X,Y,Z the eye looks at", optional: true },
        { name: "size", type: "string", doc: "WxH, 8 to 4096 each", optional: true },
        { name: "upright", type: "string", doc: "the angle of view up and down, degrees", optional: true },
        { name: "samples", type: "string", doc: "N by N samples a pixel, 1 to 4", optional: true },
        { name: "behind", type: "bool", doc: "where the model is not, the surroundings as the eye sees them (a viewer's skybox); with light", optional: true },
        { name: "golden", type: "path", doc: "another renderer's PNG of the same size to stand beside: the answer gives the distance in the render-fidelity suite's measure and how many of the golden's pixels were not drawn — more than a rim's worth says the camera is not the same, not that the shading differs — or that the golden shows the surroundings behind the model (a skybox): then add `behind`", optional: true },
        { name: "follow", type: "string", doc: "rays a pixel for the light followed way by way, a quarter as large each way. Where the distance is over the suite's bound (−22 dB), add it: 64 rays a pixel is a first look, more for a verdict; the drawn picture and the golden each stand beside the light followed, and the one nearer it is the better approximation — the distance between the two alone does not say which", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "delete the written pictures",
    },
    {
      name: "device.describe",
      effect: "read",
      summary: "The GPU device: backend, name, whether it is software, shader formats, limits",
      result: "json",
    },
    {
      name: "fidelity.run",
      effect: "reversible",
      summary: "model-viewer's render-fidelity scenarios drawn by model.look, each against its golden in the suite's measure: a Markdown table (what it reads fetched once into a cache: the suite's list, goldens, surroundings, Khronos' sample models)",
      params: [
        { name: "names", type: "json", doc: "scenarios (khronos-Duck) or models (Duck); none: every one that can be drawn", optional: true },
        { name: "cache", type: "path", doc: "what is fetched (default ~/.cache/omui/fidelity)", optional: true },
        { name: "out", type: "path", doc: "the pictures drawn (default the cache's drawn)", optional: true },
        { name: "follow", type: "string", doc: "the light followed way by way too, RAYS a pixel", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "delete the cache and the pictures drawn",
    },
  ],
  tasks: [
    {
      name: "know-the-device",
      summary: "Say which device draws",
      doc: "A software device is slower, never less exact. Headless machines use a software device (lavapipe: `OMUI_VULKAN_LIBRARY`, `OMUI_GPU_VIDEO_DRIVER=offscreen`, as the tests do).",
      steps: [
        { op: "device.describe" },
      ],
    },
    {
      name: "check-an-effect",
      summary: "Compile an effect and read its parameters, or every problem at file, line and column",
      doc: "An effect is two files: `<name>.effect.xdef.ts` (its name, parameters with ranges and reach; the tool reads its JSON, `xdef snapshot`) and its Slang fragment shader written against the effect template (mrender.effect). Read an existing one first, then write or change the two files. `effect.check` comes with every problem at its file, line and column, slangc's included; a shader that binds more than the template offers is refused.",
      steps: [
        { op: "effect.check", files: ["modules/projects/mrender/apps/mrender/tests/data/scanlines.effect.xdef.json"] },
      ],
    },
    {
      name: "look-at-an-effect",
      summary: "Draw an effect at the ends of a parameter's range, before and after side by side",
      doc: "`effect.preview` with `param` values across each parameter's range, on the test card and on a picture that matters (`image`): look at the before | after strip, at edges, flats, gradients and fine lines. The strip shows the change asked for at the parameter's ends, not only at its default. Record the commands and the pictures' paths.",
      steps: [
        { op: "effect.preview", file: "modules/projects/mrender/apps/mrender/tests/data/scanlines.effect.xdef.json", out: "scanlines-0.png", param: ["strength=0"] },
        { op: "effect.preview", file: "modules/projects/mrender/apps/mrender/tests/data/scanlines.effect.xdef.json", out: "scanlines-1.png", param: ["strength=1"] },
      ],
    },
    {
      name: "check-the-device-against-the-cpu",
      summary: "Run the render contract's conformance suite on this machine's device",
      doc: "After a renderer change, `conformance.run` passes on this device: every case is within its tolerance of the CPU reference, and failing cases leave both pictures to look at.",
      steps: [
        { op: "conformance.run" },
      ],
    },
  ],
});
