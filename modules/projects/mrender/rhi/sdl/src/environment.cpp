// mrender.rhi.sdl's options from the environment (api.cppm): one place reads the variables `omui-devtools gpu` sets.
module mrender.rhi.sdl.api;

import std;
import mcpplibs.os;

namespace mrender::rhi::sdl {

Options environment_options(Options base) {
    if (auto library = mcpplibs::os::env::get("OMUI_VULKAN_LIBRARY")) base.vulkan_library = *library;
    if (auto video = mcpplibs::os::env::get("OMUI_GPU_VIDEO_DRIVER")) base.video_driver = *video;
    return base;
}

std::expected<Drawer, std::string> drawer(std::string_view asked, ShaderFormats formats) {
    if (asked == "cpu") return Drawer{.device = nullptr, .name = "cpu", .why = {}};
    if (asked != "auto" && asked != "gpu") return std::unexpected(std::format("a picture is drawn by `auto`, `gpu` or `cpu`, not `{}`", asked));
    Options options;
    options.formats = formats, options.hardware_only = asked == "auto";
    // Off the screen where the system draws without one; Metal is made by the screen's own driver alone.
    if constexpr (mcpplibs::os::is_linux) options.video_driver = "offscreen";
    auto made = create(environment_options(std::move(options)));
    if (made && asked == "auto" && (*made)->caps().software) made = mlibs::rhi::fail(mlibs::rhi::Errc::unsupported, std::format("{} draws on the CPU itself", (*made)->caps().device));
    if (made) {
        std::string name = (*made)->caps().device;
        return Drawer{.device = std::move(*made), .name = std::move(name), .why = {}};
    }
    if (asked == "gpu") return std::unexpected(std::format("no device draws here: {} (`cpu` draws on the CPU)", made.error().message));
    return Drawer{.device = nullptr, .name = "cpu", .why = made.error().message};
}

bool device_required() { return mcpplibs::os::env::get("OMUI_REQUIRE_GPU") == "1"; }

VulkanDriverChoice vulkan_driver_choice(std::span<const std::uint32_t> pci_vendors) {
    // The drivers' file names by vendor (Mesa's and the vendors' own, as the distributions install them).
    static constexpr std::array<std::pair<std::uint32_t, std::string_view>, 6> by_vendor{{
        {0x10de, "nvidia_icd*,10_nvidia*,nouveau_icd*"},
        {0x1002, "radeon_icd*,amd_icd*"},
        {0x8086, "intel_icd*,intel_hasvk_icd*"},
        {0x1af4, "virtio_icd*"},
        {0x5143, "freedreno_icd*"},
        {0x13b5, "panfrost_icd*"},
    }};
    std::string globs;
    bool all_known = !pci_vendors.empty();
    for (const std::uint32_t vendor : pci_vendors) {
        const auto known = std::ranges::find(by_vendor, vendor, &std::pair<std::uint32_t, std::string_view>::first);
        if (known == by_vendor.end()) {
            all_known = false;
            break;
        }
        if (!globs.contains(known->second)) globs += std::format("{}{}", globs.empty() ? "" : ",", known->second);
    }
    if (all_known) return {"VK_LOADER_DRIVERS_SELECT", std::move(globs)};
    return {"VK_LOADER_DRIVERS_DISABLE", "lvp_icd*,*swiftshader*"};
}

std::optional<std::filesystem::path> linked_driver(std::string_view maps, std::span<const std::filesystem::path> homes) {
    // Its C library's place: `…/xpkgs/xim-x-glibc/<version>/lib64/libc.so.6`.
    const std::size_t package = maps.find("/xpkgs/xim-x-glibc/");
    if (package == std::string_view::npos) return std::nullopt;
    std::vector<std::filesystem::path> places(homes.begin(), homes.end());
    const std::size_t line = maps.rfind('\n', package) + 1, path = maps.find('/', line);
    places.push_back(mcpplibs::os::fs::from_utf8(maps.substr(path, package - path + std::string_view("/xpkgs").size())));
    std::optional<std::filesystem::path> newest;
    std::filesystem::file_time_type when;
    for (const std::filesystem::path& place : places) {
        std::error_code error;
        for (const auto& version : std::filesystem::directory_iterator(place / "xim-x-nvidia-gl-host-link", error)) {
            const std::filesystem::path manifest = version.path() / "share" / "vulkan" / "icd.d" / "10_nvidia.json";
            const auto written = std::filesystem::last_write_time(manifest, error);
            if (error || (newest && written <= when)) continue;
            newest = manifest, when = written;
        }
    }
    return newest;
}

std::optional<std::filesystem::path> linked_driver() {
    if constexpr (!mcpplibs::os::is_linux) return std::nullopt;
    const auto maps = mcpplibs::os::fs::read("/proc/self/maps");
    if (!maps) return std::nullopt;
    std::vector<std::filesystem::path> homes;
    if (const auto home = mcpplibs::os::env::get("XLINGS_HOME")) homes.push_back(mcpplibs::os::fs::from_utf8(*home) / "data" / "xpkgs");
    if (const auto home = mcpplibs::os::env::get("HOME")) homes.push_back(mcpplibs::os::fs::from_utf8(*home) / ".xlings" / "data" / "xpkgs");
    return linked_driver(std::string_view(*maps), homes);
}

std::vector<std::uint32_t> display_vendors() {
    std::vector<std::uint32_t> out;
    if constexpr (mcpplibs::os::is_linux) {
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator("/sys/class/drm", error)) {
            // card0, card1 … (not their connectors, card0-HDMI-A-1).
            const std::string name = mcpplibs::os::fs::utf8(entry.path().filename());
            if (!name.starts_with("card") || name.find('-') != std::string::npos) continue;
            const auto text = mcpplibs::os::fs::read(entry.path() / "device" / "vendor");
            if (!text) continue;  // a platform device: no PCI vendor
            unsigned vendor = 0;
            const std::string_view hex = std::string_view(*text).substr(text->starts_with("0x") ? 2 : 0);
            if (std::from_chars(hex.data(), hex.data() + hex.size(), vendor, 16).ec != std::errc{}) continue;
            if (std::ranges::find(out, vendor) == out.end()) out.push_back(vendor);
        }
    }
    return out;
}

}  // namespace mrender::rhi::sdl
