// mstudio.editors: history, participants and activity (editors.cppm; the design 2026-12-20 §7, §13.6–§13.7, the plan's
// E6 and E7). One source, two readings: what an agent asks (`changes`, `workbench.participants`, `approvals`, `log`)
// is what these views show, and what a person does here is the request an agent would send.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import omui.ui.base;
import mlibs.quote;

namespace mstudio::editors {

namespace {

omui::Element said(std::string what, std::string id, std::string style = "caption") {
    return omui::text({.id = std::move(id), .text = std::move(what), .style = std::move(style), .color = "text_muted"});
}

std::optional<mlibs::json::Document> data_of(const Studio::Reply& reply) {
    if (!reply.done || reply.data.empty()) return std::nullopt;
    auto parsed = mlibs::json::Document::parse(reply.data, "answer");
    return parsed ? std::optional<mlibs::json::Document>(std::move(*parsed)) : std::nullopt;
}

}  // namespace

omui::Element history(Studio& studio, const Area& area) {
    const std::string base = "history." + id_of(area.id);
    return omui::scroll({.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("history.label")}, {omui::column({.gap = 8}, {omui::dynamic([&studio, base] {
        (void)studio.state.get();
        (void)studio.layout.get();
        std::vector<omui::Element> out;
        // Taking back one's own last change: the kernel's `undo`, refused (and said) when another changed the place since.
        out.push_back(omui::row({.gap = 6}, {omui::button({.id = base + ".undo", .text = words("history.undo"), .variant = omui::ButtonVariant::secondary, .on_activated = [&studio] {
                                                               (void)studio.ask(R"({"op":"undo"})");
                                                           }}),
                                             omui::button({.id = base + ".mark", .text = words("history.mark"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio] {
                                                               studio.mark();
                                                               studio.refresh();
                                                           }})}));
        // What differs since the state marked, by address: read from the structure and properties of the two states.
        const std::vector<meng::agent::DesignChange> differ = studio.since_mark();
        if (!differ.empty()) {
            using Kind = meng::agent::DesignChange::Kind;
            std::vector<omui::Element> rows{omui::text({.text = words("history.since", omui::Value{}.set("count", static_cast<std::int64_t>(differ.size()))), .style = "label"})};
            for (std::size_t index = 0; index < differ.size() && index < 200; ++index) {
                const meng::agent::DesignChange& one = differ[index];
                const std::string line = one.kind == Kind::added     ? std::format("+ {} ({})", one.address, one.after)
                                         : one.kind == Kind::removed ? std::format("− {} ({})", one.address, one.before)
                                         : one.kind == Kind::retyped ? std::format("~ {}: {} → {}", one.address, one.before, one.after)
                                         : one.kind == Kind::moved   ? std::format("↕ {}: {} → {}", one.address, one.before, one.after)
                                                                     : std::format("~ {} · {}: {} → {}", one.address, one.property, one.before, one.after);
                rows.push_back(omui::text({.id = std::format("{}.differs.{}", base, index), .text = line, .style = "code", .color = "text"}));
            }
            out.push_back(omui::column({.id = base + ".differs", .padding = omui::Edges(6), .gap = 2, .background = "surface_variant", .radius = 6}, std::move(rows)));
        }
        const auto read = data_of(studio.ask(R"({"op":"changes","since":0,"limit":500})"));
        if (!read || read->root()["changes"].size() == 0) {
            out.push_back(said(words("history.empty"), base + ".empty"));
            return out;
        }
        // By batch, the latest first: who, which fact, whether a person has looked at it, and each change.
        struct Batch {
            std::uint64_t number = 0, fact = 0;
            std::string by;
            bool reviewed = true, undone = false;
            std::vector<std::string> lines;
        };
        std::vector<Batch> batches;
        for (const auto& change : read->root()["changes"].items()) {
            const auto number = static_cast<std::uint64_t>(change["batch"].integer().value_or(0));
            if (batches.empty() || batches.back().number != number)
                batches.push_back({.number = number, .fact = static_cast<std::uint64_t>(change["fact"].integer().value_or(0)), .by = change["by"].text().value_or(""),
                                   .reviewed = true, .undone = false, .lines = {}});
            Batch& batch = batches.back();
            batch.reviewed = batch.reviewed && change["reviewed"].boolean().value_or(true);
            batch.undone = batch.undone || change["undone"].boolean().value_or(false);
            const std::string property = change["property"].text().value_or("");
            batch.lines.push_back(std::format("{} {}{}{}{}", change["kind"].text().value_or("set"), change["address"].text().value_or(""), property.empty() ? "" : " · ",
                                              property, change["value"] ? std::format(" → {}", change["value"].dump()) : std::string()));
        }
        for (auto batch = batches.rbegin(); batch != batches.rend(); ++batch) {
            const std::string id = std::format("{}.{}", base, batch->number);
            std::vector<omui::Element> rows{omui::row({.gap = 8, .align = "center"},
                                                      {omui::text({.text = words(batch->undone ? "history.undone" : "history.batch", omui::Value{}.set("by", batch->by).set("fact", static_cast<std::int64_t>(batch->fact))), .style = "label"}),
                                                       omui::spacer()})};
            if (!batch->reviewed)
                rows.front().children.push_back(omui::button({.id = id + ".review",
                                                              .text = words("common.review"),
                                                              .variant = omui::ButtonVariant::primary,
                                                              .on_activated = [&studio, number = batch->number] {
                                                                  (void)studio.ask(std::format(R"({{"op":"review","batch":{}}})", number));
                                                                  studio.refresh();
                                                              }}));
            for (const std::string& line : batch->lines) rows.push_back(omui::text({.text = line, .style = "code", .color = "text_muted"}));
            out.push_back(omui::column({.id = id, .padding = omui::Edges(6), .gap = 2, .background = batch->reviewed ? "surface_variant" : "accent_subtle", .radius = 6},
                                       std::move(rows)));
        }
        return out;
    })})});
}

// A grant a person composes (openas §5.5; the plan 2026-12-21's CO2): who, what effect, which operations at which
// places, until when, how many runs, and — an approval — whose questions it answers; and what giving it said.
struct Granting {
    omui::Signal<std::string> who = omui::signal<std::string>(""), effect = omui::signal<std::string>("reversible"), operations = omui::signal<std::string>(""),
                              places = omui::signal<std::string>(""), until = omui::signal<std::string>(""), runs = omui::signal<std::string>(""),
                              answers = omui::signal<std::string>(""), said = omui::signal<std::string>("");
    // As openas writes it: actor=effect[@operations][#places][|until=…][|runs=…][|answers=…].
    [[nodiscard]] std::string text() const {
        std::string out = std::format("{}={}", who.peek(), effect.peek());
        if (!operations.peek().empty()) out += "@" + operations.peek();
        if (!places.peek().empty()) out += "#" + places.peek();
        if (!until.peek().empty()) out += "|until=" + until.peek();
        if (!runs.peek().empty()) out += "|runs=" + runs.peek();
        if (!answers.peek().empty()) out += "|answers=" + answers.peek();
        return out;
    }
};

omui::Element granting_form(Studio& studio, const std::string& base) {
    auto form = std::make_shared<Granting>();
    const auto box = [&base](std::string_view name, omui::Signal<std::string> into) {
        return omui::text_box({.id = std::format("{}.grant.{}", base, name), .label = words(std::format("grants.{}", name)), .placeholder = words(std::format("grants.{}_example", name)),
                               .on_changed = [into](std::string text) { into.set(std::move(text)); }, .grow = 1});
    };
    return omui::column(
        {.id = base + ".grant", .padding = omui::Edges(6), .gap = 4, .background = "surface", .radius = 6},
        {omui::text({.text = words("grants.give_label"), .style = "label"}),
         omui::row({.gap = 6, .align = "center"},
                   {box("who", form->who),
                    omui::field({.id = base + ".grant.effect", .type = "choice", .value = "\"reversible\"", .values = {"read", "reversible", "irreversible", "external"},
                                 .label = words("grants.effect"), .on_changed = [form](std::string chosen) { form->effect.set(chosen.size() > 1 ? chosen.substr(1, chosen.size() - 2) : chosen); }})}),
         omui::row({.gap = 6}, {box("operations", form->operations), box("places", form->places)}),
         omui::row({.gap = 6}, {box("until", form->until), box("runs", form->runs), box("answers", form->answers)}),
         omui::row({.gap = 6, .align = "center"},
                   {omui::button({.id = base + ".grant.give", .text = words("grants.give"), .variant = omui::ButtonVariant::primary,
                                  .on_activated =
                                      [&studio, form] {
                                          const std::string text = form->text();
                                          const Studio::Reply reply = studio.ask(std::format(R"({{"op":"workbench.grant","grant":{}}})", mlibs::quote::json(text)));
                                          form->said.set(reply.done ? words("grants.given", omui::Value{}.set("grant", text)) : reply.text);
                                      }}),
                    // The same grant as an invitation, when the workbench is shared (`authority.invite`): signed by its
                    // authority, for whoever holds the one-time code it answers once.
                    omui::button({.id = base + ".grant.invite", .text = words("grants.invite"), .variant = omui::ButtonVariant::secondary,
                                  .on_activated =
                                      [&studio, form] {
                                          const Studio::Reply reply = studio.ask(std::format(R"({{"op":"authority.invite","grant":{}}})", mlibs::quote::json(form->text())));
                                          if (!reply.done) return form->said.set(reply.data.empty() && reply.text.contains("authority.invite") ? words("grants.not_shared") : reply.text);
                                          const auto answer = mlibs::json::Document::parse(reply.data, "answer");
                                          const std::string code = answer ? std::string(answer->root()["code"].text().value_or("")) : std::string();
                                          const std::string route = answer ? std::string(answer->root()["route"].text().value_or("")) : std::string();
                                          form->said.set(std::format("{}\n{}\n{}", words("grants.invited", omui::Value{}.set("code", code)), answer ? answer->root()["invitation"].dump() : reply.data,
                                                                     words("grants.page_link", omui::Value{}.set("route", route))));
                                      }}),
                    omui::dynamic([form, base] {
                        std::vector<omui::Element> out;
                        if (const std::string said_last = form->said.get(); !said_last.empty())
                            out.push_back(omui::text({.id = base + ".grant.said", .text = said_last, .style = "caption", .color = "text_muted", .grow = 1}));
                        return out;
                    })})});
}

omui::Element participants(Studio& studio, const Area& area) {
    const std::string base = "participants." + id_of(area.id);
    return omui::scroll({.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("participants.label")}, {omui::column({.gap = 8}, {omui::dynamic([&studio, base] {
        (void)studio.policy.get();
        (void)studio.state.get();
        (void)studio.governed.get();
        (void)studio.presented.get();
        std::vector<omui::Element> out;
        out.push_back(omui::button({.id = base + ".stop", .text = words("participants.stop"), .variant = omui::ButtonVariant::danger, .on_activated = [&studio] {
                                       (void)studio.ask(R"({"op":"workbench.stop"})");
                                   }}));
        // How others' work is shown to the person: their settings, and what of a table of acts is left out.
        const auto set = [&studio](std::string name) {
            return [&studio, name = std::move(name)](std::string chosen) {
                (void)studio.ask(std::format(R"({{"op":"workbench.settings.set","name":{},"value":{}}})", mlibs::json::quote(name), chosen));
            };
        };
        out.push_back(omui::row({.id = base + ".presented", .gap = 8, .align = "center"},
                                {omui::field({.id = base + ".shown",
                                              .type = "choice",
                                              .value = studio.workbench().setting("participants.shown"),
                                              .values = {"full", "pointer", "marks", "off"},
                                              .label = words("participants.shown"),
                                              .on_changed = set("participants.shown")}),
                                 omui::field({.id = base + ".pace",
                                              .type = "number",
                                              .value = studio.workbench().setting("participants.pace"),
                                              .label = words("participants.pace"),
                                              .on_changed = set("participants.pace")})}));
        for (std::size_t index = 0; index < studio.left_out_of_acts().size(); ++index)
            out.push_back(omui::text({.id = std::format("{}.left_out.{}", base, index), .text = studio.left_out_of_acts()[index], .style = "caption", .color = "danger"}));
        const auto who = data_of(studio.ask(R"({"op":"workbench.participants"})"));
        if (!who) {
            out.push_back(said(words("participants.none"), base + ".none"));
            return out;
        }
        // The roles a person gives here (role@1): none, or one defined.
        std::vector<std::string> roles{""};
        if (const auto defined = data_of(studio.ask(R"({"op":"workbench.roles"})")))
            for (const auto& one : defined->root()["roles"].items()) roles.emplace_back(one["role"]["name"].text().value_or(""));
        for (const auto& one : who->root()["participants"].items()) {
            const std::string actor = one["actor"].text().value_or("");
            const std::string id = std::format("{}.{}", base, id_of(actor));
            std::vector<omui::Element> row{omui::text({.text = actor, .style = "label"}),
                                           omui::text({.text = words("participants.counts", omui::Value{}.set("selected", static_cast<std::int64_t>(one["selection"].size())).set("held", static_cast<std::int64_t>(one["claims"].size())).set("waiting", one["waiting"].integer().value_or(0))),
                                                       .style = "caption",
                                                       .color = "text_muted"}),
                                           omui::spacer()};
            // An agent's own level: a person sets it here (the request an agent would send to lower its own).
            if (const auto level = one["level"].text())
                row.push_back(omui::field({.id = id + ".level",
                                           .type = "choice",
                                           .value = std::format("\"{}\"", *level),
                                           .values = {"observe", "propose", "edit", "open"},
                                           .label = words("participants.level", omui::Value{}.set("actor", actor)),
                                           .on_changed = [&studio, actor](std::string chosen) {
                                               (void)studio.ask(std::format(R"({{"op":"workbench.policy.set","level":{},"agent":{}}})", chosen, mlibs::quote::json(actor)));
                                           }}));
            // Its role, given or taken here (a person's to do).
            if (roles.size() > 1)
                row.push_back(omui::field({.id = id + ".role",
                                           .type = "choice",
                                           .value = std::format("\"{}\"", one["role"].text().value_or("")),
                                           .values = roles,
                                           .label = words("participants.role", omui::Value{}.set("actor", actor)),
                                           .on_changed = [&studio, actor](std::string chosen) {
                                               (void)studio.ask(std::format(R"({{"op":"workbench.role.set","participant":{},"role":{}}})", mlibs::quote::json(actor), chosen));
                                           }}));
            out.push_back(omui::row({.id = id, .gap = 8, .align = "center"}, std::move(row)));
            // Where they point and type (`participants`' answer; nothing said where there is neither).
            std::string where;
            for (const auto& [field, key] : {std::pair{"pointer", "participants.points"}, std::pair{"focus", "participants.types"}}) {
                if (const auto at = one[field]["at"].text(); at && !at->empty())
                    where += std::format("{}{}", where.empty() ? "" : " · ", words(key, omui::Value{}.set("at", std::string(*at))));
            }
            if (!where.empty()) out.push_back(omui::text({.id = id + ".where", .text = std::move(where), .style = "caption", .color = "text_muted", .max_lines = 1}));
        }
        // What waits for the person: each with why it asked, answered here (only a person answers).
        if (const auto waiting = data_of(studio.ask(R"({"op":"approvals","waiting":true})")))
            for (const auto& approval : waiting->root()["approvals"].items()) {
                const auto number = approval["approval"].integer().value_or(0);
                const std::string id = std::format("{}.approval.{}", base, number);
                const auto answer = [&studio, number](std::string_view yes, std::string_view scope) {
                    return [&studio, number, yes = std::string(yes), scope = std::string(scope)] {
                        (void)studio.ask(std::format(R"({{"op":"approve","approval":{},"answer":"{}","scope":"{}"}})", number, yes, scope));
                        studio.refresh();
                    };
                };
                out.push_back(omui::column(
                    {.id = id, .padding = omui::Edges(6), .gap = 4, .background = "accent_subtle", .radius = 6},
                    {omui::text({.text = words("approvals.asks", omui::Value{}.set("by", std::string(approval["by"].text().value_or(""))).set("operation", std::string(approval["operation"].text().value_or(""))).set("effect", std::string(approval["effect"].text().value_or("")))),
                                 .style = "label"}),
                     omui::text({.text = approval["basis"].text().value_or(""), .style = "caption", .color = "text_muted"}),
                     omui::row({.gap = 6}, {omui::button({.id = id + ".once", .text = words("approvals.once"), .variant = omui::ButtonVariant::primary, .on_activated = answer("yes", "once")}),
                                            omui::button({.id = id + ".always", .text = words("approvals.always"), .variant = omui::ButtonVariant::secondary, .on_activated = answer("yes", "always")}),
                                            omui::button({.id = id + ".no", .text = words("approvals.refuse"), .variant = omui::ButtonVariant::ghost, .on_activated = answer("no", "once")})})}));
            }
        // What an approver answered in the person's stead (openas §5.9): in the same queue, with who answered and through
        // which approval, its chain of delegation written out.
        if (const auto all = data_of(studio.ask(R"({"op":"approvals"})")))
            for (const auto& approval : all->root()["approvals"].items()) {
                if (approval["through"].is_null() || approval["state"].text() == "waiting") continue;
                out.push_back(omui::text({.id = std::format("{}.approval.{}", base, approval["approval"].integer().value_or(0)),
                                          .text = words("approvals.answered", omui::Value{}
                                                                                  .set("who", std::string(approval["answered_by"].text().value_or("")))
                                                                                  .set("state", std::string(approval["state"].text().value_or("")))
                                                                                  .set("by", std::string(approval["by"].text().value_or("")))
                                                                                  .set("operation", std::string(approval["operation"].text().value_or("")))
                                                                                  .set("through", std::string(approval["through"].text().value_or("")))),
                                          .style = "caption",
                                          .color = "text_muted"}));
            }
        // Shared with other machines (CO1): where, by which key, and each participant connected with its link's round trip.
        (void)studio.answered.get();
        if (const auto shared = data_of(studio.look(R"({"op":"authority.who"})"))) {
            const auto root = shared->root();
            const std::string key(root["authority"].text().value_or(""));
            out.push_back(omui::text({.id = base + ".shared", .text = words("shared.at", omui::Value{}.set("at", std::string(root["at"].text().value_or(""))).set("key", key.substr(0, 12))),
                                      .style = "label"}));
            for (const auto& one : root["participants"].items()) {
                const std::string actor(one["actor"].text().value_or(""));
                const auto rtt = one["rtt"].number();
                out.push_back(omui::text({.id = std::format("{}.shared.{}", base, id_of(actor)),
                                          .text = rtt ? words("shared.link", omui::Value{}.set("actor", actor).set("ms", std::format("{:.1f}", *rtt)))
                                                      : words("shared.joined", omui::Value{}.set("actor", actor)),
                                          .style = "caption",
                                          .color = "text_muted"}));
            }
        }
        // The grants given here: each with how much it let run, taken back by its number.
        if (const auto given = data_of(studio.ask(R"({"op":"workbench.grants"})")); given && given->root()["grants"].size() > 0) {
            out.push_back(omui::text({.text = words("grants.label"), .style = "label"}));
            for (const auto& grant : given->root()["grants"].items()) {
                const auto number = grant["grant"].integer().value_or(0);
                const std::string id = std::format("{}.grants.{}", base, number);
                out.push_back(omui::row({.id = id, .gap = 6, .align = "center"},
                                        {omui::text({.text = words("grants.line", omui::Value{}.set("grant", std::string(grant["text"].text().value_or(""))).set("ran", grant["ran"].integer().value_or(0))),
                                                     .style = "caption", .grow = 1}),
                                         omui::button({.id = id + ".revoke", .text = words("grants.revoke"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio, number] {
                                                           (void)studio.ask(std::format(R"({{"op":"workbench.revoke","grant":{}}})", number));
                                                           studio.refresh();
                                                       }})}));
            }
        }
        return out;
    }), granting_form(studio, base)})});
}

omui::Element activity(Studio& studio, const Area& area) {
    const std::string base = "activity." + id_of(area.id);
    // What the last check of the chain or export said (the plan 2026-12-21's CO3): the answer of workbench.facts.*.
    auto checked = omui::signal<std::string>(std::string());
    return omui::scroll({.id = base, .grow = 1, .padding = omui::Edges(8), .label = words("activity.label")}, {omui::column({.gap = 4}, {omui::dynamic([&studio, base, checked] {
        (void)studio.state.get();
        (void)studio.layout.get();
        (void)studio.policy.get();
        std::vector<omui::Element> out;
        const auto read = data_of(studio.ask(R"({"op":"log","limit":100})"));
        if (!read || read->root()["facts"].size() == 0) {
            out.push_back(said(words("activity.empty"), base + ".empty"));
            return out;
        }
        // The book as a hash chain: its head, verified here (each fact against its link) or exported with the head a
        // reader checks the copy against — the same workbench.facts.* an agent asks.
        if (const auto chain = data_of(studio.ask(R"({"op":"chain"})"))) {
            const auto head = chain->root()["head"];
            const std::string hash(head["hash"].text().value_or(""));
            const auto check = [&studio, checked](std::string request) {
                return [&studio, checked, request = std::move(request)] {
                    const Studio::Reply reply = studio.ask(request);
                    checked.set(reply.data.empty() ? reply.text : reply.data);
                };
            };
            out.push_back(omui::row({.id = base + ".chain", .gap = 6, .align = "center"},
                                    {omui::text({.text = words("activity.head", omui::Value{}.set("count", head["count"].integer().value_or(0)).set("hash", hash.substr(0, 12))),
                                                 .style = "caption", .color = "text_muted", .grow = 1}),
                                     omui::button({.id = base + ".verify", .text = words("activity.verify"), .variant = omui::ButtonVariant::secondary,
                                                   .on_activated = check(R"({"op":"workbench.facts.verify"})")}),
                                     omui::button({.id = base + ".export", .text = words("activity.export"), .variant = omui::ButtonVariant::ghost,
                                                   .on_activated = check(R"({"op":"workbench.facts.export"})")})}));
            if (const std::string said_last = checked.get(); !said_last.empty()) {
                const auto answer = mlibs::json::Document::parse(said_last, "answer");
                const auto root = answer ? answer->root() : mlibs::json::Node{};
                std::string line;
                bool well = true;
                if (answer && root["verified"].boolean() == true)
                    line = words("activity.verified", omui::Value{}.set("count", root["head"]["count"].integer().value_or(0)));
                else if (answer && root["verified"].boolean() == false) {
                    well = false;
                    line = words("activity.broken", omui::Value{}.set("fault", std::string(root["fault"].text().value_or(""))).set("line", root["index"].integer().value_or(0) + 1));
                } else if (answer && root["file"])
                    line = words("activity.exported", omui::Value{}.set("file", std::string(root["file"].text().value_or(""))).set("hash", std::string(root["head"]["hash"].text().value_or(""))));
                else {
                    well = false;
                    line = said_last;
                }
                out.push_back(omui::text({.id = base + ".checked", .text = std::move(line), .style = "caption", .color = well ? "success" : "danger"}));
            }
        }
        // The book of facts, the latest first: who asked what, how it ended, and on what basis it was decided.
        const auto facts = read->root()["facts"].items();
        for (auto fact = facts.rbegin(); fact != facts.rend(); ++fact) {
            const std::string outcome = (*fact)["outcome"].text().value_or("");
            const std::string basis = (*fact)["basis"].text().value_or("");
            out.push_back(omui::column(
                {.id = std::format("{}.{}", base, (*fact)["fact"].integer().value_or(0)), .gap = 0},
                {omui::text({.text = std::format("{} · {}:{} · {} → {}", (*fact)["fact"].integer().value_or(0), (*fact)["by"]["kind"].text().value_or(""),
                                                 (*fact)["by"]["name"].text().value_or(""), (*fact)["operation"].text().value_or(""), outcome),
                             .style = outcome == "done" ? "body" : "label",
                             .color = outcome == "done" ? "text" : "danger"}),
                 omui::text({.text = basis.empty() ? (*fact)["text"].text().value_or("") : basis, .style = "caption", .color = "text_muted"})}));
        }
        return out;
    })})});
}

}  // namespace mstudio::editors
