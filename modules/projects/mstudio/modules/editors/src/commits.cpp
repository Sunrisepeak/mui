// mstudio.editors: the commits (`commits`, the plan 2026-12-21's ED5 (1)) — a domain's history of commits browsed:
// its branches, the log of the branch shown, and a commit's changes against its first parent, by source and line. A
// person sees a commit's state, branches there, switches branch and commits what runs. The history is meng.agent's
// (HistoryOperations) under the domain's own names: a catalog with `<p>.history` and `<p>.history.diff` keeps one
// (`design.history`, `plugin.history`, `lab.history`). Each gesture is the request an agent sends, sent as the
// person; the branch and the commit shown are the area's state (`workbench.area.state`).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

omui::Element said(std::string what, std::string id, std::string_view colour = "text_muted") {
    return omui::text({.id = std::move(id), .text = std::move(what), .style = "caption", .color = std::string(colour)});
}

// The operation that lists a subject's history of commits: `<p>.history`, where its catalog also has
// `<p>.history.diff`. Empty: it keeps none.
std::string history_verb(const meng::agent::Subject& subject) {
    const auto entries = subject.operations();
    const auto has = [&](std::string_view name) { return std::ranges::any_of(entries, [&](const auto& entry) { return entry.operation.name == name; }); };
    for (const auto& entry : entries)
        if (entry.operation.name.ends_with(".history") && has(std::format("{}.diff", entry.operation.name))) return std::string(entry.operation.name);
    return {};
}

// The subject an area browses and its history's verb: the one it names (`of`), else the first that keeps one.
std::pair<std::string, std::string> browsed(Studio& studio, std::string_view of) {
    for (const meng::agent::Subject* subject : studio.held()) {
        if (!of.empty() && subject->name() != of) continue;
        if (std::string verb = history_verb(*subject); !verb.empty()) return {std::string(subject->name()), std::move(verb)};
    }
    return {};
}

// An area's state member, and the state with one member set (the others kept).
std::string member_of(std::string_view state, std::string_view key) {
    auto parsed = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : state, "state");
    return parsed ? parsed->root()[key].text().value_or("") : std::string();
}
std::string with_member(std::string_view state, std::string_view key, std::string_view value) {
    std::string out = "{";
    if (auto parsed = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : state, "state"); parsed && parsed->root().is_object())
        for (const auto& [name, kept] : parsed->root().members())
            if (name != key) out += std::format("{}:{},", mlibs::quote::json(name), kept.dump());
    return out + std::format("{}:{}}}", mlibs::quote::json(key), mlibs::quote::json(value));
}

std::string state_of(Studio& studio, std::string_view area_id) {
    for (const Area* each : areas_of(studio.workbench().layout()))
        if (each->id == area_id) return each->state;
    return {};
}

std::optional<mlibs::json::Document> data_of(const Studio::Reply& reply) {
    if (!reply.done || reply.data.empty()) return std::nullopt;
    auto parsed = mlibs::json::Document::parse(reply.data, "answer");
    return parsed ? std::optional<mlibs::json::Document>(std::move(*parsed)) : std::nullopt;
}

std::string short_id(std::string_view id) { return std::string(id.substr(0, 8)); }

}  // namespace

namespace {

// What a commits area keeps while it is open: what the last gesture answered when it was refused (a switch with changes
// not committed) and its ways out (a merge both changed: theirs taken at a place, or ours kept), and what is being typed.
struct Gestured {
    omui::Signal<std::string> refused = omui::signal<std::string>(std::string()), ways = omui::signal<std::string>(std::string()),
                              name = omui::signal<std::string>(std::string()), message = omui::signal<std::string>(std::string());
};

}  // namespace

omui::Element commits(Studio& studio, const Area& area) {
    const std::string area_id = area.id, of = area.of, base = "commits." + id_of(area.id);
    const std::shared_ptr<Gestured> gestured = studio.kept<Gestured>(area);
    const omui::Signal<std::string> refused = gestured->refused, ways = gestured->ways, name = gestured->name, message = gestured->message;
    // The area's state with a member set: the request an agent sends to show the same.
    const auto show = [&studio, area_id](std::string_view key, std::string_view value) {
        (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{}}})", mlibs::quote::json(area_id),
                                     with_member(state_of(studio, area_id), key, value)));
    };
    // Each gesture here counted: a commit or a branch changes the history, not the domain's state, which the view
    // follows besides (another's commit shows with the next change of the domain's state or the next gesture here).
    auto acted = omui::signal<std::int64_t>(0);
    // A gesture's request; a refusal said under the toolbar.
    const auto act = [&studio, refused, ways, acted](const std::string& request) {
        const auto reply = studio.ask(request);
        refused.set(reply.done || reply.later ? std::string() : std::format("{}: {}", reply.code, reply.text));
        ways.set(reply.code == "conflict" ? reply.next : std::string());
        acted.set(acted.peek() + 1);
        studio.refresh();
        return reply.done;
    };
    return omui::scroll(
        {.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("commits.label")},
        {omui::column({.gap = 8}, {omui::dynamic([&studio, area_id, of, base, refused, ways, acted, name, message, show, act] {
             (void)studio.answered.get();
             (void)acted.get();
             (void)studio.domains.get();
             (void)studio.states.get();
             (void)refused.get();
             std::vector<omui::Element> out;
             const auto [subject, verb] = browsed(studio, of);
             if (verb.empty()) {
                 out.push_back(said(words("commits.none"), base + ".none"));
                 return out;
             }
             const std::string state = state_of(studio, area_id);
             const std::string chosen = member_of(state, "branch");
             const auto listed = data_of(studio.look(std::format(R"({{"op":{},"limit":60{}}})", mlibs::quote::json(verb),
                                                                  chosen.empty() ? std::string() : std::format(R"(,"branch":{})", mlibs::quote::json(chosen)))));
             if (!listed) {
                 out.push_back(said(words("commits.error"), base + ".error", "danger"));
                 return out;
             }
             const auto root = listed->root();
             const std::string head = root["head"].text().value_or("");
             const std::string shown_branch = chosen.empty() ? head : chosen;
             // The branches: one pressed is shown (the area's state); the one worked on marked.
             std::vector<omui::Element> branches{omui::text({.text = words("commits.branches"), .style = "label"})};
             for (const auto& [branch, at] : root["branches"].members())
                 branches.push_back(omui::button({.id = std::format("{}.branch.{}", base, id_of(branch)),
                                                  .text = branch == head ? std::format("● {}", branch) : std::string(branch),
                                                  .variant = branch == shown_branch ? omui::ButtonVariant::primary : omui::ButtonVariant::secondary,
                                                  .on_activated = [show, branch = std::string(branch)] { show("branch", branch); }}));
             if (shown_branch != head && root["branches"][shown_branch]) {
                 branches.push_back(omui::button({.id = base + ".switch",
                                                  .text = words("commits.switch", omui::Value{}.set("branch", shown_branch)),
                                                  .variant = omui::ButtonVariant::ghost,
                                                  .on_activated = [act, verb, shown_branch] {
                                                      (void)act(std::format(R"({{"op":"{}.switch","to":{}}})", verb, mlibs::quote::json(shown_branch)));
                                                  }}));
                 branches.push_back(omui::button({.id = base + ".merge",
                                                  .text = words("commits.merge", omui::Value{}.set("branch", shown_branch).set("into", head)),
                                                  .variant = omui::ButtonVariant::ghost,
                                                  .on_activated = [act, verb, shown_branch] {
                                                      (void)act(std::format(R"({{"op":"{}.merge","from":{}}})", verb, mlibs::quote::json(shown_branch)));
                                                  }}));
             }
             out.push_back(omui::row({.id = base + ".branches", .gap = 6, .align = "center", .wrap = "wrap"}, std::move(branches)));
             if (!refused.peek().empty()) out.push_back(said(refused.peek(), base + ".refused", "danger"));
             if (auto listed_ways = mlibs::json::Document::parse(ways.get().empty() ? std::string("[]") : ways.peek(), "ways")) {
                 std::vector<omui::Element> choices;
                 for (std::size_t index = 0; const auto& way : listed_ways->root().items())
                     choices.push_back(omui::button({.id = std::format("{}.way.{}", base, index++),
                                                     .text = way["why"].text().value_or(""),
                                                     .variant = omui::ButtonVariant::secondary,
                                                     .on_activated = [act, request = way["request"].dump()] { (void)act(request); }}));
                 if (!choices.empty()) out.push_back(omui::column({.id = base + ".ways", .gap = 4}, std::move(choices)));
             }
             // What runs and is not committed: committed here with its words.
             if (root["uncommitted"].boolean().value_or(false))
                 out.push_back(omui::column(
                     {.id = base + ".uncommitted", .gap = 4},
                     {said(words("commits.uncommitted"), base + ".uncommitted.text", "text"),
                      omui::row({.gap = 6, .align = "center"},
                                         {omui::text_box({.id = base + ".message",
                                                          .label = spoken("commits.message"),
                                                          .placeholder = spoken("commits.message"),
                                                          .text = message,
                                                          .on_changed = [message](std::string text) { message.set(std::move(text)); },
                                                          .grow = 1}),
                                          omui::button({.id = base + ".save",
                                                        .text = words("commits.save"),
                                                        .variant = omui::ButtonVariant::primary,
                                                        .on_activated = [act, verb, message] {
                                                            if (act(std::format(R"({{"op":"{}.commit","message":{}}})", verb, mlibs::quote::json(message.peek()))))
                                                                message.set(std::string());
                                                        }})})}));
             const auto log = root["log"];
             if (log.size() == 0) {
                 out.push_back(said(words("commits.empty", omui::Value{}.set("branch", shown_branch)), base + ".empty"));
                 return out;
             }
             // The log, the latest first: a commit pressed is shown with its changes.
             const std::string commit = member_of(state, "commit");
             std::optional<mlibs::json::Node> selected;
             std::vector<omui::Element> rows;
             for (const auto& entry : log.items()) {
                 const std::string id = entry["id"].text().value_or("");
                 const bool is_shown = !commit.empty() && id.starts_with(commit);
                 if (is_shown) selected = entry;
                 const std::size_t files = entry["changed"] ? entry["changed"].size() : entry["files"].size();
                 rows.push_back(omui::button({.id = std::format("{}.commit.{}", base, short_id(id)),
                                              .text = std::format("{} · {} · {} · {}", short_id(id), entry["message"].text().value_or(""), entry["actor"].text().value_or(""),
                                                                  words("commits.files", omui::Value{}.set("count", static_cast<std::int64_t>(files)))),
                                              .variant = is_shown ? omui::ButtonVariant::primary : omui::ButtonVariant::ghost,
                                              .on_activated = [show, id] { show("commit", id); }}));
             }
             out.push_back(omui::column({.id = base + ".log", .gap = 2}, std::move(rows)));
             if (!selected) return out;
             // The commit shown: its changes against its first parent, a source a block — the lines before and after.
             const std::string id = (*selected)["id"].text().value_or("");
             const bool first = (*selected)["parents"].size() == 0;
             // (What can be done with it under its words, on as many lines as a panel's width takes.)
             std::vector<omui::Element> changes;
             changes.push_back(omui::text({.text = words("commits.shown", omui::Value{}.set("id", short_id(id)).set("message", (*selected)["message"].text().value_or(""))), .style = "label"}));
             changes.push_back(omui::row(
                 {.id = base + ".at", .gap = 6, .align = "center", .wrap = "wrap"},
                 {omui::button({.id = base + ".see",
                                .text = words("commits.see"),
                                .variant = omui::ButtonVariant::secondary,
                                .on_activated = [act, verb, id] { (void)act(std::format(R"({{"op":"{}.switch","to":{}}})", verb, mlibs::quote::json(id))); }}),
                  omui::text_box({.id = base + ".name",
                                  .label = spoken("commits.name"),
                                  .placeholder = spoken("commits.name"),
                                  .text = name,
                                  .on_changed = [name](std::string text) { name.set(std::move(text)); },
                                  .width = 140}),
                  omui::button({.id = base + ".fork",
                                .text = words("commits.fork"),
                                .variant = omui::ButtonVariant::ghost,
                                .on_activated = [act, verb, id, name] {
                                    if (act(std::format(R"({{"op":"{}.branch","name":{},"at":{}}})", verb, mlibs::quote::json(name.peek()), mlibs::quote::json(id))))
                                        name.set(std::string());
                                }})}));
             if (first) {
                 changes.push_back(said(words("commits.first", omui::Value{}.set("count", static_cast<std::int64_t>((*selected)["files"].size()))), base + ".diff.first"));
             } else if (const auto diff = data_of(studio.look(std::format(R"({{"op":"{}.diff","from":{},"to":{}}})", verb, mlibs::quote::json(id + "~1"), mlibs::quote::json(id))))) {
                 std::size_t index = 0;
                 for (const auto& file : diff->root()["files"].items()) {
                     std::vector<omui::Element> lines{omui::text({.text = words("commits.at", omui::Value{}.set("path", file["path"].text().value_or("")).set("line", file["line"].integer().value_or(0))),
                                                                  .style = "label"})};
                     for (const auto& [sign, key, colour] : {std::tuple{"−", "before", "danger"}, std::tuple{"+", "after", "success"}})
                         for (const auto line : std::views::split(file[key].text().value_or(""), '\n'))
                             if (const std::string_view text(line.begin(), line.end()); !text.empty())
                                 lines.push_back(omui::text({.text = std::format("{} {}", sign, text), .style = "code", .color = colour, .max_lines = 1}));
                     changes.push_back(omui::column({.id = std::format("{}.diff.{}", base, index++), .padding = omui::Edges(6), .gap = 1, .background = "surface_variant", .radius = 6},
                                                    std::move(lines)));
                 }
                 if (index == 0) changes.push_back(said(words("commits.same"), base + ".diff.same"));
             }
             out.push_back(omui::column({.id = base + ".diff", .gap = 4}, std::move(changes)));
             return out;
         })})});
}

}  // namespace mstudio::editors
