module mlibs.apart;

import std;

namespace mlibs::apart {

namespace {

constexpr bool kind_character(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') ||
           character == '.' || character == '-' || character == '_';
}

}  // namespace

std::string mark(std::string_view kind, std::size_t length) {
    std::string out(prefix);
    out += kind;
    out += '\0';
    out += std::to_string(length);
    out += '\0';
    return out;
}

std::vector<Region> regions(std::span<const std::uint8_t> data) {
    const std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
    std::vector<Region> found;
    // The mark whose prefix ends at `at`, begun at `begins`: kept when it is one; where the search goes on.
    const auto read = [&](std::size_t begins, std::size_t at) {
        const std::size_t next = begins + 1, kind_from = at;
        while (at < text.size() && kind_character(text[at])) ++at;
        if (at == kind_from || at >= text.size() || text[at] != '\0') return next;
        const std::string_view kind = text.substr(kind_from, at - kind_from);
        const std::size_t digits_from = ++at;
        std::size_t length = 0;
        const auto [end, error] = std::from_chars(text.data() + digits_from, text.data() + text.size(), length);
        at = static_cast<std::size_t>(end - text.data());
        if (error != std::errc{} || at == digits_from || at >= text.size() || text[at] != '\0') return next;
        ++at;
        if (length > text.size() - at) return next;
        found.push_back({std::string(kind), begins, at, length});
        return at + length;
    };
    std::size_t from = 0;
    // A data segment may begin with a mark without its first byte: WebAssembly's memory packing drops runs of zeros,
    // and the mark's leading NUL goes with the zeros before it (the memory there is zero all the same).
    if (const std::string_view rest = prefix.substr(1); text.starts_with(rest)) from = read(0, rest.size());
    while (from < text.size()) {
        const std::size_t begins = text.find(prefix, from);
        if (begins == std::string_view::npos) break;
        from = read(begins, begins + prefix.size());
    }
    return found;
}

namespace {
std::atomic<Bring> installed{nullptr};
}  // namespace

void bring_with(Bring bring) noexcept { installed.store(bring); }

void bring_data() noexcept {
    if (const Bring bring = installed.load()) (void)bring(data_kind);
}

std::string_view present(std::string_view region) noexcept {
    // Read here, at run time, from where the region is: a reader's constant says what was linked, not what is there.
    if (region.empty() || region.front() != '\0') return region;
    const Bring bring = installed.load();
    if (bring && bring(data_kind) && region.front() != '\0') return region;
    return {};
}

}  // namespace mlibs::apart
