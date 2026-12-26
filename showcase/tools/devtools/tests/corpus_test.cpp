// showcase-devtools bench sites: the markdown corpus every documents site is built from is what people wrote in the
// repository, at least 1 MiB, its files joined by a blank line.
import std;
import mcpplibs.mtest;
import showcase.devtools.bench;

using namespace mcpplibs::mtest;

namespace {

// The repository: the nearest directory above this file with `.xlings.json`.
std::filesystem::path root() {
    auto at = std::filesystem::path(std::source_location::current().file_name()).parent_path();
    while (at.has_parent_path() && at != at.parent_path() && !std::filesystem::exists(at / ".xlings.json")) at = at.parent_path();
    return at;
}

}  // namespace

static UTest cases{"devtools.bench.corpus", [] {
    "the markdown corpus is the repository's writing, at least 1 MiB"_test = [] {
        const std::string text = showcase::devtools::bench::corpus(root());
        expect(text.size() >= std::size_t{1} << 20);
        expect(text.contains("\n\n# ")) << "files joined by a blank line";
    };
}};
