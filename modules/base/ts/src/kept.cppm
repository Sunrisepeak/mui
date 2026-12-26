// mlibs.ts:kept — what modules evaluated to, kept between two runs of a program (`keep_evaluated`): the same texts give the
// same data, so a module that did not change is not run again.
export module mlibs.ts:kept;

import std;
import :data;

export namespace mlibs::ts {

// From now on, in this process: what `evaluate`, `evaluate_source` and `contents` give is kept in `directory`, one file a
// module asked for, and given again without running anything while every text it was made of is the same — the module's
// own, those it reached, the named modules' — and `made_by` too: who evaluates (a program's version, its build). A text in
// a write's place (`DataOptions::texts`) is always run. An empty directory: nothing is kept, as at first.
void keep_evaluated(std::filesystem::path directory, std::string made_by);

}  // namespace mlibs::ts

namespace mlibs::ts::kept {

// What is asked: which module or modules, and how; `text` where the caller has the module's own.
struct Asked {
    std::string what;
    std::string_view text;
    const DataOptions& options;
};
[[nodiscard]] std::optional<Data> data(const Asked& asked);
void keep(const Asked& asked, const Data& made, std::span<const std::filesystem::path> files);
[[nodiscard]] std::optional<Contents> contents(const Asked& asked);
void keep(const Asked& asked, const Contents& made);

}  // namespace mlibs::ts::kept
