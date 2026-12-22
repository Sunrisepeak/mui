// The module "meng/video" scripts import, as the build carried it (build.mcpp).
module meng.video;

import std;
import :typescript;

namespace meng::video {

std::string_view typescript() noexcept { return typescript_files.front().second; }

}  // namespace meng::video
