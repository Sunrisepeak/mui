// An application's page reads its data as its build evaluated it (omui.lang.ts:define): evaluating a module there would
// carry an engine to every page. A program that is a tool in a page (a workbench) asks mlibs.ts, with `data_options`.
module omui.lang.ts;

import std;
import mlibs.ts;

namespace omui::lang::ts {

namespace {
constexpr std::string_view not_here = "data modules are evaluated by a build or a tool, not in an application's page";
}

std::expected<mlibs::ts::Data, mlibs::ts::TsFailure> evaluate(const std::filesystem::path&, mlibs::ts::DataOptions) {
    return std::unexpected(mlibs::ts::TsFailure{mlibs::ts::TsError::not_here, std::string(not_here)});
}

std::expected<mlibs::ts::Data, mlibs::ts::TsFailure> evaluate_source(std::string_view, std::string_view, mlibs::ts::DataOptions) {
    return std::unexpected(mlibs::ts::TsFailure{mlibs::ts::TsError::not_here, std::string(not_here)});
}

}  // namespace omui::lang::ts
