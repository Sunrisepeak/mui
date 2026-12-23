# meng.video

Frames and a sound track encoded on exact frame and sample counts (D-86): the frame pipeline with "present" swapped for "encode". A video is frames from a source and a sound track from `meng.audio`'s offline render, handed to encoders a frame at a time — each frame with exactly the samples that play under it. Everything here is integer arithmetic or `meng.audio`'s deterministic mix, so an encode is the same bytes on every platform and its hash can be pinned like a picture's.

```cpp
import meng.video;
namespace video = meng::video;

const video::Format format{.width = 1280, .height = 720, .timing = {{60, 1}, 48000}, .frames = 600};
video::Card card(format);                          // or a FrameSource of your own: a view on the headless host
const auto track = video::card_track(format);      // or video::soundtrack(description, dir)
video::DirectoryOutput out("render");
auto y4m = video::y4m_encoder("intro.y4m");
auto wav = video::wav_encoder("intro.wav");
std::array<video::Encoder*, 2> encoders{y4m.get(), wav.get()};
auto done = video::encode(format, card, track, encoders, out);   // each file's name, size and hash
```

- **Timing** (`Timing`): a frame rate is a fraction (`mlibs::time::Rate`: 24, 30, 60, 30000/1001), a sample rate a whole number, and frame *i* starts on sample ⌊*i* · rate · den / num⌋ — integers, never a float adding up. At 48 kHz a frame at 24, 30 or 60 fps is 2000, 1600 or 800 samples; at 30000/1001 it is 1601 or 1602, five frames exactly 8008. `frame_of_sample`, `time_of` (any time base: nanoseconds for WebM) and `frames_in` answer the other ways round.
- **Pictures** (`Yuv420`): Y′CbCr 4:2:0, BT.709, limited range — what HD video and browsers expect. The conversion is 16-bit fixed point; each 2 × 2 block's chroma comes from the sum of its four pixels (the centred siting of 4:2:0). Black is 16, white 235, every grey has Cb = Cr = 128 exactly; a pixel that is not opaque counts as over black. `to_rgba` goes back (within 2 of the original), `psnr` measures how alike two pictures are, `read_y4m` reads a Y4M file back.
- **Sources** (`FrameSource`): frame 0, 1, 2 … in order, borrowed until the next; one that draws ahead is told when its frames are soon asked for (`begin`: a cut's next shot opens while the last frames of this one are taken). Built in: the sync card (`Card`) and PNG files by pattern. A view is a host's: omui gives its frames (a view drawn on the headless host's clock, a step a frame), which the video toolkit takes from a composition (`meng video render`).
- **Encoders** (`Encoder`): a plugin — `begin`, `frame(index, pixels, samples)` for every frame, `finish`. Built in, with no third-party code but `openmui.image`'s PNG:
  - `y4m_encoder`: Y4M (YUV4MPEG2), raw 4:2:0 frames that every encoder reads (ffmpeg, vpxenc, SVT-AV1, x264), tagged `C420jpeg XCOLORRANGE=LIMITED`;
  - `png_encoder`: a PNG a frame, named by a pattern (`"frame-{:05}.png"`);
  - `wav_encoder`: the sound track, 16-bit PCM or 32-bit float.

  A compressed format is a package of its own that implements `Encoder`: WebM with VP9 and Opus is [webm](webm).
- **Outputs** (`Output`): where the files go — `DirectoryOutput`, or `MemoryOutput` (tests; a tool that hashes what it would write). A file can be gone back into (a container writes its sizes and index last); every closed file is reported with its size and FNV-1a hash.
- **The driver** (`encode`): asks the source for each frame and hands each encoder the frame and its samples; the track is cut, or filled with silence, to the frames' length. A span `video.encode` per encode and `video.frame` per frame, a span `video.soundtrack` per sound track, in category `video`.

## The sync card

`Card` is a test signal for a player, an encoder or a pipeline, and the frames tests and tools use when no view is at hand: the seven 75% colour bars and their reversed castellations, a grey ramp, a line that crosses the bars once a second a step a frame (a dropped or repeated frame shows as a jump or a stall), the timecode and the frame number, and a box that turns white for the frame each second begins in. `card_track` beeps (1 kHz, −6 dBFS) for exactly that frame's samples from its first, so on a player that keeps sound and picture together the flash and the beep agree.

## Descriptions

A film is made in code, by `film({ … })` of the module `"meng/video"` (D-421), and read as the data it gives, with every problem at its JSON pointer, line and column (the nearest right word as a hint), and written back as itself (`write_description`, JSON).

```ts
import { film } from "meng/video";
import { theme } from "./theme";      // music({ … }) of "meng/audio"
import { ui } from "./ui";            // sounds({ … })

export default film({
  doc: "Three seconds of the sync card, with its beeps and a click on frame 30.",
  size: [1280, 720],
  fps: 30,                     // or "30000/1001"
  seconds: 3,                  // or frames: 90
  from: { card: "sync" },      // or { png: "shots/{:05}.png" }, or { view: "intro.view.xdef.json" }
  audio: {                     // none: no sound track
    music: theme,
    intensity: [{ at: 0, value: 0.3 }, { at: 2, value: 1 }],
    sounds: ui,
    recordings: { voice: "voice.wav" },   // what the sounds' recording layers play
    cues: [{ sound: "click", frame: 30 }, { sound: "whoosh", at: 1.25, gain: 0.8, pan: -0.5 }],
    beeps: true,
  },
});
```

A film of several shots says so: `cut: [{ animation: fall, seconds: 4.6 }, { animation: wake, dissolve: 0.5 }, home]` — each shot a source by its name, from `start`, as long as it says or to its end; through `dissolve` seconds the light of two is mixed. A shot is opened when it is come to and let go after it.

A source is a kind by its name with what it is made from: `animation` (what `animation({ … })` of `"hanim"` made, or a document's file), `view` (a view document's file), and what a program registers, so one film cuts recorded work beside animations: `cut: [{ animation: title }, { work: "making/bench.timeline.xdef.json", start: 12, seconds: 6, dissolve: 0.5, with: { theme: "dark" } }]`; a film of one says `from: { view: "intro.view.xdef.json" }`. `with` is the source's own, kept as written and read by it alone. This package knows none of them: it reads the name, the source and `with`, and a composition draws them (`FrameSource`, `cut_source`); one that only goes forward says so and is opened again for an earlier frame. In TypeScript the names are the members of `FilmSources` in `"meng/video"`, to which a program's types add theirs (`declare module "meng/video" { interface FilmSources { work: { from: string; with?: WorkLook } } }`), so `tsc` knows `work` where it is drawn and refuses it elsewhere. Music made elsewhere is laid under it: `audio: { laid: [{ file: "theme.weba", at: 0, from: 4.64, to: 35.4, gain: 1, fade_out: 0.5 }] }`, a WAV or a WebM's Opus at the film's rate, each part on its sample, the whole held under the mix's ceiling without a cut-off peak.

The film holds what those modules made: one document, whole. Where it names a file instead, a module (`src/theme.ts`, `src/theme.ts#chorus`) is evaluated by the caller's `DataReader` (the video toolkit's), anything else is read as it is; files are found from the project's directory (from its own, for a description written as JSON).

A sound can be what a timeline states instead (`audio: { timeline: "main.show.timeline.xdef.json", sounds: "sounds.ts" }`, a show's as hanim's director wrote it): its audio track's music, and each of its `sound:<name>` clips a cue of `sounds` at the clip's start, the files it names read from where it is. `with_timeline` writes them out as `music` and `cues`; a description that gives no `seconds` or `frames` is as long as the timeline. The same sound as written out by hand, to the sample (`video_test`). Music placed in clips (a later start, a point in the piece, a level, a fade) is refused for now: one piece from 0.

`soundtrack` renders it offline through `meng.audio`'s mixer and limiter — the music with its intensity cued, each cue's sound from its exact sample (a cue on a frame from that frame's first sample) — then adds the card's beeps. `frame_source` gives the card or the PNG files.

## Packages

| Package | |
|---|---|
| [tool](tool) | The `video` command: films rendered, stills, descriptions checked, files probed, the timing; a view's frames through a composition |
| [webm](webm) | WebM: VP9 video (libvpx) and Opus sound (libopus) muxed by libwebm, through mwrap; an encoder plugin, and a decoder for round trips. A film's shots are encoded several at once, the same bytes on every machine |

## The video command

The command line is [`video`](tool) (meng.video.tool, the subject `video` behind the tool kernel's entries): `render` to WebM (VP9 and Opus), Y4M (with a WAV beside it), a PNG sequence or a WAV; `still`; `check`; `probe`; `timing`; `video mcp`. Records out and an exit code (D-61). A view's frames need the headless host, which this project does not know: meng registers omui's view source (`meng video render x.view.xdef.json …`).

## Tests

`tests/video_test.cpp`: every frame's samples exact at 24, 30 and 60 fps for ten minutes and at 30000/1001 (never drifting); the conversion at black, white, every grey and the primaries, and a round trip; the card's flash and beep on the same frame to the sample at four rates; Y4M read back as the frames that went in; a PNG sequence and a WAV the frames' length, the same bytes in memory and on disk; a short or long track; a description read, its problems located, written back as itself; a sound track's cues on their frames' first samples. The Y4M's bytes, the PNG sequence's and WAV's, and the sound track's samples are pinned.
