// mstudio.editors: the properties editor — a node's properties, each edited the way its type is (editors.cppm; the
// design 2026-12-20 §7, the plan's E2).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import mrender.vector;
import mlibs.quote;

namespace mstudio::editors {
namespace {

// How long ago, in words.
std::string ago(Studio& studio, double at) {
    const auto& clock = studio.workbench().governance().clock;
    const double seconds = clock ? std::max(0.0, clock() - at) : 0;
    if (seconds < 60) return words("people.now");
    return seconds < 3600 ? words("people.minutes", omui::Value{}.set("count", std::floor(seconds / 60))) : words("people.hours", omui::Value{}.set("count", std::floor(seconds / 3600)));
}

// Where a value came from: a dot of who set it last, who, when and what for said as it is pointed at (none: the
// person themself, or nobody since the window opened).
omui::Element origin_of(Studio& studio, const std::vector<Studio::Changed>& changed, const std::string& property, std::string id) {
    constexpr float dot = 6;
    const auto found = std::ranges::find(changed, property, &Studio::Changed::property);
    if (found == changed.end()) return omui::box({.width = dot, .shrink = 0.0f});
    const auto said = [&studio, one = *found] {
        (void)studio.minute.get();
        const std::string when = ago(studio, one.at);
        return one.intent.empty() ? words("people.set", omui::Value{}.set("name", one.name).set("when", when))
                                  : words("people.set_for", omui::Value{}.set("name", one.name).set("when", when).set("intent", one.intent));
    };
    omui::Element mark = omui::painter({.id = std::move(id), .width = dot, .height = dot, .role = omui::Role::image,
                                        .paint = [hue = found->hue](omui::PaintContext& context) {
                                            context.list.fill_round_rect(context.content, mrender::CornerRadii::all(dot / 2), mrender::Paint::solid(omui::agent_ink(context.theme, hue)));
                                        }});
    mark.prop("label", omui::Prop<std::string>(omui::derive(said)).source());
    return omui::row({.align = "center", .shrink = 0.0f}, {std::move(mark), omui::tooltip({.text = omui::derive(said)})});
}

}  // namespace

omui::Element properties(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    return omui::scroll(
        {.id = "properties." + id_of(area_id), .grow = 1, .padding = omui::Edges(2 * measures::gap), .label = words("properties.label")},
        {omui::column({.gap = measures::gap}, {omui::dynamic([&studio, area, area_id, of] {
             const std::string domain = studio.reads(area);
             const std::vector<std::string> selected = studio.chosen(domain);
             std::vector<omui::Element> out;
             const auto say = [&](std::string what, std::string_view why) { out.push_back(told("properties", area_id, why, std::move(what))); };
             // What it shows: the node the area names, else the first the person holds selected.
             const std::string at = !of.empty() ? of : selected.empty() ? std::string() : selected.front();
             if (domain.empty()) {
                 say(words("properties.none"), "none");
                 return out;
             }
             if (at.empty()) {
                 say(words("properties.empty"), "empty");
                 return out;
             }
             // What an agent asks: the node's properties, each with its type, its value and the request that writes it.
             auto parsed = answered(studio, std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::quote::json(domain), mlibs::quote::json(at)), "props");
             if (!parsed) {
                 say(parsed.error(), "error");
                 return out;
             }
             // The node by its own name, and where it is.
             const std::size_t named = at.rfind('/') == std::string::npos ? 0 : at.rfind('/') + 1;
             out.push_back(omui::column({.padding = omui::Edges(0, 0), .gap = 1},
                                        {omui::text({.id = std::format("properties.{}.at", id_of(area_id)), .text = at.substr(named), .style = "label"}),
                                         named > 0 ? quiet_text({}, at.substr(0, named - 1)) : omui::box()}));
             const std::vector<Studio::Changed> changed = studio.changed_by_others(at, domain);
             // What is given whole and by its parts is shown by its parts.
             std::set<std::string, std::less<>> parted;
             for (const auto& property : parsed->root()["properties"].items())
                 if (const std::string_view name = property["name"].text().value_or(""); name.contains('/')) parted.emplace(name.substr(0, name.find('/')));
             for (const auto& property : parsed->root()["properties"].items()) {
                 if (property["type"].text() == "json" && parted.contains(property["name"].text().value_or(""))) continue;
                 const std::string name = property["name"].text().value_or(""), id = std::format("properties.{}.{}", id_of(area_id), id_of(name));
                 const std::string write = property["write"].is_null() ? std::string() : property["write"].dump();
                 omui::FieldOptions field{.id = id,
                                          .type = property["type"].text().value_or("json"),
                                          .value = property["value"] ? property["value"].dump() : std::string("null"),
                                          .fallback = property["fallback"] ? property["fallback"].dump() : std::string(),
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
                                                  (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::quote::json(domain),
                                                                               mlibs::quote::json(at), mlibs::quote::json(name)));
                                              },
                                          // A drag under way holds the property: an agent's write there waits until the hand lets go.
                                          .on_editing = [&studio, domain, at, name](std::string) {
                                              (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})",
                                                                           mlibs::quote::json(domain), mlibs::quote::json(at), mlibs::quote::json(name),
                                                                           meng::agent::Claims::gesture_seconds));
                                          }};
                 for (const auto& word : property["values"].items())
                     if (auto text = word.text()) field.values.push_back(*text);
                 // Its name at the left, its field beside it: a column of names a person runs down. One that code computes
                 // says so, and leads there.
                 const std::string computed = property["computed"].text().value_or("");
                 // Several numbers, or data, under their name, as wide as the panel: beside it there is no room to read them.
                 const bool under = field.type == "vector" || field.type == "rotation" || field.type == "json" || field.type == "list";
                 auto called = omui::text({.text = name, .style = "caption", .color = "text_muted", .max_lines = 1});
                 auto held = omui::box({.min_width = 0, .grow = 1}, {omui::field(std::move(field))});
                 std::vector<omui::Element> named;
                 if (under) named.push_back(omui::column({.min_width = 0, .gap = 4, .align = "stretch", .grow = 1}, {std::move(called), std::move(held)}));
                 else named = {omui::box({.width = mlibs::layout::pct(32), .shrink = 0.0f}, {std::move(called)}), std::move(held)};
                 named.insert(named.begin(), origin_of(studio, changed, name, id + ".by"));
                 named.push_back(computed.empty() ? omui::box()
                                                  : tool(id + ".code", "code", spoken("properties.computed", {{"at", computed}}),
                                                         [&studio, domain, computed] { show_place(studio, domain, computed); }));
                 out.push_back(omui::row({.gap = measures::gap, .align = "center"}, std::move(named)));
             }
             if (out.size() == 1) say(words("properties.no_properties", omui::Value{}.set("at", at)), "no-properties");
             return out;
         })})});
}

}  // namespace mstudio::editors
