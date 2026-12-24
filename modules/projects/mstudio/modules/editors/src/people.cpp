// mstudio.editors: who else is here (editors.cppm) — each with where they are at; one followed: the window shows what
// they work on as they go from one thing to the next, until the person takes the window elsewhere — and what waits for
// the person, answered where it is told. The bar shows them (bar.cpp).
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;
import openas;

namespace mstudio::editors {
namespace {

// Where a participant is: what they point at, else where they type, else what they chose last.
const meng::agent::Target* where_is(const meng::agent::Participant& one) {
    if (one.pointer) return &one.pointer->target;
    if (one.focus) return &*one.focus;
    return one.selection.empty() ? nullptr : &one.selection.back();
}

std::string name_of_actor(std::string_view actor) { return std::string(actor.substr(actor.find(':') == std::string_view::npos ? 0 : actor.find(':') + 1)); }

}  // namespace

std::vector<Studio::Changed> changed_in(const Governance& rule, std::string_view self, std::string_view subject, std::string_view address) {
    std::vector<Studio::Changed> out;
    if (!rule.changes || !rule.acts) return out;
    for (const meng::agent::Delta& delta : rule.changes->read({.since = 0, .subject = std::string(subject), .at = std::string(address), .limit = 4096})) {
        if (delta.undone || delta.property.empty() || delta.address != address) continue;
        const meng::agent::Act* const act = rule.acts->of_batch(delta.batch);
        if (act && act->undoes) continue;  // it is as it was before what was taken back
        std::erase_if(out, [&](const Studio::Changed& one) { return one.property == delta.property; });
        const std::string actor = openas::short_form(delta.actor);
        if (!act || actor == self) continue;
        out.push_back({.property = delta.property, .name = name_of_actor(actor), .intent = act->intent, .hue = rule.presence ? rule.presence->number(actor) : 0, .at = act->at});
    }
    return out;
}

std::vector<Studio::Person> people_in(const Governance& rule, std::string_view self) {
    std::vector<Studio::Person> out;
    if (!rule.presence) return out;
    const auto waiting = rule.approvals ? rule.approvals->list({}, true) : std::vector<meng::agent::Approval>{};
    for (const meng::agent::Participant& one : rule.presence->all()) {
        if (one.actor == self) continue;
        Studio::Person person{.actor = one.actor, .name = name_of_actor(one.actor), .at = {}, .hue = rule.presence->number(one.actor), .waiting = 0};
        if (const meng::agent::Target* at = where_is(one)) person.at = at->at.empty() ? at->subject : at->at;
        person.waiting = static_cast<std::size_t>(std::ranges::count_if(waiting, [&](const meng::agent::Approval& asked) { return openas::short_form(asked.actor) == one.actor; }));
        out.push_back(std::move(person));
    }
    return out;
}

void Alongside::with(Studio& studio, std::string_view actor) {
    led_to_ = {};
    studio.following.set(std::string(actor));
    go(studio);
}

void Alongside::go(Studio& studio) {
    if (studio.following.peek().empty() || going_) return;
    const Governance& rule = studio.workbench().governance();
    const meng::agent::Participant* one = rule.presence ? rule.presence->of(studio.following.peek()) : nullptr;
    const meng::agent::Target* at = one ? where_is(*one) : nullptr;
    if (!at || at->at.empty() || *at == led_to_ || !std::ranges::contains(studio.designs(), at->subject)) return;
    led_to_ = *at;
    // No preview taken away by the person is opened again to go along with another.
    if (!std::ranges::contains(areas_of(studio.workbench().layout()), "preview", &Area::editor)) return;
    going_ = true;
    (void)studio.show(led_to_.subject, led_to_.at);
    going_ = false;
}

std::vector<omui::Element> waiting_rows(Studio& studio, const std::string& base) {
    std::vector<omui::Element> out;
    const auto reply = studio.ask(R"({"op":"approvals","waiting":true})");
    const auto waiting = mlibs::json::Document::parse(reply.data.empty() ? std::string_view("{}") : std::string_view(reply.data), "approvals");
    if (!reply.done || !waiting) return out;
    for (const auto& approval : waiting->root()["approvals"].items()) {
        const auto number = approval["approval"].integer().value_or(0);
        const std::string id = std::format("{}.approval.{}", base, number);
        const auto answer = [&studio, number](std::string_view yes, std::string_view scope) {
            return [&studio, number, yes = std::string(yes), scope = std::string(scope)] {
                (void)studio.ask(std::format(R"({{"op":"approve","approval":{},"answer":"{}","scope":"{}"}})", number, yes, scope));
                studio.refresh();
            };
        };
        const auto text = [&](std::string_view key) { return std::string(approval[key].text().value_or("")); };
        // What it would do, in words where they are known, and with what: every value it was asked with.
        const std::string operation = text("operation"), by = text("by");
        const std::string who = by.substr(by.find(':') + 1);
        const std::string_view known = operation == "workbench.settings.set" ? "approvals.asks_setting" : operation == "workbench.plugin.enable" ? "approvals.asks_plugin" : "approvals.asks";
        std::string with;
        for (const auto& [name, value] : approval["request"].members())
            if (name != "op" && name != "answer" && !value.is_null()) with += std::format("{}{}", with.empty() ? "" : " · ", value.is_string() ? value.text().value_or("") : std::format("{} {}", name, value.dump()));
        std::string why = text("basis");
        std::erase(why, '`');
        out.push_back(omui::column({.id = id, .padding = omui::Edges(measures::gap), .gap = 4, .background = "accent_subtle", .radius = 6},
                                   {omui::text({.text = words(known, omui::Value{}.set("by", who).set("operation", operation)), .style = "label"}),
                                    omui::text({.id = id + ".with", .text = with.empty() ? operation : with, .style = "body", .max_lines = 4}),
                                    omui::text({.text = why, .style = "caption", .color = "text_muted"}),
                                    omui::row({.gap = measures::gap}, {omui::button({.id = id + ".once", .text = words("approvals.once"), .variant = omui::ButtonVariant::primary, .on_activated = answer("yes", "once")}),
                                                                       omui::button({.id = id + ".always", .text = words("approvals.always"), .variant = omui::ButtonVariant::secondary, .on_activated = answer("yes", "always")}),
                                                                       omui::button({.id = id + ".no", .text = words("approvals.refuse"), .variant = omui::ButtonVariant::ghost, .on_activated = answer("no", "once")})})}));
    }
    return out;
}

}  // namespace mstudio::editors
