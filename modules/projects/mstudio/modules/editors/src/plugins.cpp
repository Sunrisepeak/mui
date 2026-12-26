// mstudio.editors: the plugins (editors.cppm's `plugins`) — what is here and what each may do, turned on, off and read
// again by a press. One that is a program, or that an agent wrote, asks first: what it would run is shown, and only the
// person's yes starts it.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.view;
import mlibs.quote;

namespace mstudio::editors {

namespace {

// The plugin whose enabling waits for a yes, and what was asked of the person.
struct Asking {
    omui::Signal<std::pair<std::string, std::string>> waiting = omui::signal<std::pair<std::string, std::string>>({});
};

}  // namespace

omui::Element plugins(Studio& studio, const Area& area) {
    const std::string base = "plugins." + id_of(area.id);
    const std::shared_ptr<Asking> asking = studio.kept<Asking>(area);
    const std::shared_ptr<omui::Signal<std::pair<std::string, std::string>>> asked(asking, &asking->waiting);
    return omui::scroll({.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("plugins.label")}, {omui::column({.gap = 10}, {omui::dynamic([&studio, base, asked] {
        (void)studio.plugins.get();
        const auto [waiting, question] = asked->get();
        std::vector<omui::Element> out;
        const auto send = [&studio](std::string_view operation, const std::string& name, bool yes = false) {
            return studio.ask(std::format(R"({{"op":"workbench.plugin.{}","name":{}{}}})", operation, mlibs::quote::json(name), yes ? R"(,"answer":"yes")" : ""));
        };
        for (const PluginEntry* entry : studio.workbench().plugins().plugins()) {
            const std::string name = entry->manifest.name, id = std::format("{}.{}", base, id_of(name));
            const bool on = entry->state == PluginState::enabled || entry->state == PluginState::active;
            std::vector<omui::Element> actions;
            // A domain built into the program is the program's: shown, not turned off here.
            if (!entry->builtin) {
                actions.push_back(omui::button({.id = id + (on ? ".disable" : ".enable"), .text = words(on ? "plugins.disable" : "plugins.enable"), .variant = omui::ButtonVariant::ghost,
                                                .on_activated = [&studio, asked, send, name, on] {
                                                    if (on) return void(send("disable", name));
                                                    const Studio::Reply reply = send("enable", name);
                                                    asked->set(reply.done ? std::pair<std::string, std::string>{} : std::pair{name, reply.text});
                                                    studio.refresh();
                                                }}));
                // One with a bar: over the window in place of the program's own, and back.
                if (on && !entry->manifest.bar.empty()) {
                    const bool there = studio.bar_from.get().plugin == name;
                    actions.push_back(omui::button({.id = id + ".bar", .text = words(there ? "plugins.own_bar" : "plugins.use_bar"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio, name, there] {
                                                        (void)studio.ask(std::format(R"({{"op":"workbench.settings.set","name":"window.bar","value":{}}})", mlibs::quote::json(there ? std::string() : name)));
                                                    }}));
                }
                if (on) actions.push_back(omui::button({.id = id + ".reload", .text = words("plugins.reload"), .variant = omui::ButtonVariant::ghost, .on_activated = [send, name] { (void)send("reload", name); }}));
            }
            std::vector<omui::Element> about{omui::row({.gap = 8, .align = "center"}, {omui::text({.text = name, .style = "label", .wrap = false}), omui::spacer(),
                                                                                       omui::text({.id = id + ".state", .text = words(std::format("plugins.{}", state_name(entry->state))), .style = "caption", .color = "text_muted", .wrap = false})})};
            if (!entry->manifest.summary.empty()) about.push_back(omui::text({.text = entry->manifest.summary}));
            std::string effects;
            for (const std::string& effect : entry->manifest.effects) effects += std::format("{}{}", effects.empty() ? "" : ", ", effect);
            about.push_back(omui::text({.text = words("plugins.line", omui::Value{}.set("version", version_text(entry->manifest.version)).set("role", std::string(role_name(entry->manifest.role)))
                                                                          .set("tier", std::string(tier_name(entry->manifest.tier))).set("effects", effects)),
                                        .style = "caption", .color = "text_muted"}));
            // A service's program: how often it ended and why, while that is worth knowing.
            if (entry->service && entry->service->ends > 0)
                about.push_back(omui::text({.id = id + ".ended", .text = words("plugins.ended", omui::Value{}.set("ends", static_cast<double>(entry->service->ends)).set("why", entry->service->last)), .style = "caption"}));
            if (!entry->why.empty()) about.push_back(omui::text({.id = id + ".why", .text = entry->why, .style = "caption"}));
            if (const std::string wrong = entry->manifest.bar.empty() ? std::string() : studio.bar_wrong.get(); !wrong.empty()) about.push_back(omui::text({.id = id + ".bar.why", .text = wrong, .style = "caption", .color = "danger"}));
            if (waiting == name && !on) {
                about.push_back(omui::text({.id = id + ".question", .text = question}));
                about.push_back(omui::row({.gap = 8}, {omui::button({.id = id + ".agree", .text = words("plugins.agree"), .on_activated = [&studio, asked, send, name] {
                                                                         const Studio::Reply reply = send("enable", name, true);
                                                                         asked->set(reply.done ? std::pair<std::string, std::string>{} : std::pair{name, reply.text});
                                                                         studio.refresh();
                                                                     }}),
                                                       omui::button({.id = id + ".decline", .text = words("plugins.decline"), .variant = omui::ButtonVariant::ghost, .on_activated = [asked] { asked->set({}); }})}));
            }
            // What may be done with it, under it: as many lines as the panel's width takes.
            if (!actions.empty()) about.push_back(omui::row({.gap = 4, .align = "center", .wrap = "wrap"}, std::move(actions)));
            out.push_back(omui::column({.id = id, .gap = 2}, std::move(about)));
        }
        if (out.empty()) out.push_back(omui::text({.id = base + ".none", .text = words("plugins.none"), .style = "caption", .color = "text_muted"}));
        return out;
    })})});
}

}  // namespace mstudio::editors
