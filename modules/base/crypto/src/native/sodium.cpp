// mlibs.crypto over libsodium (mwrap's collection): the random source, constant-time comparison,
// wiping, Ed25519 and the AEADs. libsodium is started once, before the first call that needs it.
module mlibs.crypto;

import std;
import mcpplibs.mwrap.libsodium;

namespace mlibs::crypto {

namespace {

using namespace mcpplibs::mwrap::libsodium::macros;

void ready() {
    static const int started = sodium_init();  // 0, or 1 when it was already; -1 cannot be used
    if (started < 0)
        std::abort();  // no random source: nothing here may run without one
}

Error error(Error::Code code, std::string message) {
    return {code, std::move(message)};
}

}  // namespace

std::string Error::text() const {
    constexpr std::array<std::string_view, 5> names{"refused", "malformed", "unavailable",
                                                    "not found", "failed"};
    return std::format("{}: {}", names[static_cast<std::size_t>(code)], message);
}

std::string to_hex(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        out += digits[byte >> 4];
        out += digits[byte & 15];
    }
    return out;
}

Result<std::vector<std::uint8_t>> from_hex(std::string_view text) {
    const auto digit = [](char each) -> int {
        if (each >= '0' && each <= '9')
            return each - '0';
        if (each >= 'a' && each <= 'f')
            return each - 'a' + 10;
        if (each >= 'A' && each <= 'F')
            return each - 'A' + 10;
        return -1;
    };
    if (text.size() % 2 != 0)
        return std::unexpected(error(Error::Code::malformed,
                                     std::format("hex of odd length ({} digits)", text.size())));
    std::vector<std::uint8_t> out(text.size() / 2);
    for (std::size_t at = 0; at < out.size(); ++at) {
        const int high = digit(text[2 * at]), low = digit(text[2 * at + 1]);
        if (high < 0 || low < 0)
            return std::unexpected(
                error(Error::Code::malformed,
                      std::format("not hex at character {}", 2 * at + (high < 0 ? 0 : 1))));
        out[at] = static_cast<std::uint8_t>(high * 16 + low);
    }
    return out;
}

void random(std::span<std::uint8_t> out) {
    ready();
    randombytes_buf(out.data(), out.size());
}

std::vector<std::uint8_t> random(std::size_t count) {
    std::vector<std::uint8_t> out(count);
    random(out);
    return out;
}

bool equal(std::span<const std::uint8_t> left, std::span<const std::uint8_t> right) {
    return left.size() == right.size() &&
           (left.empty() || sodium_memcmp(left.data(), right.data(), left.size()) == 0);
}

SecretBytes::SecretBytes(std::span<const std::uint8_t> bytes)
    : bytes_(bytes.begin(), bytes.end()) {}

SecretBytes::SecretBytes(SecretBytes&& other) noexcept : bytes_(std::move(other.bytes_)) {
    other.bytes_.clear();
}

SecretBytes& SecretBytes::operator=(SecretBytes&& other) noexcept {
    if (this != &other) {
        wipe();
        bytes_ = std::move(other.bytes_);
        other.bytes_.clear();
    }
    return *this;
}

SecretBytes::~SecretBytes() {
    wipe();
}

void SecretBytes::wipe() noexcept {
    if (!bytes_.empty())
        sodium_memzero(bytes_.data(), bytes_.size());
    bytes_.clear();
}

// --- Ed25519 ---

std::string PublicKey::hex() const {
    return to_hex(bytes);
}

Result<PublicKey> PublicKey::from(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != public_key_size)
        return std::unexpected(
            error(Error::Code::malformed, std::format("a public key of {} bytes (Ed25519's are {})",
                                                      bytes.size(), public_key_size)));
    PublicKey out;
    std::ranges::copy(bytes, out.bytes.begin());
    return out;
}

Result<PublicKey> PublicKey::from_hex(std::string_view text) {
    return crypto::from_hex(text).and_then(
        [](const std::vector<std::uint8_t>& bytes) { return from(bytes); });
}

std::string Signature::hex() const {
    return to_hex(bytes);
}

Result<Signature> Signature::from(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != signature_size)
        return std::unexpected(
            error(Error::Code::malformed, std::format("a signature of {} bytes (Ed25519's are {})",
                                                      bytes.size(), signature_size)));
    Signature out;
    std::ranges::copy(bytes, out.bytes.begin());
    return out;
}

Result<Signature> Signature::from_hex(std::string_view text) {
    return crypto::from_hex(text).and_then(
        [](const std::vector<std::uint8_t>& bytes) { return from(bytes); });
}

SigningKey SigningKey::generate() {
    std::array<std::uint8_t, seed_size> seed{};
    random(seed);
    auto key = from_seed(seed);
    sodium_memzero(seed.data(), seed.size());
    return std::move(*key);
}

Result<SigningKey> SigningKey::from_seed(std::span<const std::uint8_t> seed) {
    if (seed.size() != seed_size)
        return std::unexpected(
            error(Error::Code::malformed,
                  std::format("a seed of {} bytes (Ed25519's are {})", seed.size(), seed_size)));
    ready();
    std::array<std::uint8_t, crypto_sign_SECRETKEYBYTES> secret{};
    SigningKey out;
    crypto_sign_seed_keypair(out.public_.bytes.data(), secret.data(), seed.data());
    out.secret_ = SecretBytes(secret);
    sodium_memzero(secret.data(), secret.size());
    return out;
}

Signature SigningKey::sign(std::span<const std::uint8_t> message) const {
    Signature out;
    crypto_sign_detached(out.bytes.data(), nullptr, message.data(), message.size(),
                         secret_.view().data());
    return out;
}

Signature SigningKey::sign(std::string_view message) const {
    return sign(std::span(reinterpret_cast<const std::uint8_t*>(message.data()), message.size()));
}

SecretBytes SigningKey::seed() const {
    return SecretBytes(secret_.view().first(seed_size));
}

Result<void> verify(const PublicKey& key, std::span<const std::uint8_t> message,
                    const Signature& signature) {
    ready();
    if (crypto_sign_verify_detached(signature.bytes.data(), message.data(), message.size(),
                                    key.bytes.data()) != 0)
        return std::unexpected(
            error(Error::Code::refused,
                  "the signature is not this key's over this message (forged, altered, "
                  "or a key or signature that is not canonical)"));
    return {};
}

Result<void> verify(const PublicKey& key, std::string_view message, const Signature& signature) {
    return verify(key,
                  std::span(reinterpret_cast<const std::uint8_t*>(message.data()), message.size()),
                  signature);
}

// --- the AEADs ---

std::size_t nonce_size(Aead aead) noexcept {
    return aead == Aead::xchacha20_poly1305 ? crypto_aead_xchacha20poly1305_ietf_NPUBBYTES
                                            : crypto_aead_chacha20poly1305_ietf_NPUBBYTES;
}

AeadKey AeadKey::generate() {
    std::array<std::uint8_t, aead_key_size> bytes{};
    random(bytes);
    AeadKey out;
    out.key_ = SecretBytes(bytes);
    sodium_memzero(bytes.data(), bytes.size());
    return out;
}

Result<AeadKey> AeadKey::from(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != aead_key_size)
        return std::unexpected(
            error(Error::Code::malformed, std::format("an AEAD key of {} bytes (it takes {})",
                                                      bytes.size(), aead_key_size)));
    AeadKey out;
    out.key_ = SecretBytes(bytes);
    return out;
}

namespace {

Result<void> sizes(Aead aead, std::span<const std::uint8_t> key,
                   std::span<const std::uint8_t> nonce) {
    if (key.size() != aead_key_size)
        return std::unexpected(
            error(Error::Code::malformed,
                  std::format("a key of {} bytes (it takes {})", key.size(), aead_key_size)));
    if (nonce.size() != nonce_size(aead))
        return std::unexpected(
            error(Error::Code::malformed,
                  std::format("a nonce of {} bytes ({} takes {})", nonce.size(),
                              aead == Aead::xchacha20_poly1305 ? "XChaCha20-Poly1305"
                                                               : "ChaCha20-Poly1305",
                              nonce_size(aead))));
    return {};
}

}  // namespace

Result<std::vector<std::uint8_t>> encrypt(Aead aead, std::span<const std::uint8_t> key,
                                          std::span<const std::uint8_t> nonce,
                                          std::span<const std::uint8_t> message,
                                          std::span<const std::uint8_t> associated) {
    if (auto checked = sizes(aead, key, nonce); !checked)
        return std::unexpected(checked.error());
    ready();
    std::vector<std::uint8_t> out(message.size() + aead_tag_size);
    unsigned long long written = 0;
    const auto run = aead == Aead::xchacha20_poly1305 ? crypto_aead_xchacha20poly1305_ietf_encrypt
                                                      : crypto_aead_chacha20poly1305_ietf_encrypt;
    run(out.data(), &written, message.data(), message.size(), associated.data(), associated.size(),
        nullptr, nonce.data(), key.data());
    out.resize(static_cast<std::size_t>(written));
    return out;
}

Result<std::vector<std::uint8_t>> decrypt(Aead aead, std::span<const std::uint8_t> key,
                                          std::span<const std::uint8_t> nonce,
                                          std::span<const std::uint8_t> ciphertext,
                                          std::span<const std::uint8_t> associated) {
    if (auto checked = sizes(aead, key, nonce); !checked)
        return std::unexpected(checked.error());
    if (ciphertext.size() < aead_tag_size)
        return std::unexpected(
            error(Error::Code::malformed, std::format("{} bytes: shorter than the {}-byte tag",
                                                      ciphertext.size(), aead_tag_size)));
    ready();
    std::vector<std::uint8_t> out(ciphertext.size() - aead_tag_size);
    unsigned long long written = 0;
    const auto run = aead == Aead::xchacha20_poly1305 ? crypto_aead_xchacha20poly1305_ietf_decrypt
                                                      : crypto_aead_chacha20poly1305_ietf_decrypt;
    if (run(out.data(), &written, nullptr, ciphertext.data(), ciphertext.size(), associated.data(),
            associated.size(), nonce.data(), key.data()) != 0)
        return std::unexpected(
            error(Error::Code::refused,
                  "not authentic: the ciphertext, its tag, the nonce, the key or the "
                  "associated data is not what was sealed"));
    out.resize(static_cast<std::size_t>(written));
    return out;
}

std::vector<std::uint8_t> seal(const AeadKey& key, std::span<const std::uint8_t> message,
                               std::span<const std::uint8_t> associated) {
    std::vector<std::uint8_t> nonce = random(nonce_size(Aead::xchacha20_poly1305));
    auto body = encrypt(Aead::xchacha20_poly1305, key.view(), nonce, message, associated);
    nonce.insert(nonce.end(), body->begin(), body->end());
    return nonce;
}

Result<std::vector<std::uint8_t>> open(const AeadKey& key, std::span<const std::uint8_t> sealed,
                                       std::span<const std::uint8_t> associated) {
    const std::size_t nonce_bytes = nonce_size(Aead::xchacha20_poly1305);
    if (sealed.size() < nonce_bytes + aead_tag_size)
        return std::unexpected(error(Error::Code::malformed,
                                     std::format("{} bytes: shorter than a nonce and a tag ({})",
                                                 sealed.size(), nonce_bytes + aead_tag_size)));
    return decrypt(Aead::xchacha20_poly1305, key.view(), sealed.first(nonce_bytes),
                   sealed.subspan(nonce_bytes), associated);
}

}  // namespace mlibs::crypto
