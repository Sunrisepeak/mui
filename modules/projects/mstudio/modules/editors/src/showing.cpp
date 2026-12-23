// mstudio.editors: a document brought into the window (editors.cppm, `Studio::show`; D-447) — the area that previews goes
// to it, and with it every area that showed what it did.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.quote;

namespace mstudio::editors {
namespace {

using mlibs::quote::json;

// The document around a node: the nearest that its subject draws ("" none does).
std::string drawn_around(Studio& studio, std::string_view subject, std::string_view at) {
    for (std::string_view around = at; !around.empty();) {
        if (studio.drawing(around, 0, subject) || studio.picture(around, 0, 0.125, subject)) return std::string(around);
        const auto last = around.find_last_of("/#");
        around = around.substr(0, last == std::string_view::npos ? 0 : last);
    }
    return {};
}

}  // namespace

Studio::Reply Studio::show(std::string_view subject, std::string_view at) {
    const std::vector<const Area*> areas = areas_of(workbench().layout());
    const auto previews = [](const Area* area) { return area->editor == "preview"; };
    const std::string before = front();
    auto shown = std::ranges::find_if(areas, [&](const Area* area) { return previews(area) && area->id == before; });
    if (shown == areas.end()) shown = std::ranges::find_if(areas, previews);
    // Shown already: the document it is inside of.
    if (shown != areas.end() && !(*shown)->of.empty() && holds((*shown)->of, at) && domain(**shown) == subject) return {.done = true};
    const std::string document = drawn_around(*this, subject, at);
    if (document.empty()) return {.done = false, .text = words("window.not_drawn", omui::Value{}.set("at", std::string(at)))};
    const std::string of = std::format(R"("of":{},"subject":{})", json(document), json(subject));
    if (shown == areas.end()) return ask(std::format(R"({{"op":"workbench.area.open","editor":"preview",{},"beside":{},"side":"right"}})", of, json(before)));
    const std::string was = (*shown)->of, in = domain(**shown);
    std::vector<std::string> requests;
    for (const Area* area : areas)
        if (area == *shown || (!was.empty() && area->of == was && domain(*area) == in))
            requests.push_back(std::format(R"({{"op":"workbench.area.switch","area":{},"editor":{},{}}})", json(area->id), json(area->editor), of));
    return together(*this, requests);
}

}  // namespace mstudio::editors
