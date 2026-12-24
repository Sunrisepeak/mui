// mstudio.project.views (see views.cppm).
module mstudio.project.views;

import std;
import meng.agent;
import mstudio.editors;
import mrender.vector;
import omui.viewdoc.design;
import omui.theme.compact;
import omui.theme.default_theme;
import omui.theme.neutral;

namespace mstudio {

namespace {

struct ViewsDomain final : Plugin {
    omui::viewdoc::design::Views views;
    explicit ViewsDomain(const std::filesystem::path& directory) : views(directory, {"neutral", "compact"}) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&views}; }
};

}  // namespace

Domain views() {
    return {.manifest = domain_manifest("omui.views"),
            .make = [](const std::filesystem::path& project) -> std::unique_ptr<Plugin> {
                // What a view names, and the looks it is drawn in: the workbench's own.
                editors::register_components();
                for (const auto add : {omui::themes::add_default, omui::themes::add_compact, omui::themes::add_neutral}) (void)add();
                return std::make_unique<ViewsDomain>(project);
            },
            .draws = Domain::Drawer{.subject = "view",
                                    .of = [](Plugin& served) -> editors::Drawer {
                                        auto& views = static_cast<ViewsDomain&>(served).views;
                                        return [&views](std::string_view of, double time) -> std::expected<editors::Drawing, std::string> {
                                            const auto shown = views.drawing(of, time);
                                            if (!shown) return std::unexpected(shown.error());
                                            return editors::Drawing{.list = shown->list, .width = shown->width, .height = shown->height, .background = shown->background};
                                        };
                                    },
                                    .device_leaves = {}}};
}

}  // namespace mstudio
