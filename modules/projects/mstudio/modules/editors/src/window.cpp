// mstudio.editors: the workbench's window — its layout as rows, columns, tab groups and areas (editors.cppm).
module mstudio.editors;

import std;
import meng.agent;
import openas;
import mlibs.json;
import omui.ui.base;
import omui.ui.palette;
import mlibs.quote;

namespace mstudio::editors {

namespace {

omui::Element node_view(Studio& studio, const LayoutNode& node, bool main);

// The areas of a node of the layout, in order.
const Area& first_area(const LayoutNode& node) { return node.children.empty() ? node.area : first_area(node.children.front()); }

// The shares of a split's panes while a hand moves one of its dividers: the two beside it share their room, the others
// stay as large as they are. Each divider is a split view of the pane before it and all after it.
struct Shares {
    std::vector<double> sizes;
    std::vector<omui::Signal<double>> ratios;  // by divider: of the pane before it, in it and all after it

    explicit Shares(const LayoutNode& node) {
        for (std::size_t index = 0; index < node.children.size(); ++index) {
            sizes.push_back(index < node.sizes.size() && node.sizes[index] > 0 ? node.sizes[index] : 1);
            if (index > 0) ratios.push_back(omui::signal(0.5));
        }
        show();
    }
    [[nodiscard]] double from(std::size_t pane) const { return std::accumulate(sizes.begin() + static_cast<std::ptrdiff_t>(pane), sizes.end(), 0.0); }
    [[nodiscard]] double share(std::size_t divider) const { return sizes[divider] / (sizes[divider] + sizes[divider + 1]); }
    void show() {
        for (std::size_t divider = 0; divider < ratios.size(); ++divider) ratios[divider].set(sizes[divider] / from(divider));
    }
    void move(std::size_t divider, double ratio) {
        const double both = sizes[divider] + sizes[divider + 1];
        sizes[divider] = std::clamp(ratio * from(divider), 0.05 * both, 0.95 * both);
        sizes[divider + 1] = both - sizes[divider];
        show();
    }
};

// The least room of an area, and of what is arranged of several: a head that can be read, and something under it.
constexpr double area_wide = 160, area_tall = 120;
double least_of(const LayoutNode& node, bool wide) {
    if (node.kind != LayoutNode::Kind::split) return wide ? area_wide : area_tall;
    double out = 0;
    for (const LayoutNode& child : node.children) out = node.row == wide ? out + least_of(child, wide) + (out > 0 ? 1 : 0) : std::max(out, least_of(child, wide));
    return out;
}

omui::Element split_of(Studio& studio, const LayoutNode& node, bool main) {
    auto shares = std::make_shared<Shares>(node);
    const auto pane = [&](std::size_t index) {
        omui::Element held = omui::box({.min_width = 0, .min_height = 0, .align = "stretch"}, {node_view(studio, node.children[index], main)});
        // Sized by the split alone (openmui's `contain: size`): what an area holds never measures the window's layout
        // again — a neighbour's text growing lays out nothing on this side.
        held.prop("contain", omui::Source(omui::Value(std::string("size"))));
        return held;
    };
    omui::Element out = pane(node.children.size() - 1);
    double after = least_of(node.children.back(), node.row);
    for (std::size_t divider = node.children.size() - 1; divider-- > 0;) {
        const std::string one = first_area(node.children[divider]).id, other = first_area(node.children[divider + 1]).id;
        std::vector<omui::Element> panes;
        panes.push_back(pane(divider));
        panes.push_back(std::move(out));
        const double least = least_of(node.children[divider], node.row);
        out = omui::split_view({.id = std::format("split.{}.{}", id_of(one), id_of(other)),
                                .first_least = least,
                                .label = std::format("{} | {}", one, other),
                                .last_least = after,
                                .min = 0.02,
                                .ratio = shares->ratios[divider],
                                .vertical = !node.row,
                                .on_changed = [shares, divider](double ratio) { shares->move(divider, ratio); },
                                // Let go: one request, as an agent moves a divider.
                                .on_committed =
                                    [&studio, shares, divider, one, other](double) {
                                        (void)studio.ask(std::format(R"({{"op":"workbench.area.resize","area":{},"beside":{},"share":{:.4f}}})", mlibs::quote::json(one), mlibs::quote::json(other),
                                                                     shares->share(divider)));
                                    },
                                .grow = 1},
                               std::move(panes));
        after += least + 1;
    }
    return out;
}

omui::Element node_view(Studio& studio, const LayoutNode& node, bool main) {
    switch (node.kind) {
    case LayoutNode::Kind::area: return area_view(studio, node.area, nullptr, main, false);
    case LayoutNode::Kind::tabs:
        if (node.children.empty()) return omui::box();
        return area_view(studio, node.children[std::min(node.active, node.children.size() - 1)].area, &node, main, false);
    case LayoutNode::Kind::split: break;
    }
    return node.children.empty() ? omui::box() : split_of(studio, node, main);
}

// The area of an id in a node of the layout; none: null.
const Area* area_in(const LayoutNode& node, std::string_view id) {
    if (node.children.empty()) return node.area.id == id ? &node.area : nullptr;
    for (const LayoutNode& child : node.children)
        if (const Area* found = area_in(child, id)) return found;
    return nullptr;
}

// A window's areas: the one over the whole of it, else every one as they are laid out.
omui::Element areas_view(Studio& studio, const Window& window, bool main) {
    const Area* const whole = window.maximized.empty() ? nullptr : area_in(window.root, window.maximized);
    return whole ? area_view(studio, *whole, nullptr, main, true) : node_view(studio, window.root, main);
}

// How long a window may take to find its graphics device before it says that there is none (seconds).
constexpr double device_awaited = 5;

// The signals read again every quarter of a second (a timer that keeps no run from settling); while a service plugin
// owes an answer, it is listened to every frame, and what it changed read as soon as it has given it.
void follow(Studio& studio, omui::Runtime& runtime, double read = -1, bool owed = false) {
    const bool awaited = studio.workbench().plugins().poll();
    attend(studio, runtime);
    const double now = runtime.now().count();
    if (read < 0 || now - read >= 0.25 || (owed && !awaited)) {
        studio.refresh();
        studio.read_status(now);
        studio.keep_reviews(runtime, false);
        read = now;
        studio.on_cpu.set(now > device_awaited && !runtime.deterministic() && !runtime.on_device());
    }
    runtime.ambient_after(omui::seconds(awaited ? 1.0 / 120 : 0.25), [&studio, &runtime, read, awaited] { follow(studio, runtime, read, awaited); });
}

}  // namespace

Layout canvas_layout(std::string title) {
    Layout layout;
    layout.home = "canvas";
    layout.windows.push_back({.id = "main", .title = std::move(title),
                              .root = {.kind = LayoutNode::Kind::area, .row = true, .sizes = {}, .children = {}, .active = 0,
                                       .area = {.id = "canvas", .editor = "canvas", .of = {}, .state = {}, .subject = {}}}});
    return layout;
}

Layout first_layout(const FirstLayout& with) {
    const auto area = [](std::string_view editor, std::string of = {}, std::string subject = {}) {
        return LayoutNode{.kind = LayoutNode::Kind::area, .row = true, .sizes = {}, .children = {}, .active = 0,
                          .area = {.id = std::string(editor), .editor = std::string(editor), .of = std::move(of), .state = {}, .subject = std::move(subject)}};
    };
    const auto split = [](bool row, std::vector<double> sizes, std::vector<LayoutNode> children) {
        return LayoutNode{.kind = LayoutNode::Kind::split, .row = row, .sizes = std::move(sizes), .children = std::move(children), .active = 0, .area = {}};
    };
    LayoutNode seen = area("preview", with.document, with.subject);
    if (with.timeline) seen = split(false, {7, 3}, {std::move(seen), area("timeline", with.document, with.subject)});
    Layout layout;
    layout.home = "preview";
    layout.windows.push_back({.id = "main", .title = with.title,
                              .root = with.properties ? split(true, {3, 9, 4}, {area("outline"), std::move(seen), area("properties")}) : split(true, {1, 3}, {area("outline"), std::move(seen)})});
    return layout;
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
                            else out.push_back(areas_view(studio, *found, false));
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

omui::Element window(Studio& studio, bool barred) {
    std::vector<omui::Element> rows;
    rows.push_back(omui::separator());
    rows.push_back(omui::dynamic([&studio] {
        (void)studio.layout.get();
        omui::languages().track();  // the window made again in the person's language when it changes
        const Layout& layout = studio.workbench().layout();
        std::vector<omui::Element> out;
        // The main window: the first (the canvas, its cards, is an area's editor: `canvas`).
        if (layout.windows.empty()) out.push_back(omui::text({.id = "workbench.empty", .text = words("window.empty"), .color = "text_muted"}));
        else if (studio.workbench().in_designer()) out.push_back(designer_ground(studio, areas_view(studio, layout.windows.front(), true)));
        else out.push_back(areas_view(studio, layout.windows.front(), true));
        return out;
    }));
    rows.push_back(notices(studio));
    // What is in the window reviewed on a layer over it, under the bar: a mark is the person's request, as any.
    omui::ReviewTools tools;
    tools.ask = [&studio](std::string_view request) -> std::expected<omui::Value, std::string> {
        const Studio::Reply reply = studio.ask(request);
        if (!reply.done) return std::unexpected(reply.text.empty() ? reply.code : reply.text);
        auto data = omui::parse_json(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data));
        return data ? std::move(*data) : omui::Value{omui::Value::Map{}};
    };
    tools.live = {"window/bar", "window/controls", "workbench.bar", "workbench.commands"};  // the bar with the window's buttons in it; the palette
    tools.hidden = {std::string(omui::agent_presence_slot)};
    rows.push_back(omui::review_layer("workbench.review", studio.reviewing, std::move(tools)));
    omui::Element whole = omui::column({.id = "workbench.window", .min_height = 0, .grow = 1, .background = "background"}, std::move(rows));
    // (A bar in the window itself stands over that column: the layer, which fills it, leaves the bar to be pressed.)
    if (barred) whole = omui::column({.min_height = 0, .grow = 1, .background = "background"}, {bar(studio), std::move(whole)});
    // The window's keys run its commands; one that wants something said is asked for in the palette.
    return omui::command_keys({.id = "workbench", .keymap = studio.command_set(), .set = studio.command_set(),
                               .on_asked = [&studio](std::string) { studio.finding.set(true); },
                               .on_ran =
                                   [&studio](std::string, bool done, std::string why) {
                                       if (!done && !why.empty()) studio.say(std::move(why));
                                   },
                               .grow = 1},
                              {std::move(whole), palette_of(studio)});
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
    // The pictures of a review lie in the local state of the project (`.mstudio/`): never committed or exported.
    books.annotations->set_pictures(project / ".mstudio" / "reviews");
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
    studio.workbench().window_tells([&studio, &runtime] { return window_status(studio, runtime); });  // before the bar is read: it says how the window runs
    studio.share(governance);
    studio.follow_changes(runtime);
    studio.read_reviews(runtime, project);
    studio.read_status(runtime.now().count());  // the bar whole in the window's first frame
    runtime.ambient_after(omui::seconds(0.25), [&studio, &runtime] { follow(studio, runtime); });
}

void detach(Studio& studio, omui::Runtime& runtime) {
    studio.keep_reviews(runtime, true);
    studio.workbench().window_tells(nullptr);
    studio.shows_in(nullptr);
    studio.unserve();
    runtime.kernel_books().wake = nullptr;
    runtime.kernel_books().role_of = nullptr;
    runtime.kernel_books().person.clear();
}

}  // namespace mstudio::editors
