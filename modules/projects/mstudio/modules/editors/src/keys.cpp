// mstudio.editors: the dope sheet (`keys`, the plan 2026-12-21's ED2) — the keyed properties of the area's node or of
// every node the person holds selected, a row each, on the document's time (omui.ui.timeline's dope_sheet). A keyed
// property is one the design service types `keys` ([[seconds, value], [seconds, value, ease], …] over its node's own
// time), whatever the domain; a node with a span in its document's `time` shows its keys at the span's start. Keys
// are chosen by a box across rows and nodes, moved together or their times scaled; a gesture is one edit — each row
// it changed written by the request its facet gives, all of them in one transaction, so one entry of the history —
// and the properties are held from agents while the hand is down. The writing is the studio's (`write_keys`), which
// a plugin's view reaches as `studio.keys` (the animation designer's dope sheet and curves).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import omui.ui.timeline;
import mlibs.quote;

namespace mstudio::editors {

namespace {

// A row's id: a word of the node's address and the property's name (`promo/picture/fight` `keys.opacity` → `promo_picture_fight_keys_opacity`).
std::string row_id(std::string_view node, std::string_view property) {
    std::string out;
    for (const char c : std::format("{}_{}", node, property)) out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return out;
}

// Seconds as they are written: to a microsecond, so a time moved on frames over a span's start reads as it was meant.
double tidy(double seconds) { return std::round(seconds * 1e6) / 1e6; }

std::string text_of(const omui::Value* value) { return value && value->type() == omui::Value::Type::text ? std::string(value->as_string()) : std::string(); }
double number_of(const omui::Value* value) { return value && value->is_number() ? value->as_double() : 0.0; }

// A row's keys as the property writes them: [[seconds, value], [seconds, value, ease], …] over the node's own time.
std::string keys_text(const omui::Value* keys, double offset) {
    std::string out = "[";
    if (const omui::Value::List* list = keys ? keys->list() : nullptr)
        for (std::size_t index = 0; index < list->size(); ++index) {
            const omui::Value& key = (*list)[index];
            const omui::Value* value = key.get("value");
            const omui::Value* ease = key.get("ease");
            out += std::format("{}[{},{}", index ? "," : "", tidy(number_of(key.get("at")) - offset), value ? value->json() : std::string("0"));
            if (ease && ease->type() == omui::Value::Type::text) out += "," + mlibs::quote::json(ease->as_string());
            out += "]";
        }
    return out + "]";
}

// The spans' starts and the frame rate of a document's time (none: its nodes start at 0, its rate the sheet's own).
struct Clock {
    std::map<std::string, double, std::less<>> starts;
    double rate = 0, duration = 0;
};

// The keys chosen in a sheet: the sheet is drawn again after each edit, and the choice stays with its area.
struct Chosen {
    omui::Signal<omui::Value> keys = omui::signal<omui::Value>(omui::Value(omui::Value::List{}));
};

}  // namespace

std::expected<std::size_t, std::string> Studio::write_keys(std::string_view subject, const omui::Value& rows, const omui::Value& places) {
    std::map<std::string, const omui::Value*, std::less<>> where;
    if (const omui::Value::List* list = places.list())
        for (const omui::Value& place : *list)
            if (const std::string id = text_of(place.get("id")); !id.empty()) where[id] = &place;
    // Each node's properties once: the requests that write them.
    std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>> writes_of;
    const auto write_of = [&](const std::string& node, std::string_view property) -> std::string {
        auto found = writes_of.find(node);
        if (found == writes_of.end()) {
            std::map<std::string, std::string, std::less<>> made;
            const Reply reply = ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::quote::json(subject), mlibs::quote::json(node)));
            if (auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "props"); reply.done && parsed)
                for (const auto& one : parsed->root()["properties"].items())
                    if (one["write"].is_object()) made[std::string(one["name"].text().value_or(""))] = one["write"].dump();
            found = writes_of.emplace(node, std::move(made)).first;
        }
        const auto write = found->second.find(property);
        return write != found->second.end() ? write->second : std::string();
    };
    std::vector<std::string> requests;
    if (const omui::Value::List* list = rows.list())
        for (const omui::Value& row : *list) {
            const auto place = where.find(text_of(row.get("id")));
            if (place == where.end()) continue;
            const double offset = number_of(place->second->get("offset"));
            const std::string now = keys_text(row.get("keys"), offset);
            if (now == keys_text(place->second->get("keys"), offset)) continue;
            const std::string node = text_of(place->second->get("at")), property = text_of(place->second->get("property"));
            const std::string write = write_of(node, property);
            if (write.empty()) return std::unexpected(std::format("`{}` of `{}` ({}) is not written by a request here", property, node, subject));
            const auto filled = meng::agent::fill(write, {.value = now, .parent = {}, .address = {}, .index = {}});
            if (!filled) return std::unexpected(std::format("`{}`'s write has no place for its value", property));
            requests.push_back(*filled);
        }
    // Together: one transaction, one batch of the book of changes, one undo.
    const bool together = requests.size() > 1;
    std::string failed;
    bool opened = false;
    if (together) {
        const Reply begun = ask(R"({"op":"begin"})");
        opened = begun.done;
        // One already open is its owner's work: nothing is written into it, and it is neither committed nor discarded here.
        if (!opened) {
            failed = begun.text.empty() ? begun.code : begun.text;
            requests.clear();
        }
    }
    for (const std::string& request : requests)
        if (const Reply reply = ask(request); !reply.done && failed.empty()) failed = reply.text.empty() ? reply.code : reply.text;
    if (opened) (void)ask(failed.empty() ? std::string_view(R"({"op":"commit"})") : std::string_view(R"({"op":"discard"})"));
    // The gesture is over: what it held, let go.
    for (const auto& [id, place] : where)
        (void)ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::quote::json(subject), mlibs::quote::json(text_of(place->get("at"))),
                              mlibs::quote::json(text_of(place->get("property")))));
    if (!failed.empty()) {
        say(failed);
        return std::unexpected(failed);
    }
    return requests.size();
}

void Studio::hold_keys(std::string_view subject, const omui::Value& places) {
    if (const omui::Value::List* list = places.list())
        for (const omui::Value& place : *list)
            if (!place.get("locked") || !place.get("locked")->as_bool(false))
                (void)ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})", mlibs::quote::json(subject),
                                      mlibs::quote::json(text_of(place.get("at"))), mlibs::quote::json(text_of(place.get("property"))), meng::agent::Claims::gesture_seconds));
}

omui::Element keys(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    const omui::Signal<omui::Value> chosen = studio.kept<Chosen>(area)->keys;
    return omui::column({.id = "keys." + id_of(area_id), .padding = omui::Edges(8), .gap = 6, .grow = 1}, {omui::dynamic([&studio, area, area_id, of, chosen] {
        const std::string domain = studio.reads(area);
        const std::vector<std::string> selected = studio.chosen(domain);
        std::vector<omui::Element> out;
        const std::string base = "keys." + id_of(area_id);
        const auto say = [&](std::string what, std::string_view why) {
            out.push_back(omui::text({.id = std::format("{}.{}", base, why), .text = std::move(what), .style = "caption", .color = "text_muted"}));
        };
        // What it shows: the node the area names, else every node the person holds selected.
        const std::vector<std::string> nodes = !of.empty() ? std::vector<std::string>{of} : selected;
        if (domain.empty()) {
            say(words("keys.none"), "none");
            return out;
        }
        if (nodes.empty()) {
            say(words("keys.empty"), "empty");
            return out;
        }
        // Each document's time once: where its spans start and its frames.
        std::map<std::string, Clock, std::less<>> clocks;
        const auto clock_of = [&](const std::string& node) -> const Clock& {
            const std::string document = node.substr(0, node.find('/'));
            if (const auto found = clocks.find(document); found != clocks.end()) return found->second;
            Clock made;
            const auto reply = studio.ask(std::format(R"({{"op":"time","subject":{},"at":{},"limit":1000}})", mlibs::quote::json(domain), mlibs::quote::json(document)));
            if (auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "time"); reply.done && parsed) {
                made.rate = parsed->root()["rate"].number().value_or(0);
                made.duration = parsed->root()["duration"].number().value_or(0);
                for (const auto& span : parsed->root()["spans"].items())
                    made.starts[span["address"].text().value_or("")] = span["start"].number().value_or(0);
            }
            return clocks.emplace(document, std::move(made)).first->second;
        };
        // Each keyed property a row, which is also its place: the node (`at`), the property, where the node's time starts.
        omui::Value::List rows;
        std::set<std::string, std::less<>> ids;
        double rate = 0, end = 0;
        for (const std::string& node : nodes) {
            const auto reply = studio.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::quote::json(domain), mlibs::quote::json(node)));
            auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "props");
            if (!reply.done || !parsed) continue;
            const Clock& clock = clock_of(node);
            const auto start = clock.starts.find(node);
            const double offset = start != clock.starts.end() ? start->second : 0;
            rate = rate > 0 ? rate : clock.rate;
            end = std::max(end, clock.duration);
            for (const auto& property : parsed->root()["properties"].items()) {
                if (property["type"].text() != "keys") continue;
                const std::string name = property["name"].text().value_or("");
                std::string id = row_id(node, name);
                while (ids.contains(id)) id += "_";
                ids.insert(id);
                omui::Value::List keys;
                for (const auto& key : property["value"].items()) {
                    const auto parts = key.items();
                    if (parts.size() < 2 || !parts[0].number()) continue;
                    omui::Value one;
                    one.set("at", tidy(offset + *parts[0].number()));
                    one.set("value", omui::parse_json(parts[1].dump()).value_or(omui::Value(0.0)));
                    if (parts.size() > 2 && parts[2].text()) one.set("ease", std::string(*parts[2].text()));
                    end = std::max(end, offset + *parts[0].number());
                    keys.push_back(std::move(one));
                }
                omui::Value row;
                row.set("id", id).set("name", std::format("{} · {}", node, name.starts_with("keys.") ? name.substr(5) : name));
                if (property["write"].is_null()) row.set("locked", true);
                row.set("keys", omui::Value(std::move(keys))).set("at", node).set("property", name).set("offset", offset);
                rows.push_back(std::move(row));
            }
        }
        const std::string what = nodes.size() == 1 ? nodes.front() : words("keys.nodes", omui::Value{}.set("count", static_cast<std::int64_t>(nodes.size())));
        out.push_back(omui::text({.id = base + ".at", .text = what, .style = "label"}));
        if (rows.empty()) {
            say(nodes.size() == 1 ? words("keys.no_keys_of", omui::Value{}.set("at", nodes.front())) : words("keys.no_keys"),
                "no-keys");
            return out;
        }
        // The rows as they were read are the places a gesture writes back to; held once a gesture is under way.
        const auto places = std::make_shared<const omui::Value>(omui::Value(rows));
        auto held = std::make_shared<bool>(false);
        out.push_back(omui::dope_sheet(
            {.id = base + ".sheet",
             .end = std::max(end, 1.0) * 1.05,
             .label = words("keys.label", omui::Value{}.set("what", what)),
             .rate = rate > 0 ? rate : 30.0,
             .rows = omui::Value(std::move(rows)),
             .selected = chosen,
             .start = 0.0,
             .on_changing =
                 [&studio, domain, places, held](std::string, std::string) {
                     if (std::exchange(*held, true)) return;
                     studio.hold_keys(domain, *places);
                 },
             .on_edited =
                 [&studio, domain, places, held](omui::Value rows, std::string) {
                     *held = false;
                     (void)studio.write_keys(domain, rows, *places);
                 },
             .grow = 1}));
        return out;
    })});
}

}  // namespace mstudio::editors
