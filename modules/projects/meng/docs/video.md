# Video

`meng.video` encodes frames and a sound track on exact frame and sample counts: the frame pipeline with "present" swapped for "encode". A source gives frames, `meng.audio`'s offline render gives the track, and each encoder gets a frame at a time with exactly the samples that play under it. Everything is integer arithmetic or the deterministic mix, so an encode is the same bytes on every platform.

```cpp
import meng.video;
namespace video = meng::video;
const video::Format format{.width = 1280, .height = 720, .timing = {{60, 1}, 48000}, .frames = 600};
video::Card card(format);                          // or a FrameSource of your own
const auto track = video::card_track(format);      // or video::soundtrack(description, dir)
video::DirectoryOutput out("render");
auto y4m = video::y4m_encoder("intro.y4m");
auto wav = video::wav_encoder("intro.wav");
std::array<video::Encoder*, 2> encoders{y4m.get(), wav.get()};
auto done = video::encode(format, card, track, encoders, out);   // each file's name, size and hash
```

## Contracts

- **Timing.** A frame rate is a fraction and frame *i* starts on sample floor(*i* · rate · den / num): integers only. At 48 kHz, 30000/1001 fps gives 1601 or 1602 samples a frame, five frames exactly 8008.
- **Pictures.** Y'CbCr 4:2:0, BT.709, limited range, in 16-bit fixed point; chroma is the sum of each 2 x 2 block; `to_rgba` goes back within 2, `psnr` compares.
- **Sources and encoders** are plugins (`FrameSource`, `Encoder`). Built in: the sync card and PNG files; encoders for Y4M, a PNG sequence and WAV. A view's frames come from a host that registers its source. The sync card flashes and beeps on the same frame, to the sample.
- **Outputs.** A directory or memory, each file reported with its size and hash; the driver cuts or pads the track to the frames' length.

## Films made in code

```ts
import { film } from "meng/video";
export default film({
  size: [1280, 720], fps: 30, seconds: 3,
  from: { card: "sync" },                                    // or a cut of shots from several sources
  audio: { beeps: true, cues: [{ sound: "click", frame: 30 }] },
});
```

A source is a kind by its name (`card`, `png`, and what a program registers: `view`, `animation`), read with `from`, `start`, `seconds`, a `dissolve` and `with` (the source's own, kept as written). Music and sounds are laid under it from the project's modules, or from a timeline's audio track. Problems are reported at their JSON pointer, line and column, and `write_description` writes a film back as itself.

## The command `video`

`meng.video.tool` is the subject `video` behind the tool kernel's entries (and `video mcp`).

```sh
video render src/film.ts --out film.webm       # VP9 and Opus; .weba, .y4m + .wav, .wav or shots/
video still  src/film.ts#teaser --at 2.5 --out f.png
video check  src/film.ts                       # problems at their lines, or size, rate and counts
video probe  intro.webm
video timing --fps 30000/1001 --frames 5
```

`--device` is `auto`, `gpu` or `cpu`; the answer says what drew. A device's picture matches the CPU's to the eye, not to the byte, and the CPU's is the same bytes everywhere. Sources that need an interface or a renderer are composed by `meng` (`meng video render`), since this project does not know omui. A project's films are also a design (`meng.video.tool.design`, subject `film`): shots, music, cues and effects written where the code writes them, `preview` for a picture at a moment and `film.listen` for loudness and true peak. Catalogs: [video.ops.xdef.ts](../modules/kernel/video/tool/video.ops.xdef.ts), [film.ops.xdef.ts](../modules/kernel/video/tool/film.ops.xdef.ts).

## WebM

`meng.video.webm` is the encoder plugin and a decoder for round trips: VP9 and Opus in WebM, through `mwrap` (libvpx, libwebm, libopus; BSD-3-Clause, royalty-free). Pictures are tagged BT.709 and frames stamped on the rate's exact times. Pictures are encoded in runs, several at once, and the file is the same bytes however many threads work. Sound is 48 kHz, with the codec delay and discard padding set so a player hears exactly the samples that went in. `.weba` is the sound alone. `encode_webm_chunked` caches runs by a key and re-encodes only what changed. A file with sound is compared within a tolerance, since Opus is floating point. The libvpx build is portable C without SIMD.

## Tests

`tests/video_test.cpp` (timing over ten minutes at 24, 30, 60 and 30000/1001, conversion, the card, pinned bytes), `tool/tests` and `webm/tests` (round trips, every frame back at its time, lossless, chunks). Trace category `video`.
