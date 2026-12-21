// A signing key kept by the system's keyring (mcpplibs.os): its 32-byte seed, as hex, under a
// service and an account. Nothing here waits for a person: a locked store is `unavailable`.
module mlibs.crypto;

import std;
import mcpplibs.os;

namespace mlibs::crypto {

namespace keyring_store = mcpplibs::os::keyring;

namespace {

Error from_os(const mcpplibs::os::error& failure, std::string_view doing) {
    using mcpplibs::os::errc;
    switch (failure.code) {
        case errc::not_found:
            return {Error::Code::not_found, std::format("{}: no key under that name", doing)};
        case errc::again:
            return {Error::Code::unavailable, std::format("{}: the keyring is locked: ask the "
                                                          "person to unlock it, then try again",
                                                          doing)};
        case errc::not_supported:
            return {Error::Code::unavailable,
                    std::format("{}: no keyring on this target (the Web): keep the key elsewhere",
                                doing)};
        case errc::permission:
            return {Error::Code::unavailable,
                    std::format("{}: the keyring refuses this program", doing)};
        default:
            return {Error::Code::failed, std::format("{}: {}", doing, failure.message())};
    }
}

}  // namespace

Result<std::string> keyring() {
    const auto store = keyring_store::available();
    if (!store) {
        if (store.error().code == mcpplibs::os::errc::not_found)
            return std::unexpected(
                Error{Error::Code::unavailable,
                      "no keyring in this session (no Secret Service, Keychain or Credential "
                      "Manager reachable): keep the key elsewhere"});
        return std::unexpected(from_os(store.error(), "the keyring"));
    }
    return std::string(keyring_store::name(*store));
}

Result<void> store(const SigningKey& key, const KeyName& name) {
    const SecretBytes seed = key.seed();
    std::string text = to_hex(seed.view());
    const auto kept = keyring_store::put({name.service, name.account}, text);
    std::ranges::fill(text, '\0');
    if (!kept)
        return std::unexpected(from_os(kept.error(), "keeping the key"));
    return {};
}

Result<SigningKey> load(const KeyName& name) {
    const auto secret = keyring_store::get({name.service, name.account});
    if (!secret)
        return std::unexpected(from_os(secret.error(), "loading the key"));
    auto seed = from_hex(secret->view());
    if (!seed || seed->size() != seed_size)
        return std::unexpected(
            Error{Error::Code::malformed,
                  std::format("the keyring holds something under {}/{} that is not a "
                              "signing key's seed",
                              name.service, name.account)});
    auto key = SigningKey::from_seed(*seed);
    std::ranges::fill(*seed, std::uint8_t{0});
    return key;
}

Result<void> forget(const KeyName& name) {
    if (const auto removed = keyring_store::remove({name.service, name.account}); !removed)
        return std::unexpected(from_os(removed.error(), "forgetting the key"));
    return {};
}

}  // namespace mlibs::crypto
