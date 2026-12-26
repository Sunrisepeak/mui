// mlibs.crypto's signatures: Ed25519 against RFC 8032's vectors (§7.1: tests 1, 2, 3 and SHA(abc))
// and Wycheproof's (tests/data/wycheproof/ed25519_test.json: every valid signature verifies, every
// invalid one is refused — forged, altered, of a key or signature that is not canonical — and an
// "acceptable" one may go either way); the same key and message give the same signature; keys and
// signatures as hex and their malformed shapes.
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

std::optional<mlibs::json::Document> read_json(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    auto document = mlibs::json::Document::parse(text, path.filename().string());
    if (!document)
        return std::nullopt;
    return std::move(*document);
}

std::vector<std::uint8_t> bytes(std::string_view hex) {
    return crypto::from_hex(hex).value_or(std::vector<std::uint8_t>{});
}

struct Rfc8032 {
    std::string_view secret, public_key, message, signature;
};

constexpr std::array rfc8032{
    Rfc8032{"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
            "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39"
            "701cf9b4"
            "6bd25bf5f0595bbe24655141438e7a100b"},
    Rfc8032{"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
            "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f36"
            "13d0f11d"
            "8c387b2eaeb4302aeeb00d291612bb0c00"},
    Rfc8032{"c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
            "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
            "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f7"
            "60984dc6"
            "594a7c15e9716ed28dc027beceea1ec40a"},
    Rfc8032{"833fe62409237b9d62ec77587520911e9a759cec1d19755b7da901b96dca3d42",
            "ec172b93ad5e563bf4932c70e1245034c35467ef2efd4d64ebf819683467e2bf",
            "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c"
            "23a3feeb"
            "bd454d4423643ce80e2a9ac94fa54ca49f",
            "dc2a4459e7369633a52b1bf277839a00201009a3efbf3ecb69bea2186c26b58909351fc9ac90b3ecfdfbc7"
            "c66431e0"
            "303dca179c138ac17ad9bef1177331a704"},
};

}  // namespace

static UTest signatures{
    "crypto.sign", [] {
        "RFC 8032's vectors: the key a seed makes, its signature, verified; one bit changed refused"_test =
            [] {
                for (const auto& vector : rfc8032) {
                    const auto key = crypto::SigningKey::from_seed(bytes(vector.secret));
                    expect(key.has_value());
                    if (!key)
                        continue;
                    expect(eq(key->public_key().hex(), std::string(vector.public_key)));
                    const auto message = bytes(vector.message);
                    const auto signature = key->sign(message);
                    expect(eq(signature.hex(), std::string(vector.signature)));
                    expect(eq(key->sign(message), signature)) << "deterministic";
                    expect(crypto::verify(key->public_key(), message, signature).has_value());
                    auto altered = signature;
                    altered.bytes[10] ^= 4;
                    const auto refused = crypto::verify(key->public_key(), message, altered);
                    expect(!refused && refused.error().code == crypto::Error::Code::refused);
                }
            };

        "Wycheproof's Ed25519 cases: valid verifies, invalid refused"_test = [] {
            const auto document = read_json(data_dir() / "wycheproof" / "ed25519_test.json");
            if (!document)
                skip("tests/data/wycheproof is not reachable here (no host file system: the Web)");
            std::size_t valid = 0, invalid = 0, acceptable = 0;
            std::vector<std::string> wrong;
            for (const auto& group : document->root()["testGroups"].items()) {
                const auto key =
                    crypto::PublicKey::from_hex(group["publicKey"]["pk"].text().value_or(""));
                for (const auto& test : group["tests"].items()) {
                    const std::string result = test["result"].text().value_or("");
                    const auto message = bytes(test["msg"].text().value_or(""));
                    const auto signature =
                        crypto::Signature::from_hex(test["sig"].text().value_or(""));
                    const bool verified =
                        key && signature && crypto::verify(*key, message, *signature).has_value();
                    if (result == "acceptable") {
                        ++acceptable;
                        continue;
                    }
                    (result == "valid" ? valid : invalid) += 1;
                    if (verified != (result == "valid"))
                        wrong.push_back(std::format("tcId {} ({}): {}",
                                                    test["tcId"].integer().value_or(0),
                                                    test["comment"].text().value_or(""),
                                                    verified ? "verified" : "refused"));
                }
            }
            for (const auto& line : wrong)
                std::println("  {}", line);
            std::println("  {} valid, {} invalid, {} acceptable", valid, invalid, acceptable);
            expect(eq(valid + invalid + acceptable, std::size_t{210}));
            expect(wrong.empty());
        };

        "a generated key round-trips by its seed; hex; malformed lengths said"_test = [] {
            const auto key = crypto::SigningKey::generate();
            const auto again = crypto::SigningKey::from_seed(key.seed().view());
            expect(again && again->public_key() == key.public_key());
            expect(crypto::PublicKey::from_hex(key.public_key().hex()) == key.public_key());
            const auto short_key = crypto::PublicKey::from(std::vector<std::uint8_t>(31));
            expect(!short_key && short_key.error().code == crypto::Error::Code::malformed);
            expect(!crypto::from_hex("abc") && !crypto::from_hex("zz"));
            expect(!crypto::SigningKey::from_seed(std::vector<std::uint8_t>(16)));
            const auto signature = key.sign("hello");
            expect(crypto::verify(key.public_key(), "hello", signature).has_value());
            expect(!crypto::verify(key.public_key(), "hellO", signature));
            std::println("  {}",
                         crypto::verify(key.public_key(), "hellO", signature).error().text());
        };
    }};
