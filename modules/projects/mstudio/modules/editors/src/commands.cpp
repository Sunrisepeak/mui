// mstudio.editors: everything that can be done here as commands (editors.cppm; D-443) — every operation of the
// workbench, the domains and the active plugins, and the window's own, found by words in one palette, some with keys. A
// command is the person's request, as pressing what shows it is.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;
import omui.core;
import omui.ui.base;
import omui.ui.palette;

namespace mstudio::editors {
namespace {

// The window's own, beside the catalogs': the person's undo and redo, and what is only of this window.
constexpr std::string_view default_keys = R"json({"$format":"keymap@1","keymap":{"name":"workbench","bindings":[
{"keys":"Mod+K","command":"window.find"},
{"keys":"Mod+Z","command":"window.undo"},
{"keys":"Mod+Shift+Z","command":"window.redo"},
{"keys":"Mod+S","command":"window.save"},
{"keys":"Shift+Space","command":"window.maximize"},
{"keys":"Mod+Shift+O","command":"window.outline"},
{"keys":"Mod+Shift+E","command":"window.source"},
{"keys":"Delete","command":"window.remove"},
{"keys":"Backspace","command":"window.remove"},
{"keys":"Insert","command":"window.insert"},
{"keys":"Alt+Up","command":"window.up"},
{"keys":"Alt+Down","command":"window.down"},
{"keys":"Mod+D","command":"window.duplicate"},
{"keys":"Mod+C","command":"window.copy"},
{"keys":"Mod+V","command":"window.paste"}]}}
)json";

}  // namespace

void make_commands(Studio& studio) {
    auto& set = omui::palette::command_set(studio.command_set());
    set = {};
    // A catalog's operation: the request it is, asked as whoever ran the command.
    const omui::palette::Runner asks = [&studio](const omui::palette::Call& call) -> omui::palette::Outcome {
        omui::Value request = call.args.map() ? call.args : omui::Value(omui::Value::Map{});
        request.set("op", call.operation);
        if (!call.answer.empty()) request.set("answer", call.answer);
        const Studio::Reply reply = call.actor.kind == "person" ? studio.ask(request.json(), true) : studio.ask_as(omui::to_openas(call.actor), request.json());
        auto data = omui::parse_json(reply.data.empty() ? std::string_view("null") : std::string_view(reply.data));
        return {.ok = reply.done, .text = reply.done ? std::string() : reply.text, .data = data ? std::move(*data) : omui::Value{}};
    };
    const auto own = [&](std::string_view name, std::function<Studio::Reply()> run) {
        omui::palette::Command command{.id = std::format("window.{}", name), .source = "window", .operation = std::format("window.{}", name), .title = words(std::format("command.{}", name)),
                                       .keywords = {}, .params = {}, .effect = omui::Effect::reversible, .person = true};  // what they select, their history, their window
        set.add(std::move(command), [run = std::move(run)](const omui::palette::Call&) -> omui::palette::Outcome {
            const Studio::Reply reply = run();
            return {.ok = reply.done, .text = reply.text, .data = {}};
        });
    };
    own("find", [&studio] { return studio.finding.set(true), Studio::Reply{.done = true}; });
    own("undo", [&studio] { return studio.ask(R"({"op":"undo"})"); });
    own("redo", [&studio] { return studio.ask(R"({"op":"redo"})"); });
    own("save", [&studio] { return save(studio); });
    own("show", [&studio] {
        const std::vector<std::string>& chosen = studio.selection.peek();
        return chosen.empty() ? Studio::Reply{.done = false, .text = words("structure.nothing")} : studio.show(studio.domain(), chosen.back());
    });
    own("insert", [&studio] { return restructure(studio, Structure::insert); });
    own("remove", [&studio] { return restructure(studio, Structure::remove); });
    own("up", [&studio] { return restructure(studio, Structure::up); });
    own("down", [&studio] { return restructure(studio, Structure::down); });
    own("duplicate", [&studio] { return restructure(studio, Structure::duplicate); });
    own("copy", [&studio] { return restructure(studio, Structure::copy); });
    own("paste", [&studio] { return restructure(studio, Structure::paste); });
    own("maximize", [&studio] {
        const std::string area = studio.front();
        return area.empty() ? Studio::Reply{.done = false, .text = words("window.no_area")} : studio.ask(std::format(R"({{"op":"workbench.area.maximize","area":{}}})", mlibs::quote::json(area)));
    });
    for (const std::string_view editor : {"outline", "source"}) own(editor, [&studio, editor] { return studio.open_editor(editor); });
    // Escape, where nothing nearer takes it: what floats over the canvas goes, then what is chosen is let go.
    own("put_away", [&studio] {
        if (!studio.floating.peek().empty()) return studio.floating.set(std::string()), Studio::Reply{.done = true};
        if (studio.selection.peek().empty()) return Studio::Reply{.done = true};
        return studio.ask(std::format(R"({{"op":"select","subject":{},"at":[]}})", mlibs::quote::json(studio.designing.peek())));
    });
    for (meng::agent::Subject* subject : studio.held()) set.add_catalog(std::string(subject->name()), subject->operations(), asks);
    // In a designer's own interface, Escape is the way back to the canvas.
    if (studio.in_designer.peek()) {
        own("to_canvas", [&studio] { return studio.ask(R"({"op":"workbench.designer.leave"})"); });
        // And space plays what it was entered at, or stops it, where that has a length (a canvas has its own).
        own("play", [&studio] {
            if (const auto playing = studio.entered.lock()) playing->toggle();
            return Studio::Reply{.done = true};
        });
    }
    // While what was missed plays, Escape is the way back to now (and nothing else's before).
    if (studio.catching_up()) own("back_to_now", [&studio] { return studio.stop_catching_up(), Studio::Reply{.done = true}; });
    if (auto map = omui::palette::Keymap::read(default_keys, "workbench.keymap.xdef.json")) {
        if (studio.catching_up()) map->add("Escape", "window.back_to_now");
        else if (studio.in_designer.peek()) map->add("Escape", "window.to_canvas"), map->add("Space", "window.play");
        else map->add("Escape", "window.put_away");
        omui::palette::keymap(studio.command_set()) = std::move(*map);
    }
}

omui::Element palette_of(Studio& studio) {
    return omui::catalog_palette({.id = "workbench.commands", .keymap = studio.command_set(), .label = words("command.label"), .open = studio.finding, .placeholder = words("command.placeholder"), .set = studio.command_set()});
}

}  // namespace mstudio::editors
