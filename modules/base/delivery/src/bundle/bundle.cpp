module mlibs.delivery.bundle;

import std;
import mcpplibs.os;
import mlibs.crypto;
import mlibs.json;
import mlibs.delivery;
import mlibs.quote;

namespace mlibs::delivery {

namespace {

// A path that stays inside the bundle: parts of `/`, none empty, `.` or `..`, no `\` or drive.
bool inside(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.find('\\') != std::string_view::npos || path.find(':') != std::string_view::npos) return false;
    for (const auto part : std::views::split(path, '/')) {
        const std::string_view word(part.begin(), part.end());
        if (word.empty() || word == "." || word == "..") return false;
    }
    return true;
}

}  // namespace

std::expected<std::vector<BundledFile>, std::string> files_of(const std::filesystem::path& directory) {
    std::vector<BundledFile> out;
    std::error_code error;
    const std::filesystem::path root = mcpplibs::os::fs::extended(directory);  // the long spelling: a deep directory on Windows
    std::filesystem::recursive_directory_iterator walk(root, error);
    if (error) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(directory), error.message()));
    for (auto entry = walk; entry != std::filesystem::recursive_directory_iterator(); entry.increment(error)) {
        if (error) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(directory), error.message()));
        if (mcpplibs::os::fs::utf8(entry->path().filename()).starts_with('.')) {
            if (entry->is_directory()) entry.disable_recursion_pending();
            continue;
        }
        if (!entry->is_regular_file()) continue;
        auto bytes = mcpplibs::os::fs::read(entry->path());
        if (!bytes) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(entry->path()), bytes.error().message()));
        out.push_back({.path = mcpplibs::os::fs::generic_utf8(entry->path().lexically_relative(root)), .bytes = std::move(*bytes), .hash = {}});
    }
    std::ranges::sort(out, {}, &BundledFile::path);
    return out;
}

std::string write_bundle(const Bundle& bundle, const mlibs::crypto::SigningKey& key) {
    std::string manifest = std::format(R"({{"$format":"bundle@1","kind":{},"name":{},"version":{},"files":[)", mlibs::quote::json(bundle.kind),
                                       mlibs::quote::json(bundle.name), mlibs::quote::json(bundle.version));
    for (std::size_t index = 0; index < bundle.files.size(); ++index) {
        const BundledFile& file = bundle.files[index];
        manifest += std::format(R"({}{{"path":{},"bytes":{},"hash":"{}"}})", index ? "," : "", mlibs::quote::json(file.path), file.bytes.size(), hash_of(file.bytes));
    }
    manifest += "]}";
    std::string body = manifest + "\n" +
                       std::format(R"({{"publisher":"{}","signature":"{}"}})", key.public_key().hex(), key.sign(std::string_view(manifest)).hex()) + "\n";
    for (const BundledFile& file : bundle.files) body += file.bytes;
    return gzip(body, 9);
}

std::expected<Bundle, std::string> read_bundle(std::string_view file, std::optional<std::string_view> publisher) {
    // Whoever made it, and before its seal is read: no larger than a bundle is.
    constexpr std::size_t largest = std::size_t{1} << 30;
    auto body = gunzip(file, largest);
    if (!body) return std::unexpected(std::format("not a bundle: {}", body.error()));
    const std::size_t first = body->find('\n'), second = first == std::string::npos ? first : body->find('\n', first + 1);
    if (second == std::string::npos) return std::unexpected("not a bundle: a manifest and a seal, a line each, come first");
    const std::string_view manifest = std::string_view(*body).substr(0, first), seal = std::string_view(*body).substr(first + 1, second - first - 1);
    const std::string_view content = std::string_view(*body).substr(second + 1);
    auto sealed = mlibs::json::Document::parse(seal, "seal");
    if (!sealed) return std::unexpected(std::format("the seal: {}", sealed.error().text()));
    const std::string signer(sealed->root()["publisher"].text().value_or(""));
    const auto key = mlibs::crypto::PublicKey::from_hex(signer);
    const auto signature = mlibs::crypto::Signature::from_hex(sealed->root()["signature"].text().value_or(""));
    if (!key || !signature) return std::unexpected("the seal names no key or signature: a bundle is signed by its publisher");
    if (!mlibs::crypto::verify(*key, manifest, *signature)) return std::unexpected(std::format("the signature does not verify: the manifest was altered, or {} did not sign it", signer));
    if (publisher && *publisher != signer) return std::unexpected(std::format("signed by {}, not by the publisher asked ({})", signer, *publisher));
    auto read = mlibs::json::Document::parse(manifest, "manifest");
    if (!read) return std::unexpected(std::format("the manifest: {}", read.error().text()));
    const auto root = read->root();
    if (root["$format"].text() != "bundle@1") return std::unexpected("the manifest is no bundle@1");
    Bundle out{.kind = std::string(root["kind"].text().value_or("")), .name = std::string(root["name"].text().value_or("")),
               .version = std::string(root["version"].text().value_or("")), .files = {}, .publisher = signer};
    std::size_t at = 0;
    for (const auto& entry : root["files"].items()) {
        BundledFile one{.path = std::string(entry["path"].text().value_or("")), .bytes = {}, .hash = std::string(entry["hash"].text().value_or(""))};
        const auto size = entry["bytes"].integer();
        if (!inside(one.path)) return std::unexpected(std::format("{}: `{}` is no path inside the bundle", entry.pointer(), one.path));
        if (!size || *size < 0 || static_cast<std::uint64_t>(*size) > content.size() - at)
            return std::unexpected(std::format("{}: its bytes run past the bundle's end", entry.pointer()));
        one.bytes.assign(content.substr(at, static_cast<std::size_t>(*size)));
        at += static_cast<std::size_t>(*size);
        if (hash_of(one.bytes) != one.hash) return std::unexpected(std::format("{}: altered (its bytes are not its hash)", one.path));
        out.files.push_back(std::move(one));
    }
    if (at != content.size()) return std::unexpected(std::format("{} bytes after the last file: not what the manifest says", content.size() - at));
    return out;
}

std::expected<void, std::string> unpack(const Bundle& bundle, const std::filesystem::path& directory) {
    for (const BundledFile& file : bundle.files) {
        if (!inside(file.path)) return std::unexpected(std::format("`{}` is no path inside the bundle", file.path));
        const std::filesystem::path to = directory / mcpplibs::os::fs::from_utf8(file.path);
        std::error_code ignored;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(to.parent_path()), ignored);
        if (auto written = mcpplibs::os::fs::write(to, file.bytes); !written)
            return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(to), written.error().message()));
    }
    return {};
}

}  // namespace mlibs::delivery
