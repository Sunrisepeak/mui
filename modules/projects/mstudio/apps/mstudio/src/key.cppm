// mstudio.cli:key — the key a command signs with.
module mstudio.cli:key;

import std;
import mcpplibs.os;
import mlibs.crypto;

namespace mstudio::cli {

struct Key {
    mlibs::crypto::SigningKey   key;
    std::optional<std::string>  not_kept;  // why the keyring does not keep a key made now: the caller says it, or refuses
};

// The seed `file` holds as hex, else the keyring's key of `mstudio` under `account`, made there on first use.
std::expected<Key, std::string> key_of(const std::optional<std::string>& file, std::string_view account) {
    if (file) {
        const auto text = mcpplibs::os::fs::read(mcpplibs::os::fs::from_utf8(*file));
        if (!text) return std::unexpected(std::format("`--key {}`: {}", *file, text.error().message()));
        std::string hex = *text;
        while (!hex.empty() && (hex.back() == '\n' || hex.back() == '\r' || hex.back() == ' ')) hex.pop_back();
        const auto seed = mlibs::crypto::from_hex(hex);
        if (!seed) return std::unexpected(std::format("`--key {}`: its seed as 64 hexadecimal digits", *file));
        auto key = mlibs::crypto::SigningKey::from_seed(*seed);
        if (!key) return std::unexpected(std::format("`--key {}`: {}", *file, key.error().text()));
        return Key{std::move(*key), std::nullopt};
    }
    const mlibs::crypto::KeyName name{.service = "mstudio", .account = account};
    if (auto kept = mlibs::crypto::load(name)) return Key{std::move(*kept), std::nullopt};
    Key made{mlibs::crypto::SigningKey::generate(), std::nullopt};
    if (auto stored = mlibs::crypto::store(made.key, name); !stored) made.not_kept = stored.error().text();
    return made;
}

}  // namespace mstudio::cli
