// mstudio.editors: the timeline, the operations and the source (editors.cppm; the design 2026-12-20 §7, the plan's
// E4 and E5). The timeline is any domain's `time` facet as `tracks` (omui.ui.timeline): its rows, spans and markers,
// the moment the previews of its document show as the playhead, and who else is where. A gesture is carried out by the
// requests the facet gives for each span — claimed while dragged, one transaction and so one undo a gesture — so it
// serves animations, state machines, cuts and records alike. The operations are the domain's catalog, an operation a
// form; the source is the domain's sources as text.
module mstudio.editors;

import std;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import omui.ui.base;
import omui.ui.timeline;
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


// Whether a preview showing `shown` shows the document: it, or the domain whole.
bool shows(std::string_view shown, std::string_view document) { return shown.empty() || shown == document; }

// Whether an area previews the document of a subject.
bool previews(const Studio& studio, const Area& area, std::string_view domain, std::string_view document) {
    return area.editor == "preview" && shows(area.of, document) && studio.domain(area) == domain;
}

// The moment the previews of a document show: the first one's; with none, the one the area `own` was put at.
double moment_of(Studio& studio, std::string_view domain, std::string_view document, std::string_view own) {
    std::optional<double> kept;
    for (const Area* area : areas_of(studio.workbench().layout())) {
        const bool preview = previews(studio, *area, domain, document);
        if ((!preview && area->id != own) || area->state.empty()) continue;
        auto state = mlibs::json::Document::parse(area->state, "state");
        const auto time = state ? state->root()["time"].number() : std::nullopt;
        if (!time) continue;
        if (preview) return *time;
        kept = *time;
    }
    return kept.value_or(0);
}

// What the facet says of one span: where it is, and the requests a hand's change of it sends.
struct Sends {
    std::string row, moves, starts, write, stretches, splits, removes, closes;
    double start = 0, end = 0;
};

// What the editor keeps between frames: the spans as last read and the places its drag holds.
struct Kept {
    std::map<std::string, Sends, std::less<>> spans;
    std::set<std::string, std::less<>> held;
};

// A span's request with the seconds and the row it goes to put in (none: it has no such request).
std::optional<std::string> with(const std::string& request, double value = 0, std::string_view row = {}) {
    if (request.empty()) return std::nullopt;
    auto out = meng::agent::fill(request, {.value = std::format("{}", value), .parent = {}, .address = {}, .index = {}, .row = std::string(row)});
    return out ? std::optional(std::move(*out)) : std::nullopt;
}

std::string text_of(const omui::Value& item, std::string_view key) {
    const omui::Value* found = item.get(key);
    return found && found->type() == omui::Value::Type::text ? std::string(found->as_string()) : std::string();
}

// The icon a row's head shows for its kind of track ("": the component's bar of the kind's colour).
std::string_view icon_of(std::string_view kind) {
    if (kind == "video") return "film";
    if (kind == "audio") return "sound";
    if (kind == "animation") return "animation";
    return {};
}

}  // namespace

// An area's state with `member` set to `json` ("" taken out), its others kept.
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
    const std::string base = "timeline." + id_of(area_id);
    auto kept = std::make_shared<Kept>();
    return omui::scroll(
        {.id = base, .grow = 1, .padding = omui::Edges(measures::gap), .label = words("timeline.label")},
        {omui::column({.gap = measures::gap}, {omui::dynamic([&studio, area, area_id, of, base, kept] {
             const std::string domain = studio.reads(area);
             (void)studio.layout.get();
             (void)studio.presence.get();  // who else is where: marked on their spans and rows
             const std::vector<std::string> selected = studio.chosen(domain);
             std::vector<omui::Element> out;
             const std::string document = document_of(of, selected);
             if (domain.empty()) {
                 out.push_back(say(words("timeline.none"), base + ".none"));
                 return out;
             }
             const auto reply = studio.ask(std::format(R"({{"op":"time","subject":{},"at":{},"limit":2000}})", mlibs::quote::json(domain), mlibs::quote::json(document)));
             auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "time");
             if (!reply.done || !parsed) {
                 out.push_back(say(reply.text.empty() ? words("timeline.error") : reply.text, base + ".error"));
                 return out;
             }
             const auto root = parsed->root();
             const double rate = root["rate"].number().value_or(60);
             double length = root["ends"].boolean().value_or(false) ? root["duration"].number().value_or(0) : 0;
             for (const auto& span : root["spans"].items()) length = std::max(length, span["end"].number().value_or(0));

             omui::Value::List rows, spans, markers, others, chosen;
             std::vector<std::string> row_addresses;
             for (const auto& row : root["rows"].items()) {
                 const std::string address(row["address"].text().value_or(""));
                 row_addresses.push_back(address);
                 const std::string kind(row["kind"].text().value_or(""));
                 rows.push_back(omui::Value{}
                                    .set("id", address)
                                    .set("label", std::string(row["label"].text().value_or("")))
                                    .set("kind", kind)
                                    .set("icon", std::string(icon_of(kind))));
             }
             kept->spans.clear();
             for (const auto& span : root["spans"].items()) {
                 const std::string address(span["address"].text().value_or(""));
                 const auto request = [&](std::string_view name) { return span[name] && !span[name].is_null() ? span[name].dump() : std::string(); };
                 Sends sends{.row = std::string(span["row"].text().value_or("")), .moves = request("moves"), .starts = request("starts"), .write = request("write"),
                             .stretches = request("stretches"), .splits = request("splits"), .removes = request("removes"), .closes = request("closes"),
                             .start = span["start"].number().value_or(0), .end = span["end"].number().value_or(0)};
                 spans.push_back(omui::Value{}
                                     .set("id", address)
                                     .set("row", sends.row)
                                     .set("label", std::string(span["label"].text().value_or("")))
                                     .set("start", sends.start)
                                     .set("end", sends.end)
                                     .set("moves", !sends.moves.empty())
                                     .set("begins", !sends.starts.empty())
                                     .set("ends", !sends.write.empty())
                                     .set("stretches", !sends.stretches.empty())
                                     .set("splits", !sends.splits.empty())
                                     .set("removes", !sends.removes.empty())
                                     .set("closes", !sends.closes.empty())
                                     .set("changes_row", sends.moves.contains("\"$row\"")));
                 if (std::ranges::contains(selected, address)) chosen.emplace_back(address);
                 for (const omui::ParticipantMark& mark : studio.presence_at(address, domain))
                     others.push_back(omui::Value{}.set("who", mark.participant).set("hue", static_cast<double>(mark.hue)).set("span", address).set("holds", mark.kind == omui::MarkKind::claim));
                 kept->spans.emplace(address, std::move(sends));
             }
             for (const auto& marker : root["markers"].items()) {
                 auto item = omui::Value{}.set("at", marker["time"].number().value_or(0)).set("name", std::string(marker["name"].text().value_or("")));
                 if (const auto row = marker["row"].text()) item.set("row", std::string(*row));
                 markers.push_back(std::move(item));
             }
             // A row another points at, has chosen or holds: the stretch their claim names, else all of it.
             const Governance& rule = studio.workbench().governance();
             const std::vector<meng::agent::Claim> claims = rule.claims ? rule.claims->held(rule.clock ? rule.clock() : 0) : std::vector<meng::agent::Claim>{};
             for (const std::string& row : row_addresses)
                 for (const omui::ParticipantMark& mark : studio.presence_at(row, domain)) {
                     if (mark.address != row) continue;
                     std::array<double, 2> stretch{0, length};
                     if (mark.kind == omui::MarkKind::claim)
                         for (const meng::agent::Claim& claim : claims)
                             if (claim.reach.span && claim.part == std::format("{}/{}", domain, row) && meng::agent::participant_of(claim.actor) == mark.participant)
                                 stretch = *claim.reach.span;
                     others.push_back(omui::Value{}
                                          .set("who", mark.participant)
                                          .set("hue", static_cast<double>(mark.hue))
                                          .set("row", row)
                                          .set("from", stretch[0])
                                          .set("to", stretch[1])
                                          .set("holds", mark.kind == omui::MarkKind::claim));
                 }

             // The moment: what the previews of the document show, while one plays the one it is at. The words, the slider and
             // the playhead follow it; the clips are not made again for it.
             const omui::Computed<double> moment = omui::computed([&studio, area_id, document, domain] {
                 (void)studio.states.get();
                 const auto& played = studio.running.get();
                 return played && played->subject == domain && shows(played->document, document) && !played->player.expired() ? played->time : moment_of(studio, domain, document, area_id);
             });
             // Moved, every preview of the document follows, and this area keeps it (each area's state, the request an
             // agent sends).
             const auto seek = [&studio, area_id, document, domain](double time) {
                 for (const Area* each : areas_of(studio.workbench().layout()))
                     if (each->id == area_id || previews(studio, *each, domain, document))
                         (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{}}})", mlibs::quote::json(each->id),
                                                      state_with(each->state, "time", std::format("{}", time))));
             };
             // A gesture made: its requests sent as one edit, what it held let go.
             const auto made = [&studio, domain, kept](const std::vector<std::string>& requests) {
                 if (!requests.empty())
                     if (const Studio::Reply reply = together(studio, requests); !reply.done && !reply.later) studio.say(reply.text.empty() ? reply.code : reply.text);
                 for (const std::string& address : std::exchange(kept->held, {}))
                     (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{}}})", mlibs::quote::json(domain), mlibs::quote::json(address)));
             };
             const auto span_of = [kept](std::string_view id) -> const Sends* {
                 const auto found = kept->spans.find(id);
                 return found == kept->spans.end() ? nullptr : &found->second;
             };
             // One span's beginning or end dragged to a time, by the request `of` names: `lasting`, its new length.
             const auto edge = [made, span_of](std::string Sends::* of, bool lasting) {
                 return [made, span_of, of, lasting](std::string id, double time) {
                     std::vector<std::string> requests;
                     if (const Sends* span = span_of(id))
                         if (auto request = with(span->*of, lasting ? time - span->start : time)) requests.push_back(std::move(*request));
                     made(requests);
                 };
             };
             out.push_back(omui::row(
                 {.gap = measures::gap, .align = "center"},
                 {omui::text({.id = base + ".at", .text = omui::derive([moment] { return std::format("{:.2f} s", moment.get()); }), .style = "caption"}),
                  omui::slider({.id = base + ".moment",
                                .label = words("timeline.moment", omui::Value{}.set("of", document)),
                                .max = std::max(length, 0.001),
                                .min = 0.0,
                                .step = 1.0 / std::max(rate, 1.0),
                                .value = moment,
                                .on_changed = seek,
                                .grow = 1})}));
             const bool none = spans.empty();
             out.push_back(omui::tracks({
                 .id = base + ".tracks",
                 .label = words("timeline.label"),
                 .markers = omui::Value(std::move(markers)),
                 .others = omui::Value(std::move(others)),
                 .rate = rate,
                 .row_height = double{measures::row},
                 .rows = omui::Value(std::move(rows)),
                 .selected = omui::Value(std::move(chosen)),
                 .spans = omui::Value(std::move(spans)),
                 .time = moment,
                 .on_begun = edge(&Sends::starts, false),
                 // A drag under way holds what it drags: an agent's write there waits until the hand lets go.
                 .on_changing =
                     [&studio, domain, kept](std::string item, std::string) {
                         std::vector<std::string> taken{item};
                         if (const std::vector<std::string> chosen = omui::untracked([&] { return studio.chosen(domain); }); std::ranges::contains(chosen, item))
                             for (const std::string& address : chosen)
                                 if (kept->spans.contains(address)) taken.push_back(address);
                         for (const std::string& address : taken)
                             if (kept->held.insert(address).second)
                                 (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"intent":"moving it","seconds":{}}})", mlibs::quote::json(domain),
                                                              mlibs::quote::json(address), meng::agent::Claims::gesture_seconds));
                     },
                 .on_ended = edge(&Sends::write, true),
                 // The pointer over a span is the person's pointer at it (`point`), for the others to see.
                 .on_hovered =
                     [&studio, domain](std::string id) {
                         (void)studio.ask(id.empty() ? std::string(R"({"op":"point"})")
                                                     : std::format(R"({{"op":"point","subject":{},"at":{}}})", mlibs::quote::json(domain), mlibs::quote::json(id)));
                     },
                 .on_moved =
                     [made, span_of](omui::Value items) {
                         std::vector<std::pair<double, std::string>> moves;  // where each was, and its request
                         double toward = 0;
                         if (const omui::Value::List* list = items.list())
                             for (const omui::Value& item : *list) {
                                 const std::string id = text_of(item, "id"), row = text_of(item, "row");
                                 const Sends* span = span_of(id);
                                 const omui::Value* start = item.get("start");
                                 if (!span || !start) continue;
                                 const double to = start->as_double();
                                 if (auto request = with(span->moves, to, row.empty() || row == id ? std::string_view(span->row) : std::string_view(row)))
                                     moves.emplace_back(span->start, std::move(*request));
                                 toward += to - span->start;
                             }
                         // The one in front goes first, so that none meets another not yet moved.
                         std::ranges::sort(moves);
                         if (toward > 0) std::ranges::reverse(moves);
                         std::vector<std::string> requests;
                         for (auto& [start, request] : moves) requests.push_back(std::move(request));
                         made(requests);
                     },
                 .on_removed =
                     [made, span_of](bool close, omui::Value items) {
                         std::vector<std::pair<double, std::string>> taken;
                         if (const omui::Value::List* list = items.list())
                             for (const omui::Value& id : *list)
                                 if (const Sends* span = span_of(id.as_string()))
                                     if (auto request = with(close ? span->closes : span->removes)) taken.emplace_back(span->start, std::move(*request));
                         // The later ones first: a gap closed moves only what comes after it.
                         std::ranges::sort(taken, std::greater<>{});
                         std::vector<std::string> requests;
                         for (auto& [start, request] : taken) requests.push_back(std::move(request));
                         made(requests);
                     },
                 .on_selected =
                     [&studio, domain](omui::Value items) {
                         std::string addresses;
                         if (const omui::Value::List* list = items.list())
                             for (const omui::Value& id : *list) addresses += std::format("{}{}", addresses.empty() ? "" : ",", mlibs::quote::json(id.as_string()));
                         (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", mlibs::quote::json(domain), addresses));
                     },
                 .on_sought = seek,
                 .on_split =
                     [made, span_of](omui::Value items, double time) {
                         std::vector<std::string> requests;
                         if (const omui::Value::List* list = items.list())
                             for (const omui::Value& id : *list)
                                 if (const Sends* span = span_of(id.as_string()))
                                     if (auto request = with(span->splits, time)) requests.push_back(std::move(*request));
                         made(requests);
                     },
                 .on_stretched = edge(&Sends::stretches, true),
             }));
             if (none) out.push_back(say(words("timeline.empty", omui::Value{}.set("of", document)), base + ".empty"));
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
namespace {

// The line of a source an area's state asks for (0 none).
std::int64_t line_in(std::string_view state) {
    const auto read = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : state, "state");
    return read ? read->root()["line"].integer().value_or(0) : 0;
}

}  // namespace

void show_place(Studio& studio, std::string_view subject, std::string_view place) {
    const std::size_t colon = place.rfind(':');
    const std::string file(place.substr(0, colon)), line(colon == std::string_view::npos ? std::string_view("0") : place.substr(colon + 1));
    const std::string what = std::format(R"("editor":"source","of":{},"subject":{})", mlibs::quote::json(file), mlibs::quote::json(subject));
    std::string id;
    for (const Area* each : areas_of(studio.workbench().layout()))
        if (id.empty() && each->editor == "source") id = each->id;
    const Studio::Reply reply = id.empty() ? studio.ask(std::format(R"({{"op":"workbench.area.open",{},"side":"bottom"}})", what))
                                           : studio.ask(std::format(R"({{"op":"workbench.area.switch","area":{},{}}})", mlibs::quote::json(id), what));
    if (!reply.done) return;
    if (id.empty())
        if (const auto opened = mlibs::json::Document::parse(reply.data, "opened")) id = opened->root()["area"].text().value_or("");
    (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{{"line":{}}}}})", mlibs::quote::json(id), line));
    (void)studio.ask(std::format(R"({{"op":"workbench.area.show","area":{}}})", mlibs::quote::json(id)));
}

omui::Element source(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    const std::string base = "source." + id_of(area_id);
    // What was last shown, to tell where it is another now; the lines marked. `line`: the one the area was asked for.
    struct Shown {
        std::string name, text, selected;
        std::uint64_t seen = 0, marking = 0;
        std::int64_t from = 0, to = 0, hue = -1, line = 0;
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
        } else if (const std::int64_t asked = line_in(area.state); asked > 0 && (shown->line != asked || shown->name != name)) {
            mark(static_cast<std::size_t>(asked), static_cast<std::size_t>(asked), -1);
            shown->line = asked;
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
