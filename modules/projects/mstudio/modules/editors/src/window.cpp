// mstudio.editors: the workbench's window — its layout as rows, columns, tab groups and areas (editors.cppm).
module mstudio.editors;

import std;
import meng.agent;
import openas;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

// An area's title: its editor and what it shows.
std::string title_of(const Area& area) { return area.of.empty() ? area.editor : std::format("{} · {}", area.editor, area.of); }

omui::Element area_view(Studio& studio, const Area& area) {
    return omui::column({.id = "area." + id_of(area.id), .min_width = 0, .min_height = 0, .grow = 1, .background = "surface", .label = title_of(area)},
                        {omui::row({.padding = omui::Edges(4, 8), .background = "surface_variant"},
                                   {omui::text({.id = "area." + id_of(area.id) + ".title", .text = title_of(area), .style = "label", .color = "text_muted"})}),
                         omui::column({.min_height = 0, .grow = 1}, {view_of(area.editor)(studio, area)})});
}

omui::Element node_view(Studio& studio, const LayoutNode& node) {
    switch (node.kind) {
    case LayoutNode::Kind::area: return area_view(studio, node.area);
    case LayoutNode::Kind::tabs: {
        if (node.children.empty()) return omui::box();
        const std::size_t active = std::min(node.active, node.children.size() - 1);
        std::vector<omui::Element> tabs;
        for (const LayoutNode& child : node.children) tabs.push_back(omui::tab({.id = "tab." + id_of(child.area.id), .text = title_of(child.area)}));
        const std::string group = "tabs." + id_of(node.children.front().area.id);
        return omui::column({.id = group + ".group", .min_width = 0, .min_height = 0, .grow = 1},
                            {omui::tabs({.id = group,
                                         .selected = "tab." + id_of(node.children[active].area.id),
                                         // Choosing a tab is the request an agent would send: the area to the front.
                                         .on_changed =
                                             [&studio](std::string tab) {
                                                 const std::string area = tab.substr(std::string_view("tab.").size());
                                                 // An id came from an area's: '.' stands for the '/' it had — the areas are looked up by it.
                                                 for (const Area* each : areas_of(studio.workbench().layout()))
                                                     if (id_of(each->id) == area)
                                                         (void)studio.ask(std::format(R"({{"op":"workbench.area.show","area":{}}})", mlibs::quote::json(each->id)));
                                             }},
                                        std::move(tabs)),
                             area_view(studio, node.children[active].area)});
    }
    case LayoutNode::Kind::split: break;
    }
    // A split: its children side by side (a row) or one above another, each growing by its share.
    std::vector<omui::Element> children;
    for (std::size_t index = 0; index < node.children.size(); ++index) {
        const double share = index < node.sizes.size() && node.sizes[index] > 0 ? node.sizes[index] : 1;
        // A basis of nothing along the split: the shares divide its whole length, whatever each holds.
        omui::BoxOptions child{.min_width = 0, .min_height = 0, .align = "stretch", .grow = static_cast<float>(share), .shrink = 1};
        if (node.row) child.width = 0;
        else child.height = 0;
        omui::Element held = omui::box(std::move(child), {node_view(studio, node.children[index])});
        // Sized by the split alone (openmui's `contain: size`): what an area holds never measures the window's layout
        // again — a neighbour's text growing lays out nothing on this side.
        held.prop("contain", omui::Source(omui::Value(std::string("size"))));
        children.push_back(std::move(held));
    }
    omui::BoxOptions options{.min_width = 0, .min_height = 0, .gap = 1, .align = "stretch", .grow = 1, .background = "border"};
    return node.row ? omui::row(std::move(options), std::move(children)) : omui::column(std::move(options), std::move(children));
}

// The signals read again every quarter of a second (a timer that keeps no run from settling); while a service plugin
// owes an answer, it is listened to every frame, and what it changed read as soon as it has given it.
void follow(Studio& studio, omui::Runtime& runtime, double read = -1, bool owed = false) {
    const bool awaited = studio.workbench().plugins().poll();
    const double now = runtime.now().count();
    if (read < 0 || now - read >= 0.25 || (owed && !awaited)) {
        studio.refresh();
        read = now;
    }
    runtime.ambient_after(omui::seconds(awaited ? 1.0 / 120 : 0.25), [&studio, &runtime, read, awaited] { follow(studio, runtime, read, awaited); });
}

}  // namespace

Layout first_layout(std::string_view document) {
    Layout layout;
    layout.home = "preview";
    LayoutNode root{.kind = LayoutNode::Kind::split, .row = true, .sizes = {1, 3}, .children = {}, .active = 0, .area = {}};
    root.children.push_back({.kind = LayoutNode::Kind::area, .row = true, .sizes = {}, .children = {}, .active = 0, .area = {.id = "outline", .editor = "outline", .of = {}, .state = {}}});
    root.children.push_back(
        {.kind = LayoutNode::Kind::area, .row = true, .sizes = {}, .children = {}, .active = 0, .area = {.id = "preview", .editor = "preview", .of = std::string(document), .state = {}}});
    layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(root)});
    return layout;
}

// The status bar: the agents' level and what waits for the person, always in sight (D-345), whether the project is
// saved (pressing it saves now), and the stop for all.
omui::Element status_bar(Studio& studio) {
    return omui::row({.id = "workbench.status", .padding = omui::Edges(4, 10), .gap = 10, .align = "center", .background = "surface_variant"},
                     {omui::text({.id = "workbench.status.policy",
                                  .text = omui::derive([&studio] {
                                      const std::string said = studio.policy.get();
                                      return said.empty() ? std::string("agents: not governed here") : said;
                                  }),
                                  .style = "caption",
                                  .color = "text_muted"}),
                      omui::spacer(),
                      omui::when([&studio] { return !studio.followed.get().empty(); },
                                 [&studio] {
                                     return omui::text({.id = "workbench.followed", .text = omui::derive([&studio] { return studio.followed.get(); }), .style = "caption", .color = "text_muted"});
                                 }),
                      omui::when([&studio] { return studio.unsaved.get().has_value(); },
                                 [&studio] {
                                     return omui::button({.id = "workbench.save",
                                                          .text = omui::derive([&studio] {
                                                              const Unsaved left = studio.unsaved.get().value_or(Unsaved{});
                                                              if (!left.why.empty()) return words("window.unsaved_why", omui::Value{}.set("files", static_cast<double>(left.files)).set("why", left.why));
                                                              return left.files == 0 ? words("window.saved") : words("window.unsaved", omui::Value{}.set("files", static_cast<double>(left.files)));
                                                          }),
                                                          .variant = omui::ButtonVariant::ghost,
                                                          .on_activated = [&studio] { (void)studio.ask(R"({"op":"workbench.save"})"); }});
                                 }),
                      omui::button({.id = "workbench.stop", .text = spoken("window.stop"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio] {
                                        (void)studio.ask(R"({"op":"workbench.stop"})");
                                    }})});
}

omui::Element window_of(Studio& studio, std::string_view window) {
    return omui::column({.id = std::format("workbench.{}", id_of(window)), .grow = 1, .background = "background"},
                        {omui::dynamic([&studio, window = std::string(window)] {
                            (void)studio.layout.get();
                            omui::languages().track();
                            const Layout& layout = studio.workbench().layout();
                            std::vector<omui::Element> out;
                            const auto found = std::ranges::find(layout.windows, window, &Window::id);
                            if (found == layout.windows.end()) out.push_back(omui::text({.id = std::format("workbench.{}.empty", id_of(window)), .text = words("window.empty"), .color = "text_muted"}));
                            else out.push_back(node_view(studio, found->root));
                            return out;
                        })});
}

struct FollowedWindows::Impl {
    Studio& studio;
    WindowsHost host;
    std::vector<std::string> opened;
    std::optional<omui::Watch> watch;
    // The host's windows made to be the layout's: those it has opened, those it has not closed.
    void follow() {
        const Layout& layout = studio.workbench().layout();
        std::vector<std::string> wanted;
        for (std::size_t index = 1; index < layout.windows.size(); ++index) wanted.push_back(layout.windows[index].id);
        for (const std::string& gone : std::vector<std::string>(opened))
            if (!std::ranges::contains(wanted, gone)) {
                if (host.close) host.close(gone);
                std::erase(opened, gone);
            }
        for (std::size_t index = 1; index < layout.windows.size(); ++index) {
            const Window& window = layout.windows[index];
            if (std::ranges::contains(opened, window.id) || !host.open) continue;
            auto made = host.open(window.id, window.title);
            if (!made || !*made) continue;
            (*made)->mount("main", window_of(studio, window.id));
            opened.push_back(window.id);
        }
    }
};

FollowedWindows::FollowedWindows(Studio& studio, WindowsHost host) : impl_(std::make_unique<Impl>(Impl{.studio = studio, .host = std::move(host), .opened = {}, .watch = {}})) {
    Impl* held = impl_.get();
    impl_->watch.emplace([held] {
        (void)held->studio.layout.get();
        // What opening a window reads (its view mounted) is not what this follows: the layout alone.
        omui::untracked([held] { held->follow(); });
    });
}

FollowedWindows::~FollowedWindows() {
    impl_->watch.reset();
    for (const std::string& window : impl_->opened)
        if (impl_->host.close) impl_->host.close(window);
}

std::vector<std::string> FollowedWindows::open() const { return impl_->opened; }

omui::Element window(Studio& studio) {
    return omui::column({.id = "workbench", .grow = 1, .background = "background"}, {omui::dynamic([&studio] {
                            (void)studio.layout.get();
                            omui::languages().track();  // the window made again in the person's language when it changes
                            const Layout& layout = studio.workbench().layout();
                            std::vector<omui::Element> out;
                            // The main window: the first (the canvas, its cards, is an area's editor: `canvas`).
                            if (layout.windows.empty())
                                out.push_back(omui::text({.id = "workbench.empty", .text = words("window.empty"), .color = "text_muted"}));
                            else out.push_back(node_view(studio, layout.windows.front().root));
                            return out;
                        }),
                                                                                       status_bar(studio)});
}

void attach(Studio& studio, omui::Runtime& runtime, const std::filesystem::path& project) {
    studio.serve(runtime);  // the workbench, the domains and the active plugins' subjects, to its agents
    studio.shows_in(&runtime, project);
    // The agents are governed here: the runtime's access, a level for all (open in development, else edit) and one
    // an agent, what waits for the person, and the books every session shares.
    auto& books = runtime.kernel_books();
    const auto& access = runtime.agent_access().control_binding();
    if (!books.levels) {
        books.levels = std::make_shared<meng::agent::control::Levels>();
        books.levels->level = access && access->effective().mode == meng::agent::control::Mode::development ? meng::agent::control::Level::open
                                                                                                         : meng::agent::control::Level::edit;
    }
    if (!books.approvals) books.approvals = std::make_shared<meng::agent::Approvals>();
    if (!books.annotations) books.annotations = std::make_shared<meng::agent::Annotations>();
    // An operation an agent asks that no subject serves yet: the plugins that activate on it (their manifests'
    // `activation.operations`) activated, their subjects served from then on and the request answered by them.
    books.wake = [&studio](std::string_view operation) {
        std::vector<meng::agent::Subject*> out;
        PluginHost& plugins = studio.workbench().plugins();
        if (plugins.asked(operation).empty()) return out;
        for (meng::agent::Subject* subject : plugins.subjects())
            if (std::ranges::any_of(subject->operations(), [&](const auto& entry) { return entry.operation.name == operation; })) out.push_back(subject);
        return out;
    };
    // The roles a person defines and gives here: each participant's session takes its role from them.
    // The person here: their own pointer and selection are not marked in their window.
    books.person = meng::agent::participant_of(studio.person());
    auto roles = std::make_shared<Roles>();
    books.role_of = [roles](const openas::Actor& actor) { return roles->of(actor); };
    const Governance governance{.access = access, .levels = books.levels, .approvals = books.approvals, .claims = books.claims, .facts = books.facts,
                                .changes = books.changes, .annotations = books.annotations, .presence = books.presence,
                                .acts = books.acts,
                                .clock = [&runtime] { return runtime.now().count(); }, .roles = roles};
    studio.workbench().govern(governance);
    studio.share(governance);
    studio.follow_changes(runtime);
    runtime.ambient_after(omui::seconds(0.25), [&studio, &runtime] { follow(studio, runtime); });
}

void detach(Studio& studio, omui::Runtime& runtime) {
    studio.shows_in(nullptr);
    studio.unserve();
    runtime.kernel_books().wake = nullptr;
    runtime.kernel_books().role_of = nullptr;
    runtime.kernel_books().person.clear();
}

}  // namespace mstudio::editors
