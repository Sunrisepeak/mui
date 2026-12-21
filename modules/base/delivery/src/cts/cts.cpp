// mlibs.delivery.cts — the resolver's contract (see cts.cppm).
module mlibs.delivery.cts;

import std;
import mlibs.cts;
import mlibs.delivery;

namespace mlibs::delivery::cts {

void declare_resolver(const ResolverProbe& probe, mlibs::cts::Against who, std::source_location at) {
    using mlibs::cts::Check;
    using mlibs::cts::Level;
    who.has = [derived = probe.derived.has_value()](std::string_view what) { return what != "derived" || derived; };
    mlibs::cts::against(
        std::move(who),
        [&probe, at] {
            const std::string of(resolver_contract);
            mlibs::cts::declare({.id = "resolver.load.held", .contract = of, .level = Level::exact, .body = [&probe](Check& check) {
                                     auto resolver = probe.make();
                                     check.that(!probe.held.empty(), "the probe holds something");
                                     for (const auto& [reference, bytes] : probe.held) {
                                         check.that(resolver->has(reference), std::format("`{}` {} is had", reference.kind, reference.hash));
                                         const auto loaded = resolver->load(reference, probe.platform);
                                         check.that(loaded.has_value() && *loaded == bytes, std::format("`{}` loads to its block ({})", reference.hash, loaded ? "" : loaded.error()));
                                         check.equal(hash_of(bytes), reference.hash, "the block is what its hash names");
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "resolver.load.absent", .contract = of, .level = Level::exact, .body = [&probe](Check& check) {
                                     auto resolver = probe.make();
                                     const AssetRef absent{"mesh", hash_of("no asset is these bytes")};
                                     check.that(!resolver->has(absent), "a reference not held is not had");
                                     const auto loaded = resolver->load(absent, probe.platform);
                                     check.that(!loaded.has_value() && !loaded.error().empty(), "and is refused, saying so");
                                 }},
                                at);
            mlibs::cts::declare({.id = "resolver.load.malformed", .contract = of, .level = Level::exact, .body = [&probe](Check& check) {
                                     auto resolver = probe.make();
                                     for (const AssetRef& wrong : {AssetRef{"", probe.held.empty() ? hash_of("x") : probe.held.front().first.hash}, AssetRef{"mesh", "sha256:12"},
                                                                   AssetRef{"mesh", "md5:0123"}}) {
                                         const auto loaded = resolver->load(wrong, probe.platform);
                                         check.that(!loaded.has_value() && !loaded.error().empty(), std::format("`{}` {} is no reference: refused", wrong.kind, wrong.hash));
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "resolver.release", .contract = of, .level = Level::exact, .body = [&probe](Check& check) {
                                     auto resolver = probe.make();
                                     for (const auto& [reference, bytes] : probe.held) {
                                         (void)resolver->load(reference, probe.platform);
                                         resolver->release(reference);
                                         const auto again = resolver->load(reference, probe.platform);
                                         check.that(again.has_value() && *again == bytes, std::format("`{}` let go loads again", reference.hash));
                                     }
                                 }},
                                at);
            mlibs::cts::declare({.id = "resolver.load.derived", .contract = of, .level = Level::exact, .needs = {"derived"}, .body = [&probe](Check& check) {
                                     auto resolver = probe.make();
                                     const auto& [reference, platform] = *probe.derived;
                                     const auto block = std::ranges::find(probe.held, reference, &std::pair<AssetRef, std::string>::first);
                                     const auto first = resolver->load(reference, platform), second = resolver->load(reference, platform);
                                     if (!check.that(first.has_value() && second.has_value(), std::format("`{}` loads for {}", reference.hash, platform))) return;
                                     check.that(*first == *second, "the same form each time");
                                     check.that(block == probe.held.end() || *first != block->second, std::format("{}'s form, not the block", platform));
                                 }},
                                at);
        },
        at);
}

}  // namespace mlibs::delivery::cts
