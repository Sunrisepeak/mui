// meng.system.org — the organisation's page (design 2026-12-17 §14, D-320): the facts of every repository of the
// split, read from this tree as each repository's own tools read them — its layer, tier and sentence (its identity),
// its packages by label (the label pages' inventory), its closure checklist (`closure`) — written as the data the
// page's design draws (system/org/design/app/progress.ts); then the page run in Meng Studio's player and its two
// boards captured as SVG through the agent endpoint into system/org/profile, and (asked) the organisation's
// repository updated.
export module meng.system.org;

import std;

export namespace meng::system::org {

inline constexpr std::string_view design_directory = "system/org/design";
inline constexpr std::string_view data_file = "system/org/design/app/progress.ts";
inline constexpr std::string_view pictures_directory = "system/org/profile";
inline constexpr std::string_view app_id = "engine.meng.org";  // the design's id (its manifest), at the agent endpoint

// One repository as the page draws it.
struct Repository {
    std::string name;
    int layer = 0;
    std::string tier;     // foundation, framework, engine, product
    std::string summary;  // its identity's sentence
    std::vector<std::string> parts;  // its packages' own names, in the workspace's order
    std::array<int, 3> labels{};     // its packages: stable, preview, experimental
    std::string closure;             // ten marks — p passed, o owed, e an exception, - not required; "" untracked
};

// Every repository an export writes, lowest first, with its facts; or why they cannot be read.
[[nodiscard]] std::expected<std::vector<Repository>, std::string> read(const std::filesystem::path& root);

// The data module the design imports: `updated` and `repositories`, in TypeScript.
[[nodiscard]] std::string written(const std::vector<Repository>& repositories, std::string_view date);

struct Asked {
    bool pictures = true;   // the boards captured (Meng Studio's player, its agent endpoint) after the data is written
    bool push = false;      // system/org made the organisation's .github repository's main
    std::string address = "https://github.com/meng-engine/.github";
};

// The data written, the boards drawn, the repository updated, as asked; what each did said on the standard output.
[[nodiscard]] int run(const std::filesystem::path& root, const Asked& asked);

}  // namespace meng::system::org
