// mlibs.delivery.cts — the resolver's contract (the world plan's WO5, D-389): what a kernel loading assets relies on,
// the same for a project's store while it is made and a release's pack. A reference held loads to its bytes (its
// block's, whose hash it names) and is had; one not held, and one that is no reference, are refused, saying so; a
// platform's form, where there is one, is what that platform loads, the same each time and not the block; what is
// let go loads again.
export module mlibs.delivery.cts;

import std;
import mlibs.cts;
export import mlibs.delivery;

export namespace mlibs::delivery::cts {

inline constexpr std::string_view resolver_contract = "mlibs.delivery.resolver@1";

struct ResolverProbe {
    // A new resolver, holding `held` (each reference with its block's bytes) in the same state each time.
    std::function<std::unique_ptr<Resolver>()> make;
    std::vector<std::pair<AssetRef, std::string>> held;
    std::string platform = "linux";  // one whose form of each held asset is its block
    // A held reference and a platform it has a form of its own for (the derived case; none: unsupported).
    std::optional<std::pair<AssetRef, std::string>> derived;
};

// Every case against the probe's resolver: mtest's conformance cases `<subject>/resolver.<case>`.
void declare_resolver(const ResolverProbe& probe, mlibs::cts::Against who, std::source_location at = std::source_location::current());

}  // namespace mlibs::delivery::cts
