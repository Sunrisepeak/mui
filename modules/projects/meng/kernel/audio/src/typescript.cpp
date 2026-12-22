// The module "meng/audio" scripts import, as the build carried it (build.mcpp).
module meng.audio;

import std;
import :typescript;

namespace meng::audio {

std::string_view typescript() noexcept { return typescript_files.front().second; }

}  // namespace meng::audio
