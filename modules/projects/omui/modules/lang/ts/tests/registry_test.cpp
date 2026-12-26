// omui's kinds are registered where every tool reads them (its manifest's [package.metadata.openmui.xdef],
// mlibs.xdef): the same kinds, by the same define modules, as the define modules this package writes.
import std;
import mcpplibs.mtest;
import mlibs.xdef.tool;
import omui.lang.ts;
import hanim.timeline;

using namespace mcpplibs::mtest;

UTest cases{"lang.ts registry", [] {
    "the manifest registers omui's kinds as its define modules define them"_test = [] {
        const auto here = std::filesystem::path(std::source_location::current().file_name()).parent_path();
        const auto workspace = mlibs::xdef::workspace_of(here);
        expect(workspace.has_value()) << "in the repository's workspace";
        if (!workspace) return;
        const auto registry = mlibs::xdef::Registry::read(*workspace);
        expect(registry.has_value()) << (registry ? "" : registry.error());
        if (!registry) return;
        const auto registered = [&](std::string_view module, bool any_owner = false) {
            std::set<std::string> out;
            for (const auto& kind : registry->kinds)
                if (kind.module == module && (any_owner || kind.owner == "omui.lang.ts")) out.insert(kind.name);
            return out;
        };
        const auto written = [](std::span<const std::string_view> kinds) { return std::set<std::string>(kinds.begin(), kinds.end()); };
        expect(registered("openmui/define") == written(omui::lang::ts::spec_kinds));
        // omui's define module: what its owners register (omui.lang.ts; mrender.effect the effect, the kind it reads).
        expect(registered("omui/define", true) == written(omui::lang::ts::omui_kinds));
        // hanim's, which omui's tools read: what its owner registers (sunrisepeak.hanim).
        expect(registered("hanim/define", true) == written(hanim::timeline::define_kinds));
        // The foundation's, which omui's tools read: what its owners register (mlibs.ops, mlibs.project).
        expect(registered("mlibs/define", true) == written(omui::lang::ts::foundation_kinds));
    };
}};
