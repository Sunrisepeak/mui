// mlibs.crypto.noise over Noise-C (its libsodium back end) and libsodium's key conversion.
module mlibs.crypto.noise;

import std;
import mcpplibs.mwrap.libsodium;
import mcpplibs.mwrap.noise_c;

namespace mlibs::crypto::noise {

namespace {

using namespace mcpplibs::mwrap::noise_c::macros;

void ready() {
    static const int started = [] {
        const int sodium = sodium_init();
        return sodium < 0 ? -1 : noise_init();
    }();
    if (started != NOISE_ERROR_NONE)
        std::abort();  // no random source: no handshake may run without one
}

Error failure(Error::Code code, std::string_view doing, int noise_error) {
    std::array<char, 128> text{};
    noise_strerror(noise_error, text.data(), text.size());
    return {code, std::format("{}: {}", doing, text.data())};
}

}  // namespace

struct HandshakeState {
    NoiseHandshakeState* state = nullptr;
    ~HandshakeState() {
        if (state != nullptr)
            noise_handshakestate_free(state);
    }
};

struct CipherStates {
    NoiseCipherState* send = nullptr;
    NoiseCipherState* receive = nullptr;
    ~CipherStates() {
        if (send != nullptr)
            noise_cipherstate_free(send);
        if (receive != nullptr)
            noise_cipherstate_free(receive);
    }
};

// --- keys ---

StaticKey StaticKey::generate() {
    std::array<std::uint8_t, key_size> bytes{};
    random(bytes);
    auto key = from_private(bytes);
    sodium_memzero(bytes.data(), bytes.size());
    return std::move(*key);
}

Result<StaticKey> StaticKey::from_private(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != key_size)
        return std::unexpected(
            Error{Error::Code::malformed,
                  std::format("a Curve25519 private key of {} bytes (it takes {})", bytes.size(),
                              key_size)});
    ready();
    StaticKey out;
    out.private_ = SecretBytes(bytes);
    crypto_scalarmult_base(out.public_.data(), bytes.data());
    return out;
}

StaticKey StaticKey::from_identity(const SigningKey& identity) {
    std::array<std::uint8_t, key_size> bytes{};
    crypto_sign_ed25519_sk_to_curve25519(bytes.data(), identity.secret().data());
    auto key = from_private(bytes);
    sodium_memzero(bytes.data(), bytes.size());
    return std::move(*key);
}

Result<Key> channel_key(const PublicKey& identity) {
    ready();
    Key out{};
    if (crypto_sign_ed25519_pk_to_curve25519(out.data(), identity.bytes.data()) != 0)
        return std::unexpected(
            Error{Error::Code::malformed,
                  "the identity's key is no valid Ed25519 point (small order, or not "
                  "canonical): it has no channel key"});
    return out;
}

// --- the handshake ---

Result<Handshake> Handshake::start(int role, const StaticKey& key, const Options& options) {
    ready();
    NoiseProtocolId id{};
    const std::string name(options.protocol);
    if (const int read = noise_protocol_name_to_id(&id, name.data(), name.size());
        read != NOISE_ERROR_NONE)
        return std::unexpected(
            failure(Error::Code::malformed, std::format("the protocol {}", name), read));
    if (id.pattern_id != NOISE_PATTERN_XX || id.dh_id != NOISE_DH_CURVE25519 ||
        id.prefix_id != NOISE_PREFIX_STANDARD || id.hybrid_id != 0)
        return std::unexpected(
            Error{Error::Code::malformed,
                  std::format("{}: a channel here is XX with Curve25519 (for instance {})", name,
                              default_protocol)});
    auto held = std::make_unique<HandshakeState>();
    if (const int made = noise_handshakestate_new_by_id(&held->state, &id, role);
        made != NOISE_ERROR_NONE)
        return std::unexpected(failure(Error::Code::failed, "a handshake", made));
    const auto refused = [](std::string_view doing, int code) {
        return std::unexpected(failure(Error::Code::malformed, doing, code));
    };
    if (const int set =
            noise_dhstate_set_keypair_private(noise_handshakestate_get_local_keypair_dh(
                                                  held->state),
                                              key.private_key().data(), key.private_key().size());
        set != NOISE_ERROR_NONE)
        return refused("the static key", set);
    if (!options.ephemeral.empty())
        if (const int set =
                noise_dhstate_set_keypair_private(noise_handshakestate_get_fixed_ephemeral_dh(
                                                      held->state),
                                                  options.ephemeral.data(),
                                                  options.ephemeral.size());
            set != NOISE_ERROR_NONE)
            return refused("the fixed ephemeral key", set);
    if (!options.prologue.empty())
        if (const int set = noise_handshakestate_set_prologue(held->state, options.prologue.data(),
                                                              options.prologue.size());
            set != NOISE_ERROR_NONE)
            return refused("the prologue", set);
    if (const int started = noise_handshakestate_start(held->state); started != NOISE_ERROR_NONE)
        return std::unexpected(failure(Error::Code::failed, "starting the handshake", started));
    return Handshake(held.release());
}

Result<Handshake> Handshake::initiator(const StaticKey& key, const Options& options) {
    return start(NOISE_ROLE_INITIATOR, key, options);
}

Result<Handshake> Handshake::responder(const StaticKey& key, const Options& options) {
    return start(NOISE_ROLE_RESPONDER, key, options);
}

Handshake::Handshake(Handshake&& other) noexcept : state_(std::exchange(other.state_, nullptr)) {}

Handshake& Handshake::operator=(Handshake&& other) noexcept {
    if (this != &other) {
        delete state_;
        state_ = std::exchange(other.state_, nullptr);
    }
    return *this;
}

Handshake::~Handshake() {
    delete state_;
}

Handshake::Next Handshake::next() const {
    if (state_ == nullptr)
        return Next::failed;
    switch (noise_handshakestate_get_action(state_->state)) {
        case NOISE_ACTION_WRITE_MESSAGE:
            return Next::write;
        case NOISE_ACTION_READ_MESSAGE:
            return Next::read;
        case NOISE_ACTION_SPLIT:
            return Next::split;
        default:
            return Next::failed;
    }
}

Result<std::vector<std::uint8_t>> Handshake::write(std::span<const std::uint8_t> payload) {
    if (next() != Next::write)
        return std::unexpected(Error{Error::Code::failed, "not this side's turn to write"});
    std::vector<std::uint8_t> message(max_message);
    std::vector<std::uint8_t> carried(payload.begin(), payload.end());
    NoiseBuffer out{}, in{};
    noise_buffer_set_output(out, message.data(), message.size());
    noise_buffer_set_input(in, carried.data(), carried.size());
    if (const int written = noise_handshakestate_write_message(state_->state, &out,
                                                               payload.empty() ? nullptr : &in);
        written != NOISE_ERROR_NONE)
        return std::unexpected(
            failure(Error::Code::failed, "writing the handshake message", written));
    message.resize(out.size);
    return message;
}

Result<std::vector<std::uint8_t>> Handshake::read(std::span<const std::uint8_t> message) {
    if (next() != Next::read)
        return std::unexpected(Error{Error::Code::failed, "not this side's turn to read"});
    if (message.size() > max_message)
        return std::unexpected(Error{Error::Code::malformed,
                                     std::format("a handshake message of {} bytes (at most {})",
                                                 message.size(), max_message)});
    std::vector<std::uint8_t> bytes(message.begin(), message.end());
    std::vector<std::uint8_t> payload(max_message);
    NoiseBuffer in{}, out{};
    noise_buffer_set_input(in, bytes.data(), bytes.size());
    noise_buffer_set_output(out, payload.data(), payload.size());
    if (const int read = noise_handshakestate_read_message(state_->state, &in, &out);
        read != NOISE_ERROR_NONE)
        return std::unexpected(failure(Error::Code::refused, "the peer's handshake message", read));
    payload.resize(out.size);
    return payload;
}

std::optional<Key> Handshake::remote_key() const {
    if (state_ == nullptr || noise_handshakestate_has_remote_public_key(state_->state) == 0)
        return std::nullopt;
    Key out{};
    if (noise_dhstate_get_public_key(noise_handshakestate_get_remote_public_key_dh(state_->state),
                                     out.data(), out.size()) != NOISE_ERROR_NONE)
        return std::nullopt;
    return out;
}

std::vector<std::uint8_t> Handshake::hash() const {
    if (state_ == nullptr)
        return {};
    std::vector<std::uint8_t> out(64);
    if (noise_handshakestate_get_handshake_hash(state_->state, out.data(), out.size()) !=
        NOISE_ERROR_NONE)
        return {};
    // The hash's own length: SHA256 and BLAKE2s give 32 bytes, the rest 64 (Noise-C pads with
    // zeros).
    const NoiseProtocolId* id = nullptr;
    NoiseProtocolId protocol{};
    if (noise_handshakestate_get_protocol_id(state_->state, &protocol) == NOISE_ERROR_NONE)
        id = &protocol;
    if (id != nullptr && (id->hash_id == NOISE_HASH_SHA256 || id->hash_id == NOISE_HASH_BLAKE2s))
        out.resize(32);
    return out;
}

Result<Transport> Handshake::split() {
    if (next() != Next::split)
        return std::unexpected(Error{Error::Code::failed, "the handshake has not finished"});
    auto states = std::make_unique<CipherStates>();
    if (const int split =
            noise_handshakestate_split(state_->state, &states->send, &states->receive);
        split != NOISE_ERROR_NONE)
        return std::unexpected(failure(Error::Code::failed, "splitting the handshake", split));
    delete std::exchange(state_, nullptr);
    return Transport(states.release());
}

// --- the transport ---

Transport::Transport(Transport&& other) noexcept : states_(std::exchange(other.states_, nullptr)) {}

Transport& Transport::operator=(Transport&& other) noexcept {
    if (this != &other) {
        delete states_;
        states_ = std::exchange(other.states_, nullptr);
    }
    return *this;
}

Transport::~Transport() {
    delete states_;
}

Result<std::vector<std::uint8_t>> Transport::seal(std::span<const std::uint8_t> plaintext) {
    if (states_ == nullptr)
        return std::unexpected(Error{Error::Code::failed, "a transport that was moved from"});
    const std::size_t tag =
        static_cast<std::size_t>(noise_cipherstate_get_mac_length(states_->send));
    if (plaintext.size() + tag > max_message)
        return std::unexpected(
            Error{Error::Code::malformed, std::format("{} bytes: a message holds at most {}",
                                                      plaintext.size(), max_message - tag)});
    std::vector<std::uint8_t> message(plaintext.size() + tag);
    std::ranges::copy(plaintext, message.begin());
    NoiseBuffer buffer{};
    noise_buffer_set_inout(buffer, message.data(), plaintext.size(), message.size());
    if (const int sealed = noise_cipherstate_encrypt(states_->send, &buffer);
        sealed != NOISE_ERROR_NONE)
        return std::unexpected(failure(Error::Code::failed, "sealing", sealed));
    message.resize(buffer.size);
    return message;
}

Result<std::vector<std::uint8_t>> Transport::open(std::span<const std::uint8_t> ciphertext) {
    if (states_ == nullptr)
        return std::unexpected(Error{Error::Code::failed, "a transport that was moved from"});
    if (ciphertext.size() > max_message)
        return std::unexpected(
            Error{Error::Code::malformed, std::format("a message of {} bytes (at most {})",
                                                      ciphertext.size(), max_message)});
    std::vector<std::uint8_t> message(ciphertext.begin(), ciphertext.end());
    NoiseBuffer buffer{};
    noise_buffer_set_inout(buffer, message.data(), message.size(), message.size());
    if (const int opened = noise_cipherstate_decrypt(states_->receive, &buffer);
        opened != NOISE_ERROR_NONE)
        return std::unexpected(
            failure(Error::Code::refused,
                    "the message is not authentic (altered, out of order, or another "
                    "channel's)",
                    opened));
    message.resize(buffer.size);
    return message;
}

}  // namespace mlibs::crypto::noise
