// The video toolkit's operations (convergence plan RC3.3, D-204): what an Agent does with films without a GUI,
// through the `video` command — the subject `video` behind the tool kernel's entries (`video render src/film.ts
// --out card.webm`, `video mcp`; records out, exit 0 done, 1 failed with why, 2 a request that is not one). Frames
// come from the built-in sync card or PNG files; a view's frames are omui's, given by a composition (meng) that
// adds omui's view source — the same operations there take a view document. ops-gen makes the catalog
// (src/catalog/catalog.cppm), the listing (video.ops.json) and the reference (video.ops.md).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "video",
  module: "meng.video.tool",
  namespace: "meng::video::tool",
  doc: "Films on exact frame and sample counts: render a description to WebM, Y4M, PNG or WAV, take a still, check a description, probe a file, show the timing. A view's frames are omui's and an animation's hanim's, through a composition that adds them. Each operation is the `video` command (`video.render` is `video render FILE --out OUT`): records out, exit 0 done, 1 failed with why, 2 a wrong command. A film of an omui view or of an animation document goes through meng (`meng video render x.animation.xdef.json --out x.webm`).",
  generated: "src/catalog",
  operations: [
    {
      name: "video.render",
      effect: "reversible",
      summary: "A video rendered to files on exact frame and sample counts: WebM (VP9 and Opus), its sound alone (WebM with Opus: .weba), Y4M (and a WAV beside it), a PNG sequence, or a WAV",
      params: [
        { name: "file", type: "path", doc: "a film: a module (src/film.ts, src/film.ts#teaser) or its JSON (*.video.xdef.json); through meng, a view document (*.view.xdef.json) or an animation (a module's, or *.animation.xdef.json) itself" },
        { name: "out", type: "path", doc: "x.webm, x.weba (the sound alone), x.y4m, x.wav, shots/{:05}.png or shots/" },
        { name: "size", type: "string", doc: "WxH (a view's default: 1280x720)", optional: true },
        { name: "fps", type: "string", doc: "frames a second: 30, 30000/1001, 29.97 (a view's default: 30)", optional: true },
        { name: "seconds", type: "number", doc: "how long (a view's default: 3)", optional: true },
        { name: "frames", type: "integer", doc: "how many frames", optional: true },
        { name: "format", type: "string", doc: "webm, weba, y4m, png or wav (default: from out)", optional: true, values: ["webm", "weba", "y4m", "png", "wav"] },
        { name: "quality", type: "integer", doc: "WebM: VP9 at constant quality, 0 (best) … 63 (default 24)", optional: true },
        { name: "bitrate", type: "integer", doc: "WebM: a target bit rate (kbps) instead of a quality", optional: true },
        { name: "speed", type: "integer", doc: "WebM: libvpx's speed, 0 (smallest) … 9 (fastest) (default 5)", optional: true },
        { name: "realtime", type: "bool", doc: "WebM: libvpx's real-time mode", optional: true },
        { name: "lossless", type: "bool", doc: "WebM: every Y'CbCr sample kept", optional: true },
        { name: "threads", type: "integer", doc: "WebM: how many runs of pictures are encoded at once (as many as nine cores in ten by default): the same bytes however many", optional: true },
        { name: "audio-bitrate", type: "integer", doc: "WebM: Opus kbps (default 128)", optional: true },
        { name: "device", type: "string", doc: "what draws an animation seen through its look (bloom, a shutter, points of light): auto (the default: the graphics card, or the CPU where there is none; the answer's `drawn_on` says which), gpu, or cpu (many times slower, the same bytes on every machine)", optional: true, values: ["auto", "gpu", "cpu"] },
      ],
      result: "json",
      cost: "heavy",
      undo: "delete the files written",
    },
    {
      name: "video.still",
      effect: "reversible",
      summary: "One frame of a video as a PNG",
      params: [
        { name: "file", type: "path", doc: "a film: a module (src/film.ts, src/film.ts#teaser) or its JSON (*.video.xdef.json); through meng, a view document (*.view.xdef.json) or an animation (a module's, or *.animation.xdef.json) itself" },
        { name: "out", type: "path", doc: "the PNG" },
        { name: "frame", type: "integer", doc: "the frame", optional: true },
        { name: "at", type: "number", doc: "the frame shown at a time, seconds", optional: true },
        { name: "size", type: "string", doc: "WxH (a view's default: 1280x720)", optional: true },
        { name: "fps", type: "string", doc: "frames a second: 30, 30000/1001, 29.97 (a view's default: 30)", optional: true },
        { name: "device", type: "string", doc: "what draws an animation seen through its look (bloom, a shutter, points of light): auto (the default: the graphics card, or the CPU where there is none; the answer's `drawn_on` says which), gpu, or cpu (many times slower, the same bytes on every machine)", optional: true, values: ["auto", "gpu", "cpu"] },
        { name: "seconds", type: "number", doc: "how long (a view's default: 3)", optional: true },
        { name: "frames", type: "integer", doc: "how many frames", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "delete the PNG",
    },
    { name: "video.check", effect: "read", summary: "Whether a video description reads: its problems, or its size, rate, frames and samples", params: [
        { name: "file", type: "path", doc: "a film: a module (src/film.ts, src/film.ts#teaser) or its JSON (*.video.xdef.json); through meng, a view document (*.view.xdef.json) or an animation (a module's, or *.animation.xdef.json) itself" },
        { name: "size", type: "string", doc: "WxH (a view's default: 1280x720)", optional: true },
        { name: "fps", type: "string", doc: "frames a second: 30, 30000/1001, 29.97 (a view's default: 30)", optional: true },
        { name: "seconds", type: "number", doc: "how long (a view's default: 3)", optional: true },
        { name: "frames", type: "integer", doc: "how many frames", optional: true },
      ], result: "json", cost: "bounded" },
    { name: "video.probe", effect: "read", summary: "What a WebM, Y4M or WAV file holds (a WebM decoded: its frames and samples counted)", params: [{ name: "file", type: "path", doc: "a .webm, .y4m or .wav file" }], result: "json", cost: "bounded" },
    {
      name: "video.timing",
      effect: "read",
      summary: "Each frame's first sample and length, and its start in nanoseconds",
      params: [
        { name: "fps", type: "string", doc: "30, 30000/1001, 29.97", optional: true },
        { name: "rate", type: "integer", doc: "samples a second (48000)", optional: true },
        { name: "frames", type: "integer", doc: "how many (default: a second's)", optional: true },
      ],
      result: "json",
      cost: "instant",
    },
  ],
  tasks: [
    {
      name: "line-up-frames-and-samples",
      summary: "Say how frames and samples line up at the rate wanted",
      doc: "`video.timing` first: 29.97 is 30000/1001, and five frames are exactly 8008 samples at 48 kHz.",
      steps: [
        { op: "video.timing", fps: "30000/1001", frames: 5 },
      ],
    },
    {
      name: "check-a-description",
      summary: "Read what a description will make, or every problem at its line",
      doc: "A film is made in code, `film({ … })` of \"meng/video\": size, rate, length, where the frames come from (the sync card, PNG files by pattern, a view, an animation) and the sound. `video.check` answers every problem at its line, or what it will make (size, rate, frames, samples a frame).",
      steps: [
        { op: "video.check", file: "site/design/main.show.video.xdef.json" },
      ],
    },
    {
      name: "look-at-a-moment",
      summary: "Take a still at a moment that matters",
      doc: "`video.still` at the moments that matter, and look at them.",
      steps: [
        { op: "video.still", file: "site/design/main.show.video.xdef.json", at: 0.5, out: "still.png" },
      ],
    },
    {
      name: "make-the-film-and-probe-it",
      summary: "Render a description to a file and read back what it holds",
      doc: "`video.render` to `x.webm` (or y4m, wav, shots/): the answer names each file with its size and hash, and how much faster than real time it ran. `video.probe` the result: the frame count and sample count are the description's exactly, and a WebM says VP9, Opus and BT.709. With one encoder thread (the default) the same description gives the same video bytes everywhere, so the hash a test depends on can be pinned. Keep the commands, the files and their hashes.",
      steps: [
        { op: "video.render", file: "site/design/main.show.video.xdef.json", out: "out/x.webm" },
        { op: "video.probe", file: "out/x.webm" },
      ],
    },
  ],
});
