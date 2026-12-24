// mstudio.editors: a document brought into the window (editors.cppm, `Studio::show`; D-447) — the area that previews goes
// to it, and with it every area that showed what it did; what has no picture but lasts, as a record of work does, is
// shown on a timeline.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.quote;

namespace mstudio::editors {
namespace {

using mlibs::quote::json;

// The nearest around a node of which this is so, the node itself first ("" none).
template <class So>
std::string nearest(std::string_view at, const So& so) {
    for (std::string_view around = at; !around.empty();) {
        if (so(around)) return std::string(around);
        const auto last = around.find_last_of("/#");
        around = around.substr(0, last == std::string_view::npos ? 0 : last);
    }
    return {};
}

}  // namespace

Studio::Reply Studio::open_editor(std::string_view editor) {
    // There already: in front, closed; behind another of its group, brought to the front.
    const auto behind = [](this const auto& self, const LayoutNode& node, const Area* area) -> bool {
        for (std::size_t index = 0; index < node.children.size(); ++index)
            if (node.kind == LayoutNode::Kind::tabs ? &node.children[index].area == area && index != node.active : self(node.children[index], area)) return true;
        return false;
    };
    for (const Area* const area : areas_of(workbench().layout())) {
        if (area->editor != editor) continue;
        const bool hidden = std::ranges::any_of(workbench().layout().windows, [&](const Window& window) { return behind(window.root, area); });
        return ask(std::format(R"({{"op":"workbench.area.{}","area":{}}})", hidden ? "show" : "close", json(area->id)));
    }
    // On the canvas alone it floats over it: nothing there gives way.
    if (const std::vector<const Area*> all = areas_of(workbench().layout()); all.size() == 1 && all.front()->editor == "canvas") {
        floating.set(floating.peek() == editor ? std::string() : std::string(editor));
        return {.done = true};
    }
    return ask(std::format(R"({{"op":"workbench.area.open","editor":{},"side":"right"}})", json(editor)));
}

Studio::Reply Studio::show(std::string_view subject, std::string_view at) {
    const std::vector<const Area*> areas = areas_of(workbench().layout());
    const std::string before = front();
    // The area of an editor's: the one in front, else the first.
    const auto area_with = [&](std::string_view editor) {
        const auto is = [&](const Area* area) { return area->editor == editor; };
        const auto one = std::ranges::find_if(areas, [&](const Area* area) { return is(area) && area->id == before; });
        return one != areas.end() ? one : std::ranges::find_if(areas, is);
    };
    // Shown already: the document it is inside of.
    const auto there = [&](auto area) { return area != areas.end() && !(*area)->of.empty() && holds((*area)->of, at) && domain(**area) == subject; };
    std::string_view editor = "preview", side = "right";
    auto shown = area_with(editor);
    if (there(shown)) return {.done = true};
    std::string document = nearest(at, [&](std::string_view around) { return drawing(around, 0, subject) || extent(around, 0, subject); });
    if (document.empty()) {
        editor = "timeline", side = "bottom", shown = area_with(editor);
        if (there(shown)) return {.done = true};
        document = nearest(at, [&](std::string_view around) { return ask(std::format(R"({{"op":"time","subject":{},"at":{}}})", json(subject), json(around))).done; });
    }
    if (document.empty()) return {.done = false, .text = words("window.not_drawn", omui::Value{}.set("at", std::string(at)))};
    const std::string of = std::format(R"("of":{},"subject":{})", json(document), json(subject));
    if (shown == areas.end()) return ask(std::format(R"({{"op":"workbench.area.open","editor":"{}",{},"beside":{},"side":"{}"}})", editor, of, json(before), side));
    const std::string was = (*shown)->of, in = domain(**shown);
    std::vector<std::string> requests;
    for (const Area* area : areas)
        if (area == *shown || (editor == "preview" && !was.empty() && area->of == was && domain(*area) == in))
            requests.push_back(std::format(R"({{"op":"workbench.area.switch","area":{},"editor":{},{}}})", json(area->id), json(area->editor), of));
    return together(*this, requests);
}

}  // namespace mstudio::editors
