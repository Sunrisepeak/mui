// mlibs.crypto's authenticated encryption: ChaCha20-Poly1305 (RFC 8439) and XChaCha20-Poly1305
// against Wycheproof's cases (tests/data/wycheproof: every valid case's ciphertext and tag equal
// and opened back, every invalid one refused or its sizes said), RFC 8439's §2.8.2 vector; seal and
// open under a random nonce, and what changes refuse it.
import std;
import mcpplibs.mtest;
import mlibs.crypto;
import mlibs.json;

using namespace mcpplibs::mtest;
namespace crypto = mlibs::crypto;

namespace {

std::filesystem::path data_dir() {
    return std::filesystem::path(std::source_location::current().file_name()).parent_path() /
           "data";
}

std::vector<std::uint8_t> bytes(std::string_view hex) {
    return crypto::from_hex(hex).value_or(std::vector<std::uint8_t>{});
}

std::vector<std::uint8_t> bytes_of(std::string_view text) {
    return {text.begin(), text.end()};
}

// One Wycheproof AEAD file; what went otherwise, and how many cases.
std::pair<std::size_t, std::vector<std::string>> run_wycheproof(crypto::Aead aead,
                                                                std::string_view file) {
    std::ifstream in(data_dir() / "wycheproof" / file, std::ios::binary);
    if (!in)
        skip("tests/data/wycheproof is not reachable here (no host file system: the Web)");
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    const auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document)
        return {0, {"not JSON"}};
    std::size_t count = 0;
    std::vector<std::string> wrong;
    for (const auto& group : document->root()["testGroups"].items())
        for (const auto& test : group["tests"].items()) {
            ++count;
            const auto key = bytes(test["key"].text().value_or(""));
            const auto nonce = bytes(test["iv"].text().value_or(""));
            const auto associated = bytes(test["aad"].text().value_or(""));
            const auto message = bytes(test["msg"].text().value_or(""));
            auto sealed = bytes(test["ct"].text().value_or(""));
            const auto tag = bytes(test["tag"].text().value_or(""));
            sealed.insert(sealed.end(), tag.begin(), tag.end());
            const bool valid = test["result"].text() == std::optional<std::string>("valid");
            const auto encrypted = crypto::encrypt(aead, key, nonce, message, associated);
            const auto decrypted = crypto::decrypt(aead, key, nonce, sealed, associated);
            const bool agrees =
                valid ? encrypted && *encrypted == sealed && decrypted && *decrypted == message
                      : !decrypted;
            if (!agrees)
                wrong.push_back(std::format("{} tcId {} ({})", file,
                                            test["tcId"].integer().value_or(0),
                                            test["comment"].text().value_or("")));
        }
    return {count, wrong};
}

}  // namespace

static UTest aeads{
    "crypto.aead", [] {
        "Wycheproof's ChaCha20-Poly1305 and XChaCha20-Poly1305 cases"_test = [] {
            const auto [chacha, chacha_wrong] =
                run_wycheproof(crypto::Aead::chacha20_poly1305_ietf, "chacha20_poly1305_test.json");
            const auto [xchacha, xchacha_wrong] =
                run_wycheproof(crypto::Aead::xchacha20_poly1305, "xchacha20_poly1305_test.json");
            for (const auto& line : chacha_wrong)
                std::println("  {}", line);
            for (const auto& line : xchacha_wrong)
                std::println("  {}", line);
            std::println("  {} ChaCha20-Poly1305 and {} XChaCha20-Poly1305 cases", chacha, xchacha);
            expect(eq(chacha, std::size_t{325}) && eq(xchacha, std::size_t{315}));
            expect(chacha_wrong.empty() && xchacha_wrong.empty());
        };

        "RFC 8439's AEAD vector"_test = [] {
            const auto message = bytes_of("Ladies and Gentlemen of the class of '99: If I could "
                                          "offer you only one tip for the future, "
                                          "sunscreen would be it.");
            const auto sealed = crypto::
                encrypt(crypto::Aead::chacha20_poly1305_ietf,
                        bytes("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"),
                        bytes("070000004041424344454647"), message,
                        bytes("50515253c0c1c2c3c4c5c6c7"));
            expect(sealed &&
                   crypto::to_hex(*sealed).ends_with("1ae10b594f09e26a7e902ecbd0600691") &&
                   crypto::to_hex(*sealed).starts_with("d31a8d34648e60db7b86afbc53ef7ec2"));
        };

        "seal and open under a random nonce; a changed byte, other associated data or another key refused"_test =
            [] {
                const auto key = crypto::AeadKey::generate();
                const auto message = bytes_of("the plan for tomorrow");
                const auto associated = bytes_of("session 7");
                const auto sealed = crypto::seal(key, message, associated);
                expect(eq(sealed.size(), message.size() + 24 + 16)) << "nonce, ciphertext, tag";
                expect(crypto::seal(key, message, associated) != sealed)
                    << "a fresh nonce each time";
                const auto opened = crypto::open(key, sealed, associated);
                expect(opened && *opened == message);
                auto changed = sealed;
                changed[30] ^= 1;
                const auto refused = crypto::open(key, changed, associated);
                expect(!refused && refused.error().code == crypto::Error::Code::refused);
                expect(!crypto::open(key, sealed, bytes_of("session 8")));
                expect(!crypto::open(crypto::AeadKey::generate(), sealed, associated));
                const auto short_one = crypto::open(key, std::vector<std::uint8_t>(10));
                expect(!short_one && short_one.error().code == crypto::Error::Code::malformed);
                const auto wrong_nonce =
                    crypto::encrypt(crypto::Aead::xchacha20_poly1305, key.view(),
                                    std::vector<std::uint8_t>(12), message);
                expect(!wrong_nonce && wrong_nonce.error().code == crypto::Error::Code::malformed);
                std::println("  {}", wrong_nonce.error().text());
            };
    }};
