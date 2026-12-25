// mlibs.delivery:assets — references by content, blocks kept once, a pack's resolver (see assets.cppm).
module mlibs.delivery;

import std;
import mcpplibs.os;
import mlibs.hash;

namespace mlibs::delivery {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;

std::optional<std::string> check(const AssetRef& reference) {
    if (reference.kind.empty()) return std::string("an asset's reference names its kind (`mesh`, `texture`, `sound` …)");
    const std::string_view hex = std::string_view(reference.hash).substr(std::min<std::size_t>(7, reference.hash.size()));
    if (!reference.hash.starts_with("sha256:") || hex.size() != 64 ||
        !std::ranges::all_of(hex, [](char letter) { return (letter >= '0' && letter <= '9') || (letter >= 'a' && letter <= 'f'); }))
        return std::format("`{}` is no hash: \"sha256:\" and 64 lower-case hexadecimal digits", reference.hash);
    return std::nullopt;
}

std::string hash_of(std::string_view bytes) { return "sha256:" + mlibs::hash::sha256_hex(bytes); }

// (The long spelling: a hash makes a deep name, and Windows has a limit on others.)
Blocks::Blocks(fs::path directory) : directory_(os::fs::extended(directory)) {}

fs::path Blocks::where(std::string_view hash) const {
    const std::string_view hex = hash.starts_with("sha256:") ? hash.substr(7) : hash;
    return directory_ / std::string(hex.substr(0, 2)) / std::string(hex);
}

bool Blocks::has(std::string_view hash) const {
    std::error_code ignored;
    return hash.size() == 7 + 64 && fs::exists(where(hash), ignored);
}

std::expected<std::string, std::string> Blocks::put(std::string_view bytes) {
    const std::string hash = hash_of(bytes);
    if (has(hash)) return hash;  // the same content, kept once
    const fs::path file = where(hash);
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    if (auto written = os::fs::write_atomic(file, bytes); !written) return std::unexpected(std::format("blocks: {} not written", os::fs::utf8(file)));
    return hash;
}

std::expected<std::string, std::string> Blocks::get(std::string_view hash, bool verify) const {
    if (!has(hash)) return std::unexpected(std::format("no block {} in {}", hash, os::fs::utf8(directory_)));
    auto read = os::fs::read(where(hash));
    if (!read) return std::unexpected(std::format("blocks: {} does not read", os::fs::utf8(where(hash))));
    std::string bytes(*read);
    if (verify && hash_of(bytes) != hash) return std::unexpected(std::format("the block {} reads as another: its file is damaged", hash));
    return bytes;
}

std::vector<std::pair<std::string, std::uint64_t>> Blocks::blocks() const {
    std::vector<std::pair<std::string, std::uint64_t>> out;
    std::error_code error;
    for (fs::directory_iterator shelf(directory_, error), end; !error && shelf != end; shelf.increment(error)) {
        const std::string shelf_name = os::fs::utf8(shelf->path().filename());
        if (!shelf->is_directory() || shelf_name.size() != 2) continue;
        for (fs::directory_iterator block(shelf->path(), error), last; !error && block != last; block.increment(error)) {
            const std::string name = os::fs::utf8(block->path().filename());
            if (name.size() == 64 && name.starts_with(shelf_name)) out.emplace_back("sha256:" + name, block->file_size(error));
        }
    }
    std::ranges::sort(out);
    return out;
}

std::expected<void, std::string> Blocks::drop(std::string_view hash) {
    if (!has(hash)) return std::unexpected(std::format("no block {} to take out", hash));
    std::error_code error;
    fs::remove(where(hash), error);
    if (error) return std::unexpected(std::format("blocks: {} stays: {}", os::fs::utf8(where(hash)), error.message()));
    return {};
}

PackResolver::PackResolver(fs::path directory) : blocks_(std::move(directory)) {}

std::expected<std::string, std::string> PackResolver::load(const AssetRef& reference, std::string_view platform) {
    if (const auto problem = check(reference)) return std::unexpected(*problem);
    const Blocks derived(blocks_.directory() / "derived" / std::string(platform));
    auto bytes = derived.has(reference.hash) ? derived.get(reference.hash) : blocks_.get(reference.hash, true);
    if (!bytes) return std::unexpected(std::format("the pack has no {} {}: {}", reference.kind, reference.hash, bytes.error()));
    held_.push_back(reference);
    return bytes;
}

bool PackResolver::has(const AssetRef& reference) const { return !check(reference) && blocks_.has(reference.hash); }

void PackResolver::release(const AssetRef& reference) {
    if (const auto found = std::ranges::find(held_, reference); found != held_.end()) held_.erase(found);
}

std::expected<void, std::string> write_pack(const fs::path& directory, std::span<const AssetRef> references,
                                            const std::function<std::optional<std::string>(const AssetRef&)>& bytes_of,
                                            std::span<const std::pair<std::string, Derive>> platforms) {
    Blocks pack(directory);
    for (const AssetRef& reference : references) {
        if (const auto problem = check(reference)) return std::unexpected(*problem);
        const auto bytes = bytes_of(reference);
        if (!bytes) return std::unexpected(std::format("no block given for {} {}", reference.kind, reference.hash));
        if (hash_of(*bytes) != reference.hash) return std::unexpected(std::format("the block given for {} is another's", reference.hash));
        if (auto kept = pack.put(*bytes); !kept) return std::unexpected(kept.error());
        for (const auto& [platform, derive] : platforms) {
            const auto made = derive(reference, *bytes);
            if (!made) continue;
            const fs::path file = Blocks(directory / "derived" / platform).where(reference.hash);
            std::error_code error;
            fs::create_directories(file.parent_path(), error);
            if (auto written = os::fs::write_atomic(file, *made); !written)
                return std::unexpected(std::format("the pack: {} not written", os::fs::utf8(file)));
        }
    }
    return {};
}

}  // namespace mlibs::delivery
