// omui's data modules evaluated (omui.lang.ts:define): the tool kernel's evaluator with omui's define modules.
module omui.lang.ts;

import std;
import mlibs.ts;

namespace omui::lang::ts {

std::expected<mlibs::ts::Data, mlibs::ts::TsFailure> evaluate(const std::filesystem::path& file, mlibs::ts::DataOptions options) {
    return mlibs::ts::evaluate(file, data_options(std::move(options)));
}

std::expected<mlibs::ts::Data, mlibs::ts::TsFailure> evaluate_source(std::string_view source, std::string_view name, mlibs::ts::DataOptions options) {
    return mlibs::ts::evaluate_source(source, name, data_options(std::move(options)));
}

}  // namespace omui::lang::ts
