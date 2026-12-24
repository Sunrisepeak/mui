// mstudio.editors: the table of the generic editors (editors.cppm), each in a file of its own.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.quote;

namespace mstudio::editors {

bool holds(std::string_view node, std::string_view address) {
    return address.starts_with(node) && (address.size() == node.size() || address[node.size()] == '/' || address[node.size()] == '#');
}

Studio::Reply together(Studio& studio, std::span<const std::string> requests, const std::function<bool(std::size_t)>& needed) {
    if (requests.empty()) return {.done = true};
    if (requests.size() == 1) return studio.ask(requests.front());
    if (Studio::Reply begun = studio.ask(R"({"op":"begin"})"); !begun.done) return begun;
    Studio::Reply last;
    for (std::size_t index = 0; index < requests.size(); ++index) {
        if (needed && !needed(index)) continue;
        last = studio.ask(requests[index]);
        if (last.done || last.later) continue;
        (void)studio.ask(R"({"op":"discard"})");
        return last;
    }
    if (Studio::Reply ended = studio.ask(R"({"op":"commit"})"); !ended.done && !ended.later) return ended;
    return last;
}

std::vector<std::pair<std::string, omui::Handler>> points_at(Studio& studio, std::string address, std::string subject) {
    return {{"pointer_enter",
             [&studio, address = std::move(address), subject = std::move(subject)](const omui::Value&) {
                 (void)studio.ask(std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::quote::json(subject.empty() ? studio.domain() : subject), mlibs::quote::json(address)));
             }},
            {"pointer_leave", [&studio](const omui::Value&) { (void)studio.ask(R"({"op":"point"})"); }}};
}

void add_editors(Workbench& workbench) {
    workbench.add_editor({.id = "outline", .opens = {"structure"}, .plugin = {}, .share = 0.22});
    workbench.add_editor({.id = "preview", .opens = {"preview"}, .plugin = {}});
    workbench.add_editor({.id = "properties", .opens = {"properties"}, .plugin = {}, .follows = true, .share = 0.24});
    workbench.add_editor({.id = "curves", .opens = {"curves"}, .plugin = {}, .follows = true, .share = 0.35});
    workbench.add_editor({.id = "keys", .opens = {"keys"}, .plugin = {}, .follows = true, .share = 0.35});
    workbench.add_editor({.id = "viewport", .opens = {"world"}, .plugin = {}});
    workbench.add_editor({.id = "timeline", .opens = {"time"}, .plugin = {}, .share = 0.35});
    workbench.add_editor({.id = "console", .opens = {"log"}, .plugin = {}, .share = 0.3});
    workbench.add_editor({.id = "operations", .opens = {"operations"}, .plugin = {}, .share = 0.3});
    workbench.add_editor({.id = "source", .opens = {"sources"}, .plugin = {}});
    workbench.add_editor({.id = "history", .opens = {"changes"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "commits", .opens = {"commits"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "annotations", .opens = {"annotations"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "participants", .opens = {"participants"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "plugins", .opens = {"plugins"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "activity", .opens = {"facts"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "assets", .opens = {"asset"}, .plugin = {}, .share = 0.24});
    workbench.add_editor({.id = "canvas", .opens = {"canvas"}, .plugin = {}});
}

EditorView view_of(std::string_view editor) {
    if (editor == "outline") return outline;
    if (editor == "canvas") return canvas;
    if (editor == "preview") return preview;
    if (editor == "assets") return assets;
    if (editor == "properties") return properties;
    if (editor == "curves") return curves;
    if (editor == "keys") return keys;
    if (editor == "viewport") return viewport;
    if (editor == "timeline") return timeline;
    if (editor == "console") return console;
    if (editor == "operations") return operations;
    if (editor == "source") return source;
    if (editor == "history") return history;
    if (editor == "commits") return commits;
    if (editor == "annotations") return annotations;
    if (editor == "participants") return participants;
    if (editor == "plugins") return plugins;
    if (editor == "activity") return activity;
    // Any other type is a plugin's: its view document, or why there is none.
    return [](Studio& studio, const Area& area) { return studio.plugin_view(area); };
}

}  // namespace mstudio::editors
