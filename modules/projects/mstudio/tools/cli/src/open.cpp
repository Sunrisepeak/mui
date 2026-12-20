// mstudio open — Meng Studio's workbench on a project (cli.cppm): hanim's documents as a built-in domain plugin, the
// project's layout or a first one (the outline beside the preview), the window of mstudio.editors.
module mstudio.cli;

import std;
import mcpplibs.os;
import mlibs.json;
import mstudio.editors;
import omui;
import hanim.studio;

namespace mstudio::cli {

namespace {

// hanim's documents as a built-in domain plugin: what the workbench's editors open.
struct AnimationDomain final : Plugin {
    hanim::studio::Documents documents;
    explicit AnimationDomain(const std::filesystem::path& directory) : documents(directory) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&documents}; }
};

Manifest animation_manifest() {
    Manifest manifest;
    manifest.name = "hanim.documents";
    manifest.version = {0, 1, 0};
    manifest.role = Role::domain;
    manifest.tier = Tier::builtin;
    manifest.design = std::string(meng::agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

}  // namespace

int open_workbench(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path dir = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or("."));
    if (!std::filesystem::is_directory(dir)) {
        err << std::format("mstudio open: `{}` is no directory: name a project's (`--dir`)\n", mcpplibs::os::fs::utf8(dir));
        return 2;
    }
    // The one domain plugin: hanim's documents, built in and enabled (nothing in particular activates it: at once).
    PluginHost plugins;
    plugins.add_builtin(animation_manifest(), [dir](const Manifest&) { return std::make_unique<AnimationDomain>(dir); });
    if (auto enabled = plugins.enable("hanim.documents"); !enabled) {
        err << std::format("mstudio open: {}\n", enabled.error());
        return 1;
    }
    std::vector<meng::agent::Subject*> domains = plugins.subjects();
    meng::agent::Design* design = domains.empty() ? nullptr : domains.front()->design();
    // The layout: the project's, or one made for its first document (or the one named).
    Layout layout;
    const std::filesystem::path kept = dir / "studio.workbench.xdef.json";
    if (std::filesystem::exists(kept)) {
        auto loaded = load_layout(kept);
        if (!loaded) {
            err << std::format("mstudio open: {}\n", to_text(loaded.error()));
            return 1;
        }
        layout = std::move(*loaded);
    } else {
        std::string document = arguments.value("document").value_or("");
        if (document.empty() && design)
            if (auto first = design->children(""); first && !first->empty()) document = first->front().address;
        layout = editors::first_layout(document);
    }
    Workbench workbench(std::move(layout), plugins);
    editors::add_editors(workbench);
    editors::Studio studio(workbench, std::move(domains));
    omui::RunOptions options;
    if (const auto png = arguments.value("png")) {
        options.headless = true;
        options.png = mcpplibs::os::fs::from_utf8(*png);
    }
    omui::AppSpec spec;
    spec.id = "dev.meng.studio";
    spec.title = "Meng Studio";
    spec.size = {1280, 800};
    spec.view = [&studio] { return editors::window(studio); };
    spec.setup = [&studio](omui::Runtime& runtime) { editors::attach(studio, runtime); };
    spec.teardown = [&studio](omui::Runtime& runtime) { editors::detach(studio, runtime); };
    const int code = omui::run(std::move(spec), options);
    out << std::format(R"({{"dir":{},"domain":{},"exit":{}}})", mlibs::json::quote(mcpplibs::os::fs::utf8(std::filesystem::absolute(dir))),
                       mlibs::json::quote(studio.domain()), code)
        << '\n';
    return code;
}

}  // namespace mstudio::cli
