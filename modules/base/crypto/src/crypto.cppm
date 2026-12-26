// mlibs.crypto — keys, signatures and authenticated encryption for every program of the repository,
// over libsodium (through mwrap's collection): an identity is an Ed25519 key, its signatures are
// deterministic (the same key and message give the same bytes), data is sealed with
// XChaCha20-Poly1305 under a random nonce, and a private key is kept in the system's keyring
// (mcpplibs.os). Secret bytes are held once and wiped when they go. Nothing here is a protocol of
// its own: the feature `noise` (`import mlibs.crypto.noise;`) is Noise's XX handshake by Noise-C.
//
//     auto key = mlibs::crypto::SigningKey::generate();
//     auto signature = key.sign(message);
//     if (mlibs::crypto::verify(key.public_key(), message, signature)) …;
//     auto sealed = mlibs::crypto::seal(box, message);         // nonce, ciphertext and tag
//     auto opened = mlibs::crypto::open(box, sealed);           // or why not
export module mlibs.crypto;

import std;

export namespace mlibs::crypto {

// Why an operation did not do what was asked; `text()` says it and what to do instead.
struct Error {
    enum class Code : std::uint8_t {
        refused,      // a signature that does not verify, a ciphertext or tag that is not authentic
        malformed,    // bytes of the wrong length or encoding (a key, a nonce, hex)
        unavailable,  // no keyring on this system or session, or it needs a person first
        not_found,    // no key under that name
        failed,       // the store or the library could not do it
    };
    Code code = Code::failed;
    std::string message;

    [[nodiscard]] std::string text() const;
};

template <class Value>
using Result = std::expected<Value, Error>;

// Bytes as lower-case hex, and back (an odd length or another character is malformed).
[[nodiscard]] std::string to_hex(std::span<const std::uint8_t> bytes);
[[nodiscard]] Result<std::vector<std::uint8_t>> from_hex(std::string_view text);

// Bytes from the system's random source (libsodium's: getrandom, arc4random, RtlGenRandom, the
// browser's crypto.getRandomValues).
void random(std::span<std::uint8_t> out);
[[nodiscard]] std::vector<std::uint8_t> random(std::size_t count);

// Equal in time that does not depend on where they differ.
[[nodiscard]] bool equal(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right);

// Secret bytes, held once: moved, never copied, and overwritten when they go.
class SecretBytes {
public:
    SecretBytes() = default;
    explicit SecretBytes(std::span<const std::uint8_t> bytes);
    SecretBytes(SecretBytes&& other) noexcept;
    SecretBytes& operator=(SecretBytes&& other) noexcept;
    SecretBytes(const SecretBytes&) = delete;
    SecretBytes& operator=(const SecretBytes&) = delete;
    ~SecretBytes();

    [[nodiscard]] std::span<const std::uint8_t> view() const noexcept {
        return bytes_;
    }
    [[nodiscard]] std::size_t size() const noexcept {
        return bytes_.size();
    }
    [[nodiscard]] bool empty() const noexcept {
        return bytes_.empty();
    }
private:
    void wipe() noexcept;
    std::vector<std::uint8_t> bytes_;
};

// --- signatures: Ed25519 (RFC 8032) ---

inline constexpr std::size_t public_key_size = 32, seed_size = 32, signature_size = 64;

struct PublicKey {
    std::array<std::uint8_t, public_key_size> bytes{};

    [[nodiscard]] std::string hex() const;
    // 32 bytes, or 64 hex digits.
    [[nodiscard]] static Result<PublicKey> from(std::span<const std::uint8_t> bytes);
    [[nodiscard]] static Result<PublicKey> from_hex(std::string_view text);
    // Not `= default`: GCC 16.1 crashes mangling a defaulted friend comparison of a module's class
    // where an importer compares (module_state::mangle).
    friend bool operator==(const PublicKey& left, const PublicKey& right) noexcept {
        return left.bytes == right.bytes;
    }
};

struct Signature {
    std::array<std::uint8_t, signature_size> bytes{};

    [[nodiscard]] std::string hex() const;
    [[nodiscard]] static Result<Signature> from(std::span<const std::uint8_t> bytes);
    [[nodiscard]] static Result<Signature> from_hex(std::string_view text);
    friend bool operator==(const Signature& left, const Signature& right) noexcept {
        return left.bytes == right.bytes;
    }
};

// An identity's private half: its 32-byte seed (what is stored), its public key.
class SigningKey {
public:
    // A new key from the random source.
    [[nodiscard]] static SigningKey generate();
    // The key a seed makes (RFC 8032's "secret key"): the same seed, the same key, everywhere.
    [[nodiscard]] static Result<SigningKey> from_seed(std::span<const std::uint8_t> seed);

    [[nodiscard]] const PublicKey& public_key() const noexcept {
        return public_;
    }
    // Deterministic: the same key and message give the same signature.
    [[nodiscard]] Signature sign(std::span<const std::uint8_t> message) const;
    [[nodiscard]] Signature sign(std::string_view message) const;
    // The seed, to store elsewhere (the keyring below keeps it for you).
    [[nodiscard]] SecretBytes seed() const;
    // libsodium's 64-byte secret key (the seed, then the public key), for the parts that take it.
    [[nodiscard]] std::span<const std::uint8_t> secret() const noexcept {
        return secret_.view();
    }
private:
    SigningKey() = default;
    SecretBytes secret_;
    PublicKey public_;
};

// Whether `signature` is `key`'s over `message`; refused otherwise (a forged or altered one, a
// key or signature that is not canonical, a key of small order).
[[nodiscard]] Result<void> verify(const PublicKey& key, std::span<const std::uint8_t> message,
                                  const Signature& signature);
[[nodiscard]] Result<void> verify(const PublicKey& key, std::string_view message,
                                  const Signature& signature);

// --- authenticated encryption ---

// The AEADs: XChaCha20-Poly1305 (24-byte nonces: random ones are safe; the default) and
// ChaCha20-Poly1305 as RFC 8439 has it (12-byte nonces: a counter's, never repeated under a key).
enum class Aead : std::uint8_t { xchacha20_poly1305, chacha20_poly1305_ietf };

inline constexpr std::size_t aead_key_size = 32, aead_tag_size = 16;
[[nodiscard]] std::size_t nonce_size(Aead aead) noexcept;

class AeadKey {
public:
    [[nodiscard]] static AeadKey generate();
    [[nodiscard]] static Result<AeadKey> from(std::span<const std::uint8_t> bytes);  // 32 bytes
    [[nodiscard]] std::span<const std::uint8_t> view() const noexcept {
        return key_.view();
    }
private:
    AeadKey() = default;
    SecretBytes key_;
};

// L0: XChaCha20-Poly1305 under a random nonce; the result is the nonce, the ciphertext and the tag,
// and `open` takes it whole. `associated` is authenticated, not encrypted.
[[nodiscard]] std::vector<std::uint8_t> seal(const AeadKey& key,
                                             std::span<const std::uint8_t> message,
                                             std::span<const std::uint8_t> associated = {});
[[nodiscard]] Result<std::vector<std::uint8_t>> open(const AeadKey& key,
                                                     std::span<const std::uint8_t> sealed,
                                                     std::span<const std::uint8_t> associated = {});

// L3: an AEAD with the caller's nonce (its size per `nonce_size`); the ciphertext then the tag.
[[nodiscard]] Result<std::vector<std::uint8_t>>
encrypt(Aead aead, std::span<const std::uint8_t> key, std::span<const std::uint8_t> nonce,
        std::span<const std::uint8_t> message, std::span<const std::uint8_t> associated = {});
[[nodiscard]] Result<std::vector<std::uint8_t>>
decrypt(Aead aead, std::span<const std::uint8_t> key, std::span<const std::uint8_t> nonce,
        std::span<const std::uint8_t> ciphertext, std::span<const std::uint8_t> associated = {});

// --- the keyring: a signing key kept by the system (mcpplibs.os.keyring) ---

// Where a key is kept: a service (the program, "mstudio") and an account (whose, "alice").
struct KeyName {
    std::string_view service;
    std::string_view account;
};

// Whether this system keeps keys now: the store's name ("Secret Service", "Keychain", "Credential
// Manager"), or why not (unavailable: no store in this session, locked, or none on this target —
// the Web; keep the key elsewhere, or ask the person to unlock and try again).
[[nodiscard]] Result<std::string> keyring();
// Keeps `key`'s seed under `name`, replacing what was there.
[[nodiscard]] Result<void> store(const SigningKey& key, const KeyName& name);
// The key under `name` (not_found when there is none).
[[nodiscard]] Result<SigningKey> load(const KeyName& name);
// Removes the key under `name` (not_found when there is none).
[[nodiscard]] Result<void> forget(const KeyName& name);

}  // namespace mlibs::crypto
