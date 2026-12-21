// mlibs.delivery.bundle — files distributed as one signed file (`bundle@1`; the plan 2026-12-21's WB4): a plugin's
// directory, a project's assets. The file is one gzip member of three parts: the manifest — what it is (kind, name,
// version) and each file's path, size and hash — as one line of JSON; the seal — the publisher's Ed25519 public key
// and its signature of the manifest's bytes — as a second line; then the files' bytes in the manifest's order. A
// reader checks the signature over the line as it came (no form made again to check), each file against its hash,
// each path inside the bundle, and that nothing is left over; a publisher it was told to expect is checked too.
//
//     const auto files = mlibs::delivery::files_of("plugins/notes");
//     const std::string sealed = mlibs::delivery::write_bundle({.kind = "plugin", .name = "notes", .version = "0.1.0", .files = *files}, key);
//     auto read = mlibs::delivery::read_bundle(sealed);   // read->publisher: who signed it, as hex
export module mlibs.delivery.bundle;

import std;
import mlibs.crypto;

export namespace mlibs::delivery {

struct BundledFile {
    std::string path;   // inside the bundle, `/` between its parts
    std::string bytes;
    std::string hash;   // "sha256:<hex>" (write_bundle fills it)
};

struct Bundle {
    std::string kind;     // what it is to the one that installs it: "plugin", "assets"
    std::string name, version;
    std::vector<BundledFile> files;
    std::string publisher;  // the signer's public key as hex (read_bundle fills it)
};

// A directory's files as a bundle's, in order of path; entries whose name begins with `.` (a history, a cache) are
// left out. Error: the directory cannot be read.
[[nodiscard]] std::expected<std::vector<BundledFile>, std::string> files_of(const std::filesystem::path& directory);

// The bundle's file, signed by `key`.
[[nodiscard]] std::string write_bundle(const Bundle& bundle, const mlibs::crypto::SigningKey& key);

// A bundle read and checked; given `publisher` (hex), signed by that key alone. Error: what is wrong and where — not a
// bundle, a signature that does not verify, another publisher, a file altered, a path that leaves the bundle.
[[nodiscard]] std::expected<Bundle, std::string> read_bundle(std::string_view file, std::optional<std::string_view> publisher = std::nullopt);

// Its files written under `directory` (made as needed). Error: one cannot be written.
[[nodiscard]] std::expected<void, std::string> unpack(const Bundle& bundle, const std::filesystem::path& directory);

}  // namespace mlibs::delivery
