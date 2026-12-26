module mstudio.project.designers;

import std;
import mcpplibs.os;
import mlibs.hash;
import :files;
import :designer_manifests;

namespace mstudio {

std::expected<std::filesystem::path, std::string> designers(const std::filesystem::path& cache) {
    namespace fs = mcpplibs::os::fs;
    mlibs::hash::Fnv1a hash;
    for (const auto& [name, text] : designer_files) hash.str(name).str(text);
    for (const auto& [name, text] : designer_manifests) hash.str(name).str(text);
    const std::filesystem::path directory = cache / std::format("designers-{:016x}", hash.value()), whole = directory / "whole";
    std::error_code error;
    if (std::filesystem::exists(fs::extended(whole), error)) return directory;
    const auto put = [](const std::filesystem::path& file, std::string_view text) -> std::expected<void, std::string> {
        std::error_code failed;
        std::filesystem::create_directories(fs::extended(file.parent_path()), failed);
        if (failed) return std::unexpected(std::format("{}: {}", fs::utf8(file.parent_path()), failed.message()));
        if (const auto written = fs::write_atomic(file, text); !written) return std::unexpected(std::format("{}: {}", fs::utf8(file), written.error().message()));
        return {};
    };
    for (const auto& [name, text] : designer_files)
        if (auto written = put(directory / fs::from_utf8(name), text); !written) return std::unexpected(std::move(written.error()));
    // The manifests as the build evaluated them: a first opening evaluates none.
    for (const auto& [name, text] : designer_manifests)
        if (auto written = put(directory / fs::from_utf8(name), text); !written) return std::unexpected(std::move(written.error()));
    // Last: a directory without it is one a program did not finish, laid again.
    if (auto written = put(whole, ""); !written) return std::unexpected(std::move(written.error()));
    return directory;
}

}  // namespace mstudio
