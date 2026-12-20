// mstudio.editors: the properties editor — a node's properties, each edited the way its type is (editors.cppm; the
// design 2026-12-20 §7, the plan's E2).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;

namespace mstudio::editors {

omui::Element properties(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    return omui::scroll(
        {.id = "properties." + id_of(area_id), .grow = 1, .padding = omui::Edges(8), .label = "the properties"},
        {omui::column({.gap = 10}, {omui::dynamic([&studio, area_id, of] {
             (void)studio.state.get();
             const std::vector<std::string>& selected = studio.selection.get();
             std::vector<omui::Element> out;
             const auto say = [&](std::string what, std::string_view why) {
                 out.push_back(omui::text({.id = std::format("properties.{}.{}", id_of(area_id), why), .text = std::move(what), .style = "caption", .color = "text_muted"}));
             };
             // What it shows: the node the area names, else the first the person holds selected.
             const std::string at = !of.empty() ? of : selected.empty() ? std::string() : selected.front();
             const std::string domain = studio.domain();
             if (domain.empty()) {
                 say("Nothing here is designed: properties come from a domain with the facet `properties`.", "none");
                 return out;
             }
             if (at.empty()) {
                 say("Select a node (in the outline, or a pixel of the preview): its properties show here.", "empty");
                 return out;
             }
             // What an agent asks: the node's properties, each with its type, its value and the request that writes it.
             const auto reply = studio.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::json::quote(domain), mlibs::json::quote(at)));
             auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "props");
             if (!reply.done || !parsed) {
                 say(reply.text.empty() ? std::string("The properties could not be read.") : reply.text, "error");
                 return out;
             }
             out.push_back(omui::text({.id = std::format("properties.{}.at", id_of(area_id)), .text = at, .style = "label"}));
             for (const auto& property : parsed->root()["properties"].items()) {
                 const std::string name = property["name"].text().value_or("");
                 const std::string write = property["write"].is_null() ? std::string() : property["write"].dump();
                 omui::FieldOptions field{.id = std::format("properties.{}.{}", id_of(area_id), name),
                                          .type = property["type"].text().value_or("json"),
                                          .value = property["value"] ? property["value"].dump() : std::string("null"),
                                          .values = {},
                                          .unit = property["unit"].text().value_or(""),
                                          .minimum = property["minimum"].number(),
                                          .maximum = property["maximum"].number(),
                                          .label = name,
                                          // A property no request writes is shown, not edited.
                                          .disabled = write.empty(),
                                          // An edit is the request the facet gave, its value filled in: one write path.
                                          .on_changed =
                                              [&studio, write, domain, at, name](std::string value) {
                                                  if (const auto filled = meng::agent::fill(write, {.value = std::move(value), .parent = {}, .address = {}, .index = {}}))
                                                      (void)studio.ask(*filled);
                                                  (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::json::quote(domain),
                                                                               mlibs::json::quote(at), mlibs::json::quote(name)));
                                              },
                                          // A drag under way holds the property: an agent's write there waits until the hand lets go.
                                          .on_editing = [&studio, domain, at, name](std::string) {
                                              (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})",
                                                                           mlibs::json::quote(domain), mlibs::json::quote(at), mlibs::json::quote(name),
                                                                           meng::agent::Claims::gesture_seconds));
                                          }};
                 for (const auto& word : property["values"].items())
                     if (auto text = word.text()) field.values.push_back(*text);
                 out.push_back(omui::column({.gap = 2}, {omui::text({.text = name, .style = "caption", .color = "text_muted"}), omui::field(std::move(field))}));
             }
             if (out.size() == 1) say(std::format("`{}` has no properties.", at), "no-properties");
             return out;
         })})});
}

}  // namespace mstudio::editors
