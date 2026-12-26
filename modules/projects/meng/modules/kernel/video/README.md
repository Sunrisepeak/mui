# meng.video

Frames and a sound track encoded on exact frame and sample counts: a frame source, `meng.audio`'s offline render and encoder plugins. Integer arithmetic throughout, so an encode is the same bytes on every platform. Detail: [video](../../../docs/video.md).

```cpp
import meng.video;
namespace video = meng::video;

const video::Format format{.width = 1280, .height = 720, .timing = {{60, 1}, 48000}, .frames = 600};
video::Card card(format);                          // or a FrameSource of your own
video::DirectoryOutput out("render");
auto y4m = video::y4m_encoder("intro.y4m");
std::array<video::Encoder*, 1> encoders{y4m.get()};
auto done = video::encode(format, card, video::card_track(format), encoders, out);
```

| It offers | |
|---|---|
| Timing and pictures | Fractional frame rates on integer samples; BT.709 Y'CbCr 4:2:0; a round trip and `psnr` |
| Sources and encoders | The sync card and PNG files; Y4M, PNG sequence, WAV; more by plugin |
| Films | `film({...})` of `"meng/video"`, read with problems located: shots from several sources, dissolves, sound |
| Packages | [tool](tool) (the `video` command and the `film` design), [webm](webm) (VP9 and Opus) |

## Edges

Sources that need an interface or a renderer are composed by `meng`; this package draws nothing but the card and PNG files. Music placed in timeline clips at another start, point or level is refused.

`mcpp test -p meng.video` checks timing, conversion, the card, files and pinned bytes.
