// mstudio:declared (declared.cppm): Meng Studio's kinds, declared in TypeScript, evaluated to their snapshots.
module mstudio;

import std;
import mlibs.json;
import mlibs.ts;
import mcpplibs.os;

namespace mstudio {

std::string define_module() {
    constexpr std::array<mlibs::ts::DefinedKind, 4> kinds{mlibs::ts::DefinedKind{"plugin", 1}, mlibs::ts::DefinedKind{"workbench", 1}, mlibs::ts::DefinedKind{"cases", 1},
                                                          mlibs::ts::DefinedKind{"requests", 1}};
    return mlibs::ts::define_module(kinds);
}

std::expected<std::string, std::vector<mlibs::json::Problem>> declared_snapshot(const std::filesystem::path& file, std::string_view kind, mlibs::ts::DataOptions beside) {
    const std::string name = mcpplibs::os::fs::utf8(file);
    const auto failed = [&](std::string text, std::string hint = {}) {
        return std::unexpected(std::vector<mlibs::json::Problem>{{.message = std::format("{}: {}", name, std::move(text)), .hint = std::move(hint)}});
    };
    if (name.ends_with(".json")) {
        auto text = mcpplibs::os::fs::read(file);
        if (!text) return failed(std::format("cannot be read: {}", text.error().message()));
        return std::move(*text);
    }
    const bool own = beside.modules.empty();
    beside.modules.push_back({std::string(define_name), define_module()});
    const auto data = mlibs::ts::evaluate(file, std::move(beside));
    if (!data) return failed(data.error().message);
    if (data->kind != kind)
        return failed(std::format("its default export is a `{}`, not a {}", data->kind, kind),
                      !own ? std::string() : std::format("export default define{}{}({{ … }}) from \"{}\"", static_cast<char>(std::toupper(static_cast<unsigned char>(kind.front()))), kind.substr(1), define_name));
    return data->snapshot();
}

}  // namespace mstudio
