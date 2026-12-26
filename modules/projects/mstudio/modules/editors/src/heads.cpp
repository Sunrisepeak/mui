// mstudio.editors: an area and its head (editors.cppm; D-444), the same for every editor — what editor it is, pressed,
// another in its place; what it shows, and who else is there; the whole window for it; and what else is done with an
// area. Each is a request of the workbench's catalog, as an agent sends it. A head, or a tab, dragged onto another area
// moves it there (`dock_area`; `workbench.area.move`).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.quote;
import omui.ui.base;
import omui.ui.manipulate;

namespace mstudio::editors {
namespace {

std::string area_request(std::string_view operation, const Area& area, std::string_view rest = {}) {
    return std::format(R"({{"op":"workbench.{}","area":{}{}{}}})", operation, mlibs::quote::json(area.id), rest.empty() ? "" : ",", rest);
}

// The editors there are, in the groups a person looks for them in; the plugins' after them.
struct Group {
    std::string_view name;
    std::vector<std::string> editors;
};
std::vector<Group> grouped(const Workbench& workbench) {
    std::vector<Group> out{{"design", {"outline", "preview", "properties", "viewport", "canvas", "assets"}},
                           {"time", {"timeline", "keys", "curves"}},
                           {"work", {"history", "commits", "activity", "annotations", "participants"}},
                           {"tools", {"operations", "console", "source", "plugins"}}};
    Group added{"plugins", {}};
    std::vector<std::string> here;
    for (const EditorType& type : workbench.editors()) {
        here.push_back(type.id);
        if (!type.plugin.empty()) added.editors.push_back(type.id);
    }
    for (Group& group : out) std::erase_if(group.editors, [&](const std::string& id) { return !std::ranges::contains(here, id); });
    if (!added.editors.empty()) out.push_back(std::move(added));
    std::erase_if(out, [](const Group& group) { return group.editors.empty(); });
    return out;
}

// Every editor by its icon and name, one pressed to put it in the area's place.
omui::Element choices(Studio& studio, const Area& area, omui::Signal<bool> open) {
    const std::string base = "area." + id_of(area.id) + ".choice.";
    std::vector<omui::Element> columns;
    for (const Group& group : grouped(studio.workbench())) {
        std::vector<omui::Element> held;
        held.push_back(omui::box({.padding = omui::Edges(measures::gap)}, {quiet_text({}, words(std::format("editor_group.{}", group.name)))}));
        for (const std::string& editor : group.editors)
            held.push_back(low(omui::button({.id = base + id_of(editor), .icon = editor_icon(editor), .text = editor_name(editor),
                                             .variant = editor == area.editor ? omui::ButtonVariant::secondary : omui::ButtonVariant::ghost,
                                             .on_activated =
                                                 [&studio, area, editor, open]() mutable {
                                                     open.set(false);
                                                     if (editor != area.editor) (void)studio.ask(area_request("area.switch", area, std::format("\"editor\":{}", mlibs::quote::json(editor))));
                                                 }}),
                               measures::row, 2 * measures::gap));
        columns.push_back(omui::column({.gap = 1, .align = "start"}, std::move(held)));
    }
    return omui::row({.gap = 2 * measures::gap, .align = "start"}, std::move(columns));
}

// What else is done with an area: the menu at its head's end.
omui::Element menu_of(Studio& studio, const Area& area, bool main, omui::Signal<bool> open) {
    const std::string base = "area." + id_of(area.id) + ".more.";
    const auto item = [&](std::string_view name, std::string request) {
        return omui::menu_item({.id = base + std::string(name), .text = words(std::format("area.{}", name)), .on_activated = [&studio, open, request = std::move(request)]() mutable {
                                    open.set(false);
                                    (void)studio.ask(request);
                                }});
    };
    const auto beside = [&](std::string_view side) {
        const std::string of = area.of.empty() ? std::string() : std::format(",\"of\":{}", mlibs::quote::json(area.of));
        return std::format(R"({{"op":"workbench.area.open","editor":{}{},"beside":{},"side":"{}"}})", mlibs::quote::json(area.editor), of, mlibs::quote::json(area.id), side);
    };
    return omui::menu({.id = "area." + id_of(area.id) + ".more.menu", .open = open},
                      {item("split_right", beside("right")), item("split_down", beside("bottom")), item("tab", beside("tab")),
                       main ? item("detach", area_request("area.detach", area)) : item("dock", area_request("area.dock", area)),
                       item("collapse", area_request("canvas.collapse", area)), item("close", area_request("area.close", area))});
}

// The group of tabs an area is one of; none: null.
const LayoutNode* group_of(const LayoutNode& node, std::string_view area) {
    if (node.kind == LayoutNode::Kind::tabs && std::ranges::any_of(node.children, [&](const LayoutNode& child) { return child.area.id == area; })) return &node;
    for (const LayoutNode& child : node.children)
        if (const LayoutNode* found = group_of(child, area)) return found;
    return nullptr;
}

// What was carried from `area` — the tab pressed, else the area — put where it was let go: beside `onto`, or among its
// tabs. Onto its own group, a tab goes to a side of another of them.
void dock(Studio& studio, const std::string& area, std::string_view from, const std::string& onto, const std::string& side) {
    std::string moved = area;
    const std::vector<const Area*> every = areas_of(studio.workbench().layout());
    for (const auto part : std::views::split(from, '/'))
        if (const std::string_view segment(part.begin(), part.end()); segment.starts_with("tab."))
            for (const Area* each : every)
                if (id_of(each->id) == segment.substr(4)) moved = each->id;
    std::string beside = onto;
    if (beside == moved) {
        beside.clear();
        for (const Window& window : studio.workbench().layout().windows)
            if (const LayoutNode* const group = group_of(window.root, moved))
                for (const LayoutNode& child : group->children)
                    if (beside.empty() && child.area.id != moved) beside = child.area.id;
        if (beside.empty()) return;  // it is alone: there already
    }
    (void)studio.ask(std::format(R"({{"op":"workbench.area.move","area":{},"beside":{},"side":{}}})", mlibs::quote::json(moved), mlibs::quote::json(beside), mlibs::quote::json(side)));
}

// The tabs of a group, in place of the editor's name.
omui::Element tabs_of(Studio& studio, const LayoutNode& group) {
    std::vector<omui::Element> tabs;
    std::map<std::string, int> titled;  // (the second of one name is its second)
    for (const LayoutNode& child : group.children) {
        std::string title = title_of(child.area);
        if (const int nth = ++titled[title]; nth > 1) title += std::format(" ({})", nth);
        omui::Element tab = omui::tab({.id = "tab." + id_of(child.area.id), .text = std::move(title)});
        tab.prop("min_height", omui::Source(omui::Value(static_cast<double>(measures::head)))).prop("padding", omui::Prop<omui::Edges>(omui::Edges(0, 2 * measures::gap)).source());
        tabs.push_back(std::move(tab));
    }
    return omui::tabs({.id = "tabs." + id_of(group.children.front().area.id),
                       .selected = "tab." + id_of(group.children[std::min(group.active, group.children.size() - 1)].area.id),
                       // Choosing a tab is the request an agent would send: the area to the front.
                       .on_changed =
                           [&studio](std::string tab) {
                               const std::string area = tab.substr(std::string_view("tab.").size());
                               // An id came from an area's: '.' stands for the '/' it had — the areas are looked up by it.
                               for (const Area* each : areas_of(studio.workbench().layout()))
                                   if (id_of(each->id) == area) (void)studio.ask(area_request("area.show", *each));
                           }},
                      std::move(tabs));
}

}  // namespace

std::string title_of(const Area& area) { return area.of.empty() ? editor_name(area.editor) : std::format("{} · {}", editor_name(area.editor), area.of); }

omui::Element area_view(Studio& studio, const Area& area, const LayoutNode* group, bool main, bool maximized) {
    const std::string base = "area." + id_of(area.id);
    auto choosing = omui::signal(false), more = omui::signal(false);
    // A canvas by itself is the window's ground: its bar is over it, and a head would say nothing more.
    if (area.editor == "canvas" && !group && main && areas_of(studio.workbench().layout()).size() == 1) return view_of(area.editor)(studio, area);
    // Of a designer's interface what is worked on fills the window: the bar says where it is, a head nothing more.
    if (main && !group && !area.of.empty() && studio.workbench().in_designer())
        return omui::column({.id = base, .min_width = 0, .min_height = 0, .grow = 1, .background = "background", .label = title_of(area),
                             .on = {{"pointer_enter", [&studio, id = area.id](const omui::Value&) { studio.in_front.set(id); }}}},
                            {view_of(area.editor)(studio, area)});
    std::vector<omui::Element> head;
    if (group) head.push_back(tabs_of(studio, *group));
    // The editor by its name, another in its place where pressed; of a group, whose tabs have the names, the mark alone.
    if (group) head.push_back(tool(base + ".editor", "chevron_down", spoken("area.another"), [choosing]() mutable { choosing.set(!choosing.peek()); }));
    else
        head.push_back(low(omui::button({.id = base + ".editor", .icon = editor_icon(area.editor), .text = editor_name(area.editor), .variant = omui::ButtonVariant::ghost,
                                         .on_activated = [choosing]() mutable { choosing.set(!choosing.peek()); }, .description = words("area.another")}),
                           measures::tool, 1.5f * measures::gap));
    head.push_back(omui::popover({.id = base + ".choices", .arrow = false, .label = words("area.another"), .open = choosing},
                                 {omui::when([choosing] { return choosing.get(); }, [&studio, area, choosing] { return choices(studio, area, choosing); })}));
    // (Of a head too narrow for all, the document's name leaves first, then the tool that fills the window.)
    if (!group && !area.of.empty()) {
        omui::Element of = quiet_text(base + ".of", area.of);
        of.prop("min_width", omui::Source(omui::Value(64.0))).prop("priority", omui::Source(omui::Value(std::int64_t{1})));
        head.push_back(std::move(of));
    }
    head.push_back(omui::spacer());
    // Who else is inside the document it shows (their selections and claims): before the tools, so that nothing a person
    // reaches for moves as others come and go; in a place of its own that is always there, so that no path of the tools
    // after it changes either.
    if (area.editor == "preview" || !area.of.empty())
        head.push_back(omui::row({.id = base + ".present"}, {omui::dynamic([&studio, area, base] {
            (void)studio.presence.get();
            std::vector<omui::Element> out;
            if (auto here = studio.presence_in(area.of, studio.domain(area)); !here.empty()) out.push_back(omui::presence_marks(std::move(here), base + ".here"));
            return out;
        })}));
    omui::Element fill = tool(base + ".maximize", maximized ? "restore" : "maximize", spoken(maximized ? "area.restore" : "area.maximize"),
                              [&studio, request = area_request("area.maximize", area)] { (void)studio.ask(request); });
    fill.prop("priority", omui::Source(omui::Value(std::int64_t{2})));
    head.push_back(std::move(fill));
    head.push_back(tool(base + ".more", "more", spoken("area.more"), [more]() mutable { more.set(!more.peek()); }));
    head.push_back(omui::when([more] { return more.get(); }, [&studio, area, main, more] { return menu_of(studio, area, main, more); }));
    omui::Element whole = omui::column({.id = base, .min_width = 0, .min_height = 0, .grow = 1, .background = "surface", .label = title_of(area),
                                        .on = {{"pointer_enter", [&studio, id = area.id](const omui::Value&) { studio.in_front.set(id); }}}},
                                       {omui::row({.id = base + ".head", .height = measures::head, .padding = omui::Edges(0, measures::gap), .gap = measures::gap / 2, .align = "center", .shrink = 0.0f, .background = "surface_variant",
                                                   .clip = true, .overflow = "fold"},
                                                  std::move(head)),
                                        omui::column({.min_height = 0, .grow = 1}, {view_of(area.editor)(studio, area)})});
    // Carried by its head, or a tab of it, to another area.
    omui::Element out = omui::dock_area({.id = base + ".dock", .dock_id = area.id, .handle = static_cast<double>(measures::head), .several = group && group->children.size() > 1,
                                         .on_docked = [&studio, id = area.id](std::string from, std::string onto, std::string side) { dock(studio, id, from, onto, side); },
                                         .min_width = 0, .grow = 1, .label = words("area.place", omui::Value{}.set("name", title_of(area)))},
                                        {std::move(whole)});
    out.prop("min_height", omui::Source(omui::Value(0.0)));
    return out;
}

}  // namespace mstudio::editors
