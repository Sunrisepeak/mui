// meng.video — frames and a sound track encoded on exact frame and sample
// counts (D-86): the frame pipeline with "present" swapped for "encode".
//
// A video is frames from a source (`FrameSource`: the sync card, PNG files,
// or a host's — the omui command line renders an openmui view headless) and
// a sound track (meng.audio's offline render), handed to encoders frame by
// frame: frame i with exactly the samples that play under it. Encoders are
// plugins (`Encoder`); built in, with no third-party code but openmui.image's
// PNG: a PNG sequence, Y4M (raw YUV 4:2:0, BT.709, integer conversion) and
// WAV. A compressed format is a plugin package (meng.video.webm).
//
//   :timing       frame rates as fractions, a frame's first sample, exact
//   :picture      RGB ↔ Y'CbCr 4:2:0 (BT.709, limited range) in integers;
//                 Y4M read back; PSNR
//   :encode       sources, outputs, encoders, the built-ins and the driver
//   :card         the A/V sync and colour card: bars, a ramp, a sweep, the
//                 frame number and timecode, a flash and a beep each second
//   :description  a film as data (what `film({…})` gives), read with every
//                 problem at its line and column, written back as itself;
//                 its sound track rendered
export module meng.video;

import std;
export import :timing;
export import :picture;
export import :encode;
export import :card;
export import :description;

export namespace meng::video {

// The module "meng/video" as scripts import it (typescript/video.js), for a program that evaluates one where no workspace
// offers it (D-426).
[[nodiscard]] std::string_view typescript() noexcept;
[[nodiscard]] std::string_view typescript_types() noexcept;  // its declarations, for a type checker and an editor

}  // namespace meng::video
