module omui.core;

import std;
import mlibs.input;

namespace omui {

namespace {

std::atomic<std::uint8_t> followed{static_cast<std::uint8_t>(Platform::freedesktop)};  // the platform whose conventions hold

bool iequal(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::ranges::equal(a, b, [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

}  // namespace

void set_platform(Platform platform) noexcept {
    followed.store(static_cast<std::uint8_t>(platform));
    mlibs::input::set_primary_modifier(conventions(platform).primary);  // what `Mod` means in every binding
}
Platform current_platform() noexcept { return static_cast<Platform>(followed.load()); }
std::optional<Platform> parse_platform(std::string_view text) noexcept {
    for (const Platform platform : {Platform::freedesktop, Platform::windows, Platform::macos, Platform::ios, Platform::android})
        if (iequal(name(platform), text)) return platform;
    if (iequal(text, "linux")) return Platform::freedesktop;
    return std::nullopt;
}

}  // namespace omui
