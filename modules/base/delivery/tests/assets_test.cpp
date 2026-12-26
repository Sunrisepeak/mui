// Assets by what they are (mlibs.delivery:assets): a reference checked; blocks kept once by hash, a damaged one found;
// a pack written with the forms made for a platform, loaded through the resolver's contract (the platform's form
// first, else the block), held and let go.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.delivery;
import mlibs.delivery.cts;

using namespace mcpplibs::mtest;
namespace delivery = mlibs::delivery;

static UTest cases{"delivery.assets", [] {
    "a release's pack keeps the resolver's contract (mlibs.delivery.resolver@1)"_test = [] {
        const auto directory = temp_dir() / "pack-contract";
        const std::vector<std::pair<delivery::AssetRef, std::string>> held{{{"mesh", delivery::hash_of("crate mesh")}, "crate mesh"},
                                                                           {{"sound", delivery::hash_of("beep")}, "beep"}};
        std::vector<delivery::AssetRef> wanted;
        for (const auto& [reference, bytes] : held) wanted.push_back(reference);
        const std::array<std::pair<std::string, delivery::Derive>, 1> platforms{
            {{"web", [](const delivery::AssetRef& reference, std::string_view block) -> std::optional<std::string> {
                  if (reference.kind != "mesh") return std::nullopt;
                  return "web:" + std::string(block);
              }}}};
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        expect(fatal(delivery::write_pack(directory, wanted,
                                          [&](const delivery::AssetRef& reference) -> std::optional<std::string> {
                                              const auto found = std::ranges::find(held, reference, &std::pair<delivery::AssetRef, std::string>::first);
                                              return found == held.end() ? std::nullopt : std::optional(found->second);
                                          },
                                          platforms)
                         .has_value()));
        mlibs::delivery::cts::declare_resolver({.make = [directory] { return std::make_unique<delivery::PackResolver>(directory); },
                                                .held = held,
                                                .platform = "linux",
                                                .derived = std::pair{held.front().first, std::string("web")}},
                                               {.subject = "mlibs.delivery.pack"});
    };

    "a reference names its kind and a whole hash"_test = [] {
        const std::string hash = delivery::hash_of("crate");
        expect(!delivery::check({"mesh", hash}).has_value() && hash.size() == 7 + 64);
        expect(delivery::check({"", hash}).value_or("").contains("names its kind"));
        expect(delivery::check({"mesh", "sha256:12"}).value_or("").contains("is no hash"));
        expect(delivery::check({"mesh", "md5:" + hash.substr(7)}).has_value());
    };

    "blocks kept once by their hash; a damaged one is found when checked"_test = [] {
        delivery::Blocks blocks(temp_dir() / "blocks");
        const auto first = blocks.put("wood grain"), again = blocks.put("wood grain");
        expect(fatal(first.has_value() && again == first));
        expect(blocks.blocks().size() == 1 && blocks.get(*first) == std::string("wood grain"));
        std::ofstream(blocks.where(*first), std::ios::binary) << "rotten";
        expect(blocks.get(*first).has_value() && !blocks.get(*first, true).has_value()) << "read as it is, or checked";
        expect(blocks.drop(*first).has_value() && !blocks.has(*first) && !blocks.drop(*first).has_value());
    };

    "a pack: written with a platform's forms, loaded through the contract, held and let go"_test = [] {
        const auto directory = temp_dir() / "pack";
        const std::map<std::string, std::string> made{{delivery::hash_of("crate mesh"), "crate mesh"}, {delivery::hash_of("beep"), "beep"}};
        const std::vector<delivery::AssetRef> wanted{{"mesh", delivery::hash_of("crate mesh")}, {"sound", delivery::hash_of("beep")}};
        const std::array<std::pair<std::string, delivery::Derive>, 1> platforms{
            {{"web", [](const delivery::AssetRef& reference, std::string_view block) -> std::optional<std::string> {
                  if (reference.kind != "mesh") return std::nullopt;  // a sound serves the Web as it is
                  return "web:" + std::string(block);
              }}}};
        const auto bytes_of = [&](const delivery::AssetRef& reference) -> std::optional<std::string> {
            const auto found = made.find(reference.hash);
            return found == made.end() ? std::nullopt : std::optional(found->second);
        };
        expect(fatal(delivery::write_pack(directory, wanted, bytes_of, platforms).has_value()));
        delivery::PackResolver pack(directory);
        delivery::Resolver& resolver = pack;
        expect(resolver.load(wanted[0], "web") == std::string("web:crate mesh")) << "the Web's form";
        expect(resolver.load(wanted[0], "linux") == std::string("crate mesh")) << "the block where no form was made";
        expect(resolver.load(wanted[1], "web") == std::string("beep"));
        expect(pack.held() == 3);
        resolver.release(wanted[0]);
        expect(pack.held() == 2);
        const delivery::AssetRef missing{"texture", delivery::hash_of("bark")};
        expect(!resolver.has(missing) && !resolver.load(missing, "web").has_value());
        const std::vector<delivery::AssetRef> wrong{{"mesh", delivery::hash_of("other")}};
        expect(!delivery::write_pack(temp_dir() / "wrong", wrong, [](const delivery::AssetRef&) { return std::optional<std::string>("not it"); }).has_value())
            << "a block not its hash";
    };
}};
