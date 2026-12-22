// The module "hanim" scripts import, as the build carried it (build.mcpp).
module hanim.document;

import std;
import :typescript;

namespace hanim::document {

std::string_view typescript() noexcept { return typescript_files.front().second; }

}  // namespace hanim::document
