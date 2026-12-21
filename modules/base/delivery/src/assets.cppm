// mlibs.delivery:assets — an asset referenced by what it is, not where it lies (D-389; the world plan §5.5). A
// reference is `{kind, hash}` (`"mesh"`, `"sha256:<hex>"`); a resolver gives its bytes in the form a platform takes,
// loads on demand and lets go. Two resolvers keep one contract: a project's store while it is made (mstudio.assets),
// and a pack a release ships (`PackResolver`). Blocks are kept once by the hash of their content, each under
// `<hex[0:2]>/<hex>`; a form made for a platform beside them, `derived/<platform>/<hex>`. A kernel resolves through
// the contract and never knows which store answers.
//
//     mlibs::delivery::PackResolver pack("assets");
//     auto mesh = pack.load({"mesh", "sha256:3a7b…"}, "web");   // the Web's form when the pack has one, else the block
export module mlibs.delivery:assets;

import std;

export namespace mlibs::delivery {

struct AssetRef {
    std::string kind;  // "mesh", "texture", "sound", "animation" …
    std::string hash;  // "sha256:<64 hexadecimal digits>"
    [[nodiscard]] bool operator==(const AssetRef&) const = default;
};
// Why a reference is not one (a hash not `sha256:` and 64 hexadecimal digits, an empty kind); nothing when it is.
[[nodiscard]] std::optional<std::string> check(const AssetRef& reference);
// The hash of these bytes, as a reference names it.
[[nodiscard]] std::string hash_of(std::string_view bytes);

// Content kept once by its hash, in a directory: what a project's store and a pack share.
class Blocks {
public:
    explicit Blocks(std::filesystem::path directory);
    // The block of these bytes, kept if it was not: its hash.
    [[nodiscard]] std::expected<std::string, std::string> put(std::string_view bytes);
    // A block's bytes; `verify`: its hash checked against what is read. Error: none of that hash, or one that reads
    // as another (a damaged file).
    [[nodiscard]] std::expected<std::string, std::string> get(std::string_view hash, bool verify = false) const;
    [[nodiscard]] bool has(std::string_view hash) const;
    [[nodiscard]] std::filesystem::path where(std::string_view hash) const;
    // Every block kept, by hash, with its size in bytes, in order of hash.
    [[nodiscard]] std::vector<std::pair<std::string, std::uint64_t>> blocks() const;
    // A block taken out. Error: none of that hash, or it stays.
    std::expected<void, std::string> drop(std::string_view hash);
    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }

private:
    std::filesystem::path directory_;
};

// What a kernel loads assets through. Loading is not in a frame's path: a kernel asks between frames.
class Resolver {
public:
    virtual ~Resolver() = default;
    // The asset's bytes in the form `platform` takes ("linux", "web" …): its derived form when one is kept, else the
    // block. Error: the reference is not one, or no block answers it.
    [[nodiscard]] virtual std::expected<std::string, std::string> load(const AssetRef& reference, std::string_view platform) = 0;
    [[nodiscard]] virtual bool has(const AssetRef& reference) const = 0;
    // What `load` kept for it let go.
    virtual void release(const AssetRef& reference) {}
};

// A release's pack: blocks by hash in a directory, each form made for a platform in `derived/<platform>/`, each
// checked against its hash as it is loaded.
class PackResolver final : public Resolver {
public:
    explicit PackResolver(std::filesystem::path directory);
    [[nodiscard]] std::expected<std::string, std::string> load(const AssetRef& reference, std::string_view platform) override;
    [[nodiscard]] bool has(const AssetRef& reference) const override;
    void release(const AssetRef& reference) override;
    // How many loads are held (loaded and not let go).
    [[nodiscard]] std::size_t held() const noexcept { return held_.size(); }

private:
    Blocks blocks_;
    std::vector<AssetRef> held_;
};

// A form of an asset made for a platform from its block: nothing when the block serves that platform as it is.
using Derive = std::function<std::optional<std::string>(const AssetRef& reference, std::string_view block)>;

// A pack written into `directory`: each block named, by its bytes (`bytes_of`, checked against its hash), and the forms
// each platform's `Derive` makes beside them. Error: a reference that is not one, a block not given or not its hash.
[[nodiscard]] std::expected<void, std::string> write_pack(const std::filesystem::path& directory, std::span<const AssetRef> references,
                                                         const std::function<std::optional<std::string>(const AssetRef&)>& bytes_of,
                                                         std::span<const std::pair<std::string, Derive>> platforms = {});

}  // namespace mlibs::delivery
