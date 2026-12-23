# meng.video.webm

WebM for [meng.video](..): VP9 video and Opus sound in the container every browser plays, as an encoder plugin (`webm_encoder`), and a decoder that reads such a file back (`decode_webm`) for round trips, tools and tests. The libraries come through mwrap (D-83), imported only in the native unit: `mcpplibs.mwrap.libvpx` (libvpx 1.17.0 and libwebm 1.0.0.32 over `compat.libvpx` and `compat.libwebm`) and `mcpplibs.mwrap.opus` (libopus 1.6.1). All BSD-3-Clause; VP9 and Opus are royalty-free.

```cpp
import meng.video.webm;
namespace video = meng::video;

auto webm = video::webm_encoder("intro.webm", {.quality = 24, .speed = 5});
std::array<video::Encoder*, 1> encoders{webm.get()};
auto done = video::encode(format, frames, track, encoders, out);   // a .webm any browser plays

auto back = video::decode_webm(bytes);   // its frames (Y'CbCr 4:2:0) and times, its samples
```

- **Pictures**: meng.video's Y'CbCr 4:2:0 (BT.709, limited range, integer conversion), and the file says so — VP9's colour space and range, and WebM's Colour element (BT.709 matrix, primaries and transfer, broadcast range, chroma sited between its pixels), so ffmpeg and browsers show the colours that went in. Frame *i* is stamped at ⌊*i* · den / num⌋ s.
- **VP9** (`WebmOptions`): constant quality (`quality`, 0 best … 63) or a bit rate (`bitrate`, kb/s); `speed` (libvpx's cpu-used, 0 … 9); `realtime`; `lossless` (every Y'CbCr sample back); `keyframes` (the most frames between two).
- **In runs, several at once**: a film's pictures are encoded in runs, each begun with a key frame by a VP9 encoder of its own — a run is a shot's (`Format::cuts`: where another picture altogether begins, a key frame costs nothing), of 128 frames at the most, as far as libvpx goes without one. A picture is cut into as many columns as VP9 lets one of its width have (four at 1920), coded side by side. `threads` says how many work at it (nine cores in ten by default), and the file is the same bytes however many. Pictures waiting for their encoder take a gigabyte at the most.
- **Opus**: the sound track at 48 kHz, mono or stereo, in 20 ms packets at `audio_bitrate` kb/s. The encoder's look-ahead is the track's codec delay and the last packet's padding its discard padding, so a player hears exactly the samples that went in, from the first frame's time (ffmpeg decodes exactly as many). Any other rate is refused.
- **Reproducible**: track UIDs are given (mkvmuxer's own are random), and libvpx's portable C, a thread an encoder, writes the same video bytes on every platform: the tests pin a video-only file's hash. Opus is floating point, so a file with sound is compared within a tolerance.
- **The sound alone** (`WebmOptions::sound_only`, a `.weba`): no VP9 and no video track, the frames given not looked at, their samples encoded as with pictures (the same samples back); what a page plays beside its own pictures (a show's sound, AG8). `decode_webm` reads such a file: no frames, its samples.
- **Chunks** (`encode_webm_chunked`, D-54's fourth cache layer): the video put together from runs of `ChunkPlan::frames` frames (2 s at 60 fps by default), each begun with a key frame and encoded on its own by a VP9 encoder of its own, `at_once` at a time. Each is kept in a directory by its key: what its frames depend on, as the caller knows it (`key(first, count)`), with the format and the options. A chunk found there is copied and its frames are never drawn; the rest are drawn (`draw(first, count, threads)`, the workers shared among the chunks drawn), encoded and kept, written whole or not at all. The file is the same bytes whichever chunks were found and however many were encoded at once; the sound is encoded for the whole track each time.
- **Decoding**: `decode_webm` reads a WebM's VP9 frames (with their times) and its Opus sound (the codec delay and the discard padding taken off) — what the tests compare and `video probe` reports.

`tests/webm_test.cpp`: the sync card in, every frame back at its time above 38 dB, BT.709 limited range said, the video-only bytes pinned and the same twice; lossless every sample back; with sound at 30 and 30000/1001 fps exactly the samples that went in, each second's beep still within a millisecond of its flash frame's first sample, the tone above 15 dB SNR; a 44.1 kHz track refused; chunks: every one drawn the first time, none the second (the same file), an edited chunk alone drawn again (the file one encoded from nothing gives), three at once the same bytes.

Speed: libvpx's portable C (no SIMD yet: a later revision of compat.libvpx), 1920 × 804 at three frames a second an encoder; the runs make up for it on a machine of many cores; `speed` 6–9 and `realtime` are the fast paths.
