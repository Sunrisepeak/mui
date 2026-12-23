// meng.audio — sound for openmui and its games (D-86): sounds as data,
// voices mixed into buses, each bus through its effects into the master,
// rendered a block at a time with nothing allocated, every sample a function
// of what was played and when — so an offline render is the same bits on
// every platform (a match's audio pinned like its pixels). Devices and
// codecs are plugins (`meng.audio.device`).
//
//   :mix    sounds (`sounds({…})` of "meng/audio"), effects, the mixer and its buses,
//           offline rendering, levels
//   :music  instruments (patches), pieces (`music({…})`) and the
//           sequencer that plays them, adaptive by intensity
export module meng.audio;

import std;
export import :mix;
export import :music;

export namespace meng::audio {

// The module "meng/audio" as scripts import it (typescript/audio.js), for a program that evaluates one where no workspace
// offers it (D-426).
[[nodiscard]] std::string_view typescript() noexcept;
[[nodiscard]] std::string_view typescript_types() noexcept;  // its declarations, for a type checker and an editor

}  // namespace meng::audio
