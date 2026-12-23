// mstudio.editors: the timeline, the operations and the source (editors.cppm; the design 2026-12-20 §7, the plan's
// E4 and E5). The timeline is any domain's `time` facet: its spans as bars on one scale, its markers, and the moment
// the previews of its document show — moved, it moves them. The operations are the domain's catalog, an operation a
// form; the source is the domain's sources as text.
module mstudio.editors;

import std;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

omui::Element say(std::string what, std::string id) {
    return omui::text({.id = std::move(id), .text = std::move(what), .style = "caption", .color = "text_muted"});
}

// What an area shows when it names nothing: the document of the person's first selected node (its address's head),
// else the domain whole ("").
std::string document_of(const std::string& of, const std::vector<std::string>& selected) {
    if (!of.empty() || selected.empty()) return of;
    return selected.front().substr(0, selected.front().find('/'));
}


// The moment the previews of a document show: the first one's.
double moment_of(const Layout& layout, std::string_view document) {
    for (const Area* area : areas_of(layout))
        if (area->editor == "preview" && area->of == document && !area->state.empty())
            if (auto state = mlibs::json::Document::parse(area->state, "state")) return state->root()["time"].number().value_or(0);
    return 0;
}

float share(double part, double whole) { return whole > 0 ? static_cast<float>(std::clamp(part / whole, 0.0, 1.0) * 100.0) : 0.0f; }

}  // namespace

// An area's state with its `time` set (the other members kept).
std::string state_with(std::string_view state, std::string_view member, std::string_view json) {
    std::string out;
    if (auto parsed = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : state, "state"); parsed && parsed->root().is_object())
        for (const auto& [key, value] : parsed->root().members())
            if (key != member) out += std::format("{}{}:{}", out.empty() ? "" : ",", mlibs::quote::json(key), value.dump());
    if (!json.empty()) out += std::format("{}{}:{}", out.empty() ? "" : ",", mlibs::quote::json(member), json);
    return std::format("{{{}}}", out);
}

omui::Element timeline(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    return omui::scroll(
        {.id = "timeline." + id_of(area_id), .grow = 1, .padding = omui::Edges(8), .label = words("timeline.label")},
        {omui::column({.gap = 4}, {omui::dynamic([&studio, area, area_id, of] {
             const std::string domain = studio.reads(area);
             (void)studio.layout.get();
             (void)studio.presence.get();  // who else is where: marked on their rows
             const std::vector<std::string> selected = studio.chosen(domain);
             std::vector<omui::Element> out;
             const std::string document = document_of(of, selected);
             const std::string base = "timeline." + id_of(area_id);
             if (domain.empty()) {
                 out.push_back(say(words("timeline.none"), base + ".none"));
                 return out;
             }
             const auto reply = studio.ask(std::format(R"({{"op":"time","subject":{},"at":{},"limit":200}})", mlibs::quote::json(domain), mlibs::quote::json(document)));
             auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "time");
             if (!reply.done || !parsed) {
                 out.push_back(say(reply.text.empty() ? words("timeline.error") : reply.text, base + ".error"));
                 return out;
             }
             const auto root = parsed->root();
             double length = root["ends"].boolean().value_or(false) ? root["duration"].number().value_or(0) : 0;
             for (const auto& span : root["spans"].items()) length = std::max(length, span["end"].number().value_or(0));
             // The moment, its own region over the areas' states: moved, it is drawn again alone.
             out.push_back(omui::dynamic([&studio, document, length, base] {
                 (void)studio.states.get();
                 const double moment = moment_of(studio.workbench().layout(), document);
                 // The moment: moved, every preview of the document follows (each its area's state, the request an agent sends).
                 return std::vector<omui::Element>{omui::row(
                     {.gap = 8, .align = "center"},
                     {omui::text({.id = base + ".at", .text = std::format("{:.2f} s", moment), .style = "label"}),
                      omui::slider({.id = base + ".moment",
                                    .label = words("timeline.moment", omui::Value{}.set("of", document)),
                                    .max = std::max(length, 0.001),
                                    .min = 0.0,
                                    .step = 1.0 / 60.0,
                                    .value = moment,
                                    .on_changed =
                                        [&studio, document](double time) {
                                            for (const Area* each : areas_of(studio.workbench().layout()))
                                                if (each->editor == "preview" && each->of == document)
                                                    (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{}}})", mlibs::quote::json(each->id),
                                                                                 state_with(each->state, "time", std::format("{}", time))));
                                        },
                                    .grow = 1})})};
             }));
             // Each span a bar on the same scale: pressing one selects what it times.
             for (const auto& span : root["spans"].items()) {
                 const std::string address = span["address"].text().value_or("");
                 const double start = span["start"].number().value_or(0), end = span["end"].number().value_or(start);
                 const bool held = std::ranges::contains(selected, address);
                 out.push_back(omui::row(
                     {.gap = 8, .align = "center", .on = points_at(studio, address, domain)},
                     {omui::text({.text = span["label"].text().value_or(address), .style = "caption", .max_lines = 1, .width = 140}),
                      omui::row({.grow = 1, .background = "surface_variant", .radius = 3},
                                {omui::box({.width = mlibs::layout::Length::percent(share(start, length))}),
                                 omui::button({.id = std::format("{}.{}", base, id_of(address)),
                                               .text = std::format("{:.2f}–{:.2f}", start, end),
                                               .variant = held ? omui::ButtonVariant::primary : omui::ButtonVariant::secondary,
                                               .on_activated =
                                                   [&studio, domain, address] {
                                                       (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(domain), mlibs::quote::json(address)));
                                                   },
                                               .width = mlibs::layout::Length::percent(std::max(share(end - start, length), 2.0f)),
                                               .label = words("timeline.span", omui::Value{}.set("address", address).set("start", std::format("{}", start)).set("end", std::format("{}", end)))})}),
                      omui::presence_marks(studio.presence_at(address, domain), std::format("{}.{}.marks", base, id_of(address)))}));
             }
             if (root["spans"].size() == 0) out.push_back(say(words("timeline.empty", omui::Value{}.set("of", document)), base + ".empty"));
             return out;
         })})});
}

omui::Element operations(Studio& studio, const Area& area) {
    const std::string area_id = area.id;
    const std::string base = "operations." + id_of(area_id);
    // Each operation's parameters as given so far, and its last answer: kept while the area is.
    auto given = std::make_shared<std::map<std::string, std::string>>();
    auto answered = std::make_shared<std::map<std::string, std::string>>();
    auto shown = omui::signal<std::int64_t>(0);
    return omui::scroll(
        {.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("operations.label")},
        {omui::column({.gap = 12}, {omui::dynamic([&studio, base, given, answered, shown] {
             (void)shown.get();
             std::vector<omui::Element> out;
             for (meng::agent::Subject* subject : studio.subjects()) {
                 if (subject == &studio.workbench()) continue;  // the workbench's own: its window's gestures
                 for (const auto& entry : subject->operations()) {
                     const std::string name(entry.operation.name);
                     const std::string id = std::format("{}.{}", base, id_of(name));
                     std::vector<omui::Element> form{omui::text({.text = name, .style = "label"}),
                                                     omui::text({.text = std::string(entry.summary), .style = "caption", .color = "text_muted"})};
                     for (const auto& parameter : entry.parameters) {
                         const std::string key = std::format("{}.{}", name, parameter.name);
                         const std::string type(parameter.type);
                         std::vector<std::string> words;
                         for (const auto word : std::views::split(std::string_view(parameter.values), ' '))
                             if (!word.empty()) words.emplace_back(std::string_view(word));
                         const std::string field_type = !words.empty()             ? "choice"
                                                        : type == "number"          ? "number"
                                                        : type == "integer"         ? "integer"
                                                        : type == "bool"            ? "boolean"
                                                        : type == "json"            ? "json"
                                                        : type == "seconds"         ? "duration"
                                                                                    : "text";
                         const auto kept = given->find(key);
                         form.push_back(omui::row({.gap = 6, .align = "center"},
                                                  {omui::text({.text = std::format("{}{}", parameter.name, parameter.optional ? "" : " *"), .style = "caption", .width = 120}),
                                                   omui::field({.id = std::format("{}.{}", id, parameter.name),
                                                                .type = field_type,
                                                                .value = kept != given->end() ? kept->second : std::string("null"),
                                                                .values = words,
                                                                .label = mstudio::editors::words("operations.parameter", omui::Value{}.set("parameter", std::string(parameter.name)).set("operation", name)),
                                                                .on_changed = [given, key](std::string value) { (*given)[key] = std::move(value); }})}));
                     }
                     // Run: the request as an agent would send it, decided and recorded on the person's session.
                     form.push_back(omui::row(
                         {.gap = 8, .align = "center"},
                         {omui::button({.id = id + ".run",
                                        .text = words("operations.run"),
                                        .variant = omui::ButtonVariant::secondary,
                                        .on_activated =
                                            [&studio, name, given, answered, shown, &entry] {
                                                std::string request = std::format(R"({{"op":{})", mlibs::quote::json(name));
                                                for (const auto& parameter : entry.parameters)
                                                    if (const auto value = given->find(std::format("{}.{}", name, parameter.name)); value != given->end() && value->second != "null")
                                                        request += std::format(",{}:{}", mlibs::quote::json(parameter.name), value->second);
                                                const auto reply = studio.ask(request + "}");
                                                (*answered)[name] = reply.done ? (reply.data.empty() ? std::string("done") : reply.data) : std::format("{}: {}", reply.code, reply.text);
                                                shown.set(shown.peek() + 1);
                                            }}),
                          omui::text({.id = id + ".answer",
                                      .text = answered->contains(name) ? answered->at(name) : std::string(),
                                      .style = "code",
                                      .max_lines = 3,
                                      .grow = 1})}));
                     out.push_back(omui::column({.id = id, .padding = omui::Edges(8), .gap = 4, .background = "surface_variant", .radius = 6}, std::move(form)));
                 }
             }
             if (out.empty()) out.push_back(say(words("operations.none"), base + ".none"));
             return out;
         })})});
}

// The designed domain's sources, one at a time: the one the area names, else the one the selected node is written in,
// else the first. Changed — by anyone — the lines that are others are marked in that one's colour and scrolled to, for a
// moment; so is the line a node is written on when the person selects it.
omui::Element source(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    const std::string base = "source." + id_of(area_id);
    // What was last shown, to tell where it is another now; the lines marked.
    struct Shown {
        std::string name, text, selected;
        std::uint64_t seen = 0, marking = 0;
        std::int64_t from = 0, to = 0, hue = -1;
    };
    auto shown = std::make_shared<Shown>();
    auto unmarked = omui::signal<std::uint64_t>(0);
    return omui::scroll({.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("source.label")}, {omui::column({.gap = 6}, {omui::dynamic([&studio, area, of, base, shown, unmarked] {
        const std::string domain = studio.reads(area);
        (void)unmarked.get();
        const std::vector<std::string> selection = studio.chosen(domain);
        std::vector<omui::Element> out;
        const auto texts = studio.sources(domain);
        if (texts.empty()) {
            out.push_back(say(words("source.none"), base + ".none"));
            return out;
        }
        const std::string selected = selection.empty() ? std::string() : selection.front();
        const std::optional<meng::agent::SourcePlace> place = selected.empty() ? std::nullopt : studio.place_of(selected, domain);
        // Which: `of` is a source's name, or a document whose source it is.
        auto chosen = texts.end();
        for (auto each = texts.begin(); each != texts.end(); ++each)
            if (!of.empty() && (each->first == of || each->first.starts_with(of + "."))) chosen = each;
        if (chosen == texts.end() && place) chosen = texts.find(place->path);
        if (chosen == texts.end()) chosen = texts.begin();
        const std::string& name = chosen->first;
        const auto mark = [&](std::size_t from, std::size_t to, std::int64_t hue) {
            shown->from = static_cast<std::int64_t>(from), shown->to = static_cast<std::int64_t>(to), shown->hue = hue;
            studio.after(4.0, [shown, unmarked, mine = ++shown->marking] {
                if (shown->marking != mine) return;
                shown->from = shown->to = 0;
                unmarked.set(unmarked.peek() + 1);
            });
        };
        if (shown->name == name && shown->text != chosen->second) {
            const meng::agent::LineChange change = meng::agent::changed_lines(shown->text, chosen->second);
            mark(change.line, change.line + static_cast<std::size_t>(std::ranges::count(change.after, '\n')), studio.hue_since(shown->seen));
        } else if (place && place->path == name && (shown->selected != selected || shown->name != name)) {
            mark(place->line, place->line, -1);
        }
        shown->name = name, shown->text = chosen->second, shown->selected = selected, shown->seen = studio.changes_seen();
        const auto language = name.ends_with(".ts") ? omui::CodeEditorLanguage::typescript : name.ends_with(".json") ? omui::CodeEditorLanguage::json : omui::CodeEditorLanguage::plain;
        out.push_back(omui::text({.id = base + ".name", .text = name, .style = "label"}));
        // Read only: a source changes by the domain's operations (the source of truth's own history keeps them).
        out.push_back(omui::code_editor({.id = base + ".text", .label = words("source.named", omui::Value{}.set("name", name)), .language = language, .mark_from = shown->from, .mark_hue = shown->hue, .mark_to = shown->to, .readonly = true, .text = chosen->second}));
        return out;
    })})});
}

}  // namespace mstudio::editors
