// mstudio.editors: the dope sheet (`keys`, the plan 2026-12-21's ED2) — the keyed properties of the area's node or of
// every node the person holds selected, a row each, on the document's time (omui.ui.timeline's dope_sheet). A keyed
// property is one the design service types `keys` ([[seconds, value], [seconds, value, ease], …] over its node's own
// time), whatever the domain; a node with a span in its document's `time` shows its keys at the span's start. Keys
// are chosen by a box across rows and nodes, moved together or their times scaled; a gesture is one edit — each row
// it changed written by the request its facet gives, all of them in one transaction, so one entry of the history —
// and the properties are held from agents while the hand is down.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import omui.ui.timeline;

namespace mstudio::editors {

namespace {

// A row shown: the node and property it is, the request that writes the property, where the node's time starts on the
// document's, and its keys as they were read (what an edit is compared with).
struct Keyed {
    std::string node, property, write;
    double      offset = 0;
    std::string read;
};

// A row's id: a word of the node's address and the property's name (`promo/0/1` `keys.opacity` → `promo_0_1_keys_opacity`).
std::string row_id(std::string_view node, std::string_view property) {
    std::string out;
    for (const char c : std::format("{}_{}", node, property)) out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return out;
}

// Seconds as they are written: to a microsecond, so a time moved on frames over a span's start reads as it was meant.
double tidy(double seconds) { return std::round(seconds * 1e6) / 1e6; }

// A row's keys as the property writes them: [[seconds, value], [seconds, value, ease], …] over the node's own time.
std::string keys_text(const omui::Value& keys, double offset) {
    std::string out = "[";
    if (const omui::Value::List* list = keys.list())
        for (std::size_t index = 0; index < list->size(); ++index) {
            const omui::Value& key = (*list)[index];
            const omui::Value* value = key.get("value");
            const omui::Value* ease = key.get("ease");
            out += std::format("{}[{},{}", index ? "," : "", tidy(key.get("at")->as_double() - offset), value ? value->json() : std::string("0"));
            if (ease && ease->type() == omui::Value::Type::text) out += "," + mlibs::json::quote(ease->as_string());
            out += "]";
        }
    return out + "]";
}

// The spans' starts and the frame rate of a document's time (none: its nodes start at 0, its rate the sheet's own).
struct Clock {
    std::map<std::string, double, std::less<>> starts;
    double rate = 0, duration = 0;
};

}  // namespace

omui::Element keys(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of;
    // The keys chosen, kept while the area is: the sheet is drawn again after each edit, the choice stays with it.
    auto chosen = omui::signal<omui::Value>(omui::Value(omui::Value::List{}));
    return omui::column({.id = "keys." + id_of(area_id), .padding = omui::Edges(8), .gap = 6, .grow = 1}, {omui::dynamic([&studio, area_id, of, chosen] {
        (void)studio.state.get();
        const std::vector<std::string>& selected = studio.selection.get();
        std::vector<omui::Element> out;
        const std::string base = "keys." + id_of(area_id);
        const auto say = [&](std::string what, std::string_view why) {
            out.push_back(omui::text({.id = std::format("{}.{}", base, why), .text = std::move(what), .style = "caption", .color = "text_muted"}));
        };
        // What it shows: the node the area names, else every node the person holds selected.
        const std::vector<std::string> nodes = !of.empty() ? std::vector<std::string>{of} : selected;
        const std::string domain = studio.domain();
        if (domain.empty()) {
            say("Nothing here is designed: keys come from a domain with the facet `properties`.", "none");
            return out;
        }
        if (nodes.empty()) {
            say("Select nodes (in the outline, the timeline or the preview): their keyed properties show here, a row each.", "empty");
            return out;
        }
        // Each document's time once: where its spans start and its frames.
        std::map<std::string, Clock, std::less<>> clocks;
        const auto clock_of = [&](const std::string& node) -> const Clock& {
            const std::string document = node.substr(0, node.find('/'));
            if (const auto found = clocks.find(document); found != clocks.end()) return found->second;
            Clock made;
            const auto reply = studio.ask(std::format(R"({{"op":"time","subject":{},"at":{},"limit":1000}})", mlibs::json::quote(domain), mlibs::json::quote(document)));
            if (auto parsed = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "time"); reply.done && parsed) {
                made.rate = parsed->root()["rate"].number().value_or(0);
                made.duration = parsed->root()["duration"].number().value_or(0);
                for (const auto& span : parsed->root()["spans"].items())
                    made.starts[span["address"].text().value_or("")] = span["start"].number().value_or(0);
            }
            return clocks.emplace(document, std::move(made)).first->second;
        };
        auto shown = std::make_shared<std::map<std::string, Keyed, std::less<>>>();
        omui::Value::List rows;
        double rate = 0, end = 0;
        for (const std::string& node : nodes) {
            const auto reply = studio.ask(std::format(R"({{"op":"props","subject":{},"at":{}}})", mlibs::json::quote(domain), mlibs::json::quote(node)));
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
                while (shown->contains(id)) id += "_";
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
                row.set("keys", omui::Value(std::move(keys)));
                (*shown)[id] = Keyed{.node = node, .property = name, .write = property["write"].is_null() ? std::string() : property["write"].dump(), .offset = offset, .read = {}};
                (*shown)[id].read = keys_text(*row.get("keys"), offset);
                rows.push_back(std::move(row));
            }
        }
        out.push_back(omui::text({.id = base + ".at", .text = nodes.size() == 1 ? nodes.front() : std::format("{} nodes", nodes.size()), .style = "label"}));
        if (rows.empty()) {
            say(nodes.size() == 1 ? std::format("`{}` has no keyed property: a clip's keyed properties show here.", nodes.front())
                                  : std::string("None of the selected nodes has a keyed property."),
                "no-keys");
            return out;
        }
        // The properties held while a gesture is under way, so an agent's write there waits until the hand lets go.
        auto held = std::make_shared<bool>(false);
        const auto release = [&studio, domain, shown, held] {
            if (!*held) return;
            *held = false;
            for (const auto& [id, keyed] : *shown)
                (void)studio.ask(std::format(R"({{"op":"release","subject":{},"at":{},"property":{}}})", mlibs::json::quote(domain), mlibs::json::quote(keyed.node),
                                             mlibs::json::quote(keyed.property)));
        };
        out.push_back(omui::dope_sheet(
            {.id = base + ".sheet",
             .end = std::max(end, 1.0) * 1.05,
             .label = std::format("the keys of {}", nodes.size() == 1 ? nodes.front() : std::format("{} nodes", nodes.size())),
             .rate = rate > 0 ? rate : 30.0,
             .rows = omui::Value(std::move(rows)),
             .selected = chosen,
             .start = 0.0,
             .on_changing =
                 [&studio, domain, shown, held](std::string, std::string) {
                     if (*held) return;
                     *held = true;
                     for (const auto& [id, keyed] : *shown)
                         if (!keyed.write.empty())
                             (void)studio.ask(std::format(R"({{"op":"claim","subject":{},"at":{},"property":{},"intent":"editing","seconds":{}}})", mlibs::json::quote(domain),
                                                          mlibs::json::quote(keyed.node), mlibs::json::quote(keyed.property), meng::agent::Claims::gesture_seconds));
                 },
             // An edit made: each row it changed written by its property's request, in one transaction, then the holds let go.
             .on_edited =
                 [&studio, shown, release](omui::Value rows, std::string) {
                     std::vector<std::string> writes;
                     if (const omui::Value::List* list = rows.list())
                         for (const omui::Value& row : *list) {
                             const auto found = shown->find(row.get("id")->as_string());
                             if (found == shown->end() || found->second.write.empty()) continue;
                             const std::string now = keys_text(*row.get("keys"), found->second.offset);
                             if (now == found->second.read) continue;
                             if (const auto filled = meng::agent::fill(found->second.write, {.value = now, .parent = {}, .address = {}, .index = {}})) writes.push_back(*filled);
                         }
                     const bool together = writes.size() > 1;
                     if (together) (void)studio.ask(R"({"op":"begin"})");
                     bool done = true;
                     for (const std::string& write : writes) done = studio.ask(write).done && done;
                     if (together) (void)studio.ask(done ? std::string_view(R"({"op":"commit"})") : std::string_view(R"({"op":"discard"})"));
                     release();
                 },
             .grow = 1}));
        return out;
    })});
}

}  // namespace mstudio::editors
