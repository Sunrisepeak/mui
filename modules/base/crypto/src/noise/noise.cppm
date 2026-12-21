// mlibs.crypto.noise (the feature `noise`) — a channel by the Noise Protocol Framework's XX
// handshake, by Noise-C over libsodium (mwrap's collection): two parties, each with a static
// Curve25519 key, run three messages and come out knowing each other's key and holding a cipher
// state each way. The handshake is not written here (D-376); this is a contract over it. A static
// key can be the one an Ed25519 identity converts to, so the key that signs is the party of the
// channel, and a peer is checked against the identity expected with `channel_key`.
//
//     auto me = noise::StaticKey::from_identity(identity);
//     auto handshake = noise::Handshake::initiator(me);
//     send(*handshake->write());  handshake->read(receive());  send(*handshake->write());
//     if (handshake->remote_key() != noise::channel_key(expected)) …;   // not who we meant
//     auto channel = handshake->split();  send(*channel->seal(message));
export module mlibs.crypto.noise;

import std;
export import mlibs.crypto;

namespace mlibs::crypto::noise {
struct HandshakeState;  // Noise-C's handshake state (the implementation's)
struct CipherStates;    // Noise-C's two cipher states (the implementation's)
}  // namespace mlibs::crypto::noise

export namespace mlibs::crypto::noise {

// The protocols: the XX pattern with Curve25519, ChaChaPoly or AESGCM, SHA256, SHA512, BLAKE2s or
// BLAKE2b. The channel of remote collaboration is the first (D-365).
inline constexpr std::string_view default_protocol = "Noise_XX_25519_ChaChaPoly_SHA256";

inline constexpr std::size_t key_size = 32;
// A transport message, its 16-byte tag included (Noise's limit).
inline constexpr std::size_t max_message = 65535;

using Key = std::array<std::uint8_t, key_size>;

// A party's static Curve25519 key.
class StaticKey {
public:
    [[nodiscard]] static StaticKey generate();
    // 32 bytes of private key.
    [[nodiscard]] static Result<StaticKey> from_private(std::span<const std::uint8_t> bytes);
    // The Curve25519 key an Ed25519 identity converts to: the identity's key is the channel's.
    [[nodiscard]] static StaticKey from_identity(const SigningKey& identity);

    [[nodiscard]] const Key& public_key() const noexcept {
        return public_;
    }
    [[nodiscard]] std::span<const std::uint8_t> private_key() const noexcept {
        return private_.view();
    }
private:
    StaticKey() = default;
    SecretBytes private_;
    Key public_{};
};

// The Curve25519 public key an Ed25519 identity's public key converts to: what the peer of a
// channel shows when it is that identity. Malformed for a key that is no valid point (of small
// order, not canonical).
[[nodiscard]] Result<Key> channel_key(const PublicKey& identity);

struct Options {
    std::string_view protocol = default_protocol;
    std::span<const std::uint8_t> prologue;   // bound into the handshake; both sides must agree
    std::span<const std::uint8_t> ephemeral;  // a fixed ephemeral private key: test vectors only
};

// The two cipher states after a handshake: one to send, one to receive. Each message is sealed
// under the next nonce; they are opened in the order they were sealed.
class Transport {
public:
    Transport(Transport&& other) noexcept;
    Transport& operator=(Transport&& other) noexcept;
    Transport(const Transport&) = delete;
    Transport& operator=(const Transport&) = delete;
    ~Transport();

    // At most max_message - 16 bytes of plaintext.
    [[nodiscard]] Result<std::vector<std::uint8_t>> seal(std::span<const std::uint8_t> plaintext);
    // Refused when not authentic (altered, out of order, another channel's).
    [[nodiscard]] Result<std::vector<std::uint8_t>> open(std::span<const std::uint8_t> ciphertext);
private:
    friend class Handshake;
    explicit Transport(CipherStates* states) noexcept : states_(states) {}
    CipherStates* states_ = nullptr;
};

class Handshake {
public:
    [[nodiscard]] static Result<Handshake> initiator(const StaticKey& key,
                                                     const Options& options = {});
    [[nodiscard]] static Result<Handshake> responder(const StaticKey& key,
                                                     const Options& options = {});
    Handshake(Handshake&& other) noexcept;
    Handshake& operator=(Handshake&& other) noexcept;
    Handshake(const Handshake&) = delete;
    Handshake& operator=(const Handshake&) = delete;
    ~Handshake();

    // What this side does next: write a message, read one, split into a transport, or nothing more
    // (a message was refused).
    enum class Next : std::uint8_t { write, read, split, failed };
    [[nodiscard]] Next next() const;

    // The next handshake message, carrying `payload` (encrypted once the keys allow).
    [[nodiscard]] Result<std::vector<std::uint8_t>>
    write(std::span<const std::uint8_t> payload = {});
    // Reads the peer's message; its payload. Refused when it is not authentic: the handshake fails.
    [[nodiscard]] Result<std::vector<std::uint8_t>> read(std::span<const std::uint8_t> message);

    // The peer's static key, once a message has carried it.
    [[nodiscard]] std::optional<Key> remote_key() const;
    // The handshake hash once the last message is through (before split): the same on both
    // sides, a channel binding; empty before.
    [[nodiscard]] std::vector<std::uint8_t> hash() const;
    // After the last message: the transport; the handshake is used up.
    [[nodiscard]] Result<Transport> split();
private:
    explicit Handshake(HandshakeState* state) noexcept : state_(state) {}
    static Result<Handshake> start(int role, const StaticKey& key, const Options& options);
    HandshakeState* state_ = nullptr;
};

}  // namespace mlibs::crypto::noise
