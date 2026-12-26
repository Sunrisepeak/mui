// mlibs.crypto.noise: the XX handshake against cacophony's vectors (tests/data/cacophony-xx.json:
// Noise_XX_25519 with both ciphers and four hashes; every handshake message, the handshake hash and
// the transport messages byte for byte); a channel between two identities, each side seeing the
// other's channel key; what is refused (a changed handshake or transport message, one out of order,
// another pattern); Wycheproof's Ed25519-to-X25519 conversions.
import std;
import mcpplibs.mtest;
import mlibs.crypto.noise;
import mlibs.json;

using namespace mcpplibs::mtest;
namespace crypto = mlibs::crypto;
namespace noise = mlibs::crypto::noise;

namespace {

std::filesystem::path data_dir() {
    return std::filesystem::path(std::source_location::current().file_name()).parent_path() /
           "data";
}

std::vector<std::uint8_t> bytes(std::string_view hex) {
    return crypto::from_hex(hex).value_or(std::vector<std::uint8_t>{});
}

std::optional<mlibs::json::Document> read_json(std::string_view file) {
    std::ifstream in(data_dir() / file, std::ios::binary);
    if (!in)
        return std::nullopt;
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document)
        return std::nullopt;
    return std::move(*document);
}

// One cacophony vector; empty when every byte agrees.
std::string run(const mlibs::json::Node& vector) {
    const std::string protocol = vector["protocol_name"].text().value_or("");
    const auto field = [&](std::string_view key) { return bytes(vector[key].text().value_or("")); };
    const auto initiator_key = noise::StaticKey::from_private(field("init_static"));
    const auto responder_key = noise::StaticKey::from_private(field("resp_static"));
    if (!initiator_key || !responder_key)
        return protocol + ": the static keys";
    const auto initiator_ephemeral = field("init_ephemeral"),
               responder_ephemeral = field("resp_ephemeral");
    const auto initiator_prologue = field("init_prologue"),
               responder_prologue = field("resp_prologue");
    auto initiator =
        noise::Handshake::initiator(*initiator_key, {.protocol = protocol,
                                                     .prologue = initiator_prologue,
                                                     .ephemeral = initiator_ephemeral});
    auto responder =
        noise::Handshake::responder(*responder_key, {.protocol = protocol,
                                                     .prologue = responder_prologue,
                                                     .ephemeral = responder_ephemeral});
    if (!initiator || !responder)
        return protocol +
               ": refused: " + (initiator ? responder.error() : initiator.error()).text();
    const auto messages = vector["messages"].items();
    std::size_t index = 0;
    for (bool initiator_writes = true;
         index < messages.size() && initiator->next() != noise::Handshake::Next::split;
         ++index, initiator_writes = !initiator_writes) {
        noise::Handshake& writer = initiator_writes ? *initiator : *responder;
        noise::Handshake& reader = initiator_writes ? *responder : *initiator;
        const auto payload = bytes(messages[index]["payload"].text().value_or(""));
        const auto written = writer.write(payload);
        if (!written || *written != bytes(messages[index]["ciphertext"].text().value_or("")))
            return std::format("{}: handshake message {} differs", protocol, index);
        const auto read = reader.read(*written);
        if (!read || *read != payload)
            return std::format("{}: handshake message {} not read back", protocol, index);
    }
    if (initiator->hash() != field("handshake_hash") ||
        responder->hash() != field("handshake_hash"))
        return protocol + ": the handshake hash differs";
    if (initiator->remote_key() != responder_key->public_key() ||
        responder->remote_key() != initiator_key->public_key())
        return protocol + ": the remote keys";
    auto initiator_channel = initiator->split();
    auto responder_channel = responder->split();
    if (!initiator_channel || !responder_channel)
        return protocol + ": the split";
    // XX's third message is the initiator's: the responder speaks first after it.
    for (bool initiator_writes = false; index < messages.size();
         ++index, initiator_writes = !initiator_writes) {
        noise::Transport& writer = initiator_writes ? *initiator_channel : *responder_channel;
        noise::Transport& reader = initiator_writes ? *responder_channel : *initiator_channel;
        const auto payload = bytes(messages[index]["payload"].text().value_or(""));
        const auto sealed = writer.seal(payload);
        if (!sealed || *sealed != bytes(messages[index]["ciphertext"].text().value_or("")))
            return std::format("{}: transport message {} differs", protocol, index);
        const auto opened = reader.open(*sealed);
        if (!opened || *opened != payload)
            return std::format("{}: transport message {} not read back", protocol, index);
    }
    return {};
}

}  // namespace

static UTest channels{
    "crypto.noise", [] {
        "cacophony's Noise_XX_25519 vectors, byte for byte"_test = [] {
            const auto document = read_json("cacophony-xx.json");
            if (!document)
                skip("tests/data is not reachable here (no host file system: the Web)");
            std::size_t agreed = 0;
            const auto vectors = document->root()["vectors"].items();
            for (const auto& vector : vectors) {
                const std::string said = run(vector);
                if (said.empty())
                    ++agreed;
                else
                    std::println("  {}", said);
            }
            std::println("  {} of {} vectors agree", agreed, vectors.size());
            expect(eq(vectors.size(), std::size_t{8}) && eq(agreed, vectors.size()));
        };

        "a channel between two identities: each sees the other's key; messages both ways"_test =
            [] {
                const auto alice = crypto::SigningKey::generate();
                const auto bob = crypto::SigningKey::generate();
                auto initiator =
                    noise::Handshake::initiator(noise::StaticKey::from_identity(alice));
                auto responder = noise::Handshake::responder(noise::StaticKey::from_identity(bob));
                expect(initiator && responder);
                if (!initiator || !responder)
                    return;
                const auto first = initiator->write();
                expect(first && responder->read(*first));
                const auto second = responder->write();
                expect(second && initiator->read(*second));
                expect(initiator->remote_key() == noise::channel_key(bob.public_key()))
                    << "the responder is the identity expected";
                const auto third = initiator->write(std::vector<std::uint8_t>{'h', 'i'});
                const auto payload = third ? responder->read(*third) : third;
                expect(payload && *payload == std::vector<std::uint8_t>{'h', 'i'})
                    << "the third message's payload";
                expect(responder->remote_key() == noise::channel_key(alice.public_key()));
                expect(responder->remote_key() != noise::channel_key(bob.public_key()));
                expect(initiator->hash() == responder->hash() &&
                       eq(initiator->hash().size(), std::size_t{32}));
                auto channel = initiator->split();
                auto peer = responder->split();
                expect(channel && peer);
                if (!channel || !peer)
                    return;
                for (int round = 0; round < 3; ++round) {
                    const std::string text = std::format("message {}", round);
                    const auto sealed = channel->seal(
                        std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
                    const auto opened = sealed ? peer->open(*sealed) : sealed;
                    expect(opened && std::string(opened->begin(), opened->end()) == text);
                    const auto back = peer->seal(*opened);
                    expect(back && channel->open(*back));
                }
            };

        "refused: a changed handshake message, a changed or replayed transport message, another pattern"_test =
            [] {
                auto initiator = noise::Handshake::initiator(noise::StaticKey::generate());
                auto responder = noise::Handshake::responder(noise::StaticKey::generate());
                expect(initiator && responder);
                if (!initiator || !responder)
                    return;
                auto first = initiator->write();
                expect(first && responder->read(*first));
                auto second = responder->write();
                expect(second.has_value());
                if (!second)
                    return;
                (*second)[40] ^= 1;  // inside the responder's encrypted static key
                const auto refused = initiator->read(*second);
                expect(!refused && refused.error().code == crypto::Error::Code::refused);
                expect(initiator->next() == noise::Handshake::Next::failed)
                    << "a failed handshake stays failed";
                std::println("  {}", refused.error().text());

                auto left = noise::Handshake::initiator(noise::StaticKey::generate());
                auto right = noise::Handshake::responder(noise::StaticKey::generate());
                for (int turn = 0; turn < 3; ++turn) {
                    auto& writer = turn % 2 == 0 ? *left : *right;
                    auto& reader = turn % 2 == 0 ? *right : *left;
                    const auto message = writer.write();
                    expect(message && reader.read(*message));
                }
                auto channel = left->split();
                auto peer = right->split();
                const auto sealed = channel->seal(std::vector<std::uint8_t>(100, 7));
                auto changed = *sealed;
                changed[5] ^= 1;
                expect(!peer->open(changed)) << "a changed byte";
                expect(peer->open(*sealed).has_value());
                expect(!peer->open(*sealed)) << "the same message again (its nonce is past)";

                const auto other =
                    noise::Handshake::initiator(noise::StaticKey::generate(),
                                                {.protocol = "Noise_IK_25519_ChaChaPoly_SHA256"});
                expect(!other && other.error().code == crypto::Error::Code::malformed);
                std::println("  {}", other.error().text());
                const auto unknown = noise::Handshake::initiator(noise::StaticKey::generate(),
                                                                 {.protocol = "Noise_XX"});
                expect(!unknown && unknown.error().code == crypto::Error::Code::malformed);
            };

        "Wycheproof's Ed25519-to-X25519 conversions: the valid ones equal, the invalid ones refused"_test =
            [] {
                const auto document = read_json("wycheproof/ed25519_to_x25519_test.json");
                if (!document)
                    skip("tests/data is not reachable here (no host file system: the Web)");
                std::size_t count = 0;
                std::vector<std::string> wrong;
                for (const auto& group : document->root()["testGroups"].items())
                    for (const auto& test : group["tests"].items()) {
                        ++count;
                        const auto identity =
                            crypto::PublicKey::from_hex(test["publicKey"].text().value_or(""));
                        const auto converted = identity ? noise::channel_key(*identity)
                                                        : std::unexpected(identity.error());
                        const std::string result = test["result"].text().value_or("");
                        const bool agrees =
                            result == "valid"
                                ? converted && crypto::to_hex(*converted) ==
                                                   test["convertedPublicKey"].text().value_or("")
                            : result == "invalid" ? !converted
                                                  : true;
                        if (!agrees)
                            wrong.push_back(std::format("tcId {} ({}): {}",
                                                        test["tcId"].integer().value_or(0),
                                                        test["comment"].text().value_or(""),
                                                        converted ? "converted" : "refused"));
                    }
                for (const auto& line : wrong)
                    std::println("  {}", line);
                std::println("  {} conversions", count);
                expect(eq(count, std::size_t{34}));
                expect(wrong.empty());
            };
    }};
