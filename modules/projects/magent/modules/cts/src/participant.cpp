// The participant's contract (meng.agent.participant@1; the world plan §4): the three presets through the kernel alone.
module meng.agent.cts;

import std;
import openas;
import meng.agent.control;
import mlibs.json;

namespace meng::agent::cts {

namespace {

using mlibs::cts::Check;
using mlibs::cts::Level;

struct Said {
    std::string data, code, text;
    bool done = false;
};
Said said(Session& session, std::string_view line) {
    Said out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed || !parsed->root().is_object()) return;
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") out.code = root["code"].text().value_or(""), out.text = root["text"].text().value_or("");
        if (kind == "result") out.done = root["exitCode"].integer().value_or(-1) == 0;
    });
    return out;
}
std::string from_seat(std::string_view request, std::string_view seat) { return fill(request, {.address = std::string(seat)}).value_or(std::string(request)); }
std::string sit_at(std::string_view subject, std::string_view seat, std::string_view verb = "sit") {
    return std::format(R"({{"op":"{}","subject":{},"at":{}}})", verb, json_text(subject), json_text(seat));
}

// A subject made and started, and one book of everything for whoever comes: claims, facts, a clock that stands.
struct Table {
    std::unique_ptr<Subject> subject;
    std::shared_ptr<Claims> claims = std::make_shared<Claims>();
    std::shared_ptr<Facts> facts = std::make_shared<Facts>();
    double now = 0;
    SubjectSession owner;
    Table(const ParticipantProbe& probe, std::string_view start)
        : subject(probe.make()), owner({subject.get()}, {.actor = {openas::Kind::program, "owner", {}}, .facts = facts, .claims = claims, .clock = [this] { return now; }}) {
        if (!start.empty()) (void)said(owner, start);
    }
    SubjectSession as(openas::Kind kind, std::string name) {
        return SubjectSession({subject.get()}, {.actor = {kind, std::move(name), {}}, .facts = facts, .claims = claims, .clock = [this] { return now; }});
    }
};

}  // namespace

void declare_participant(const ParticipantProbe& probe, mlibs::cts::Against who, std::source_location at) {
    who.has = [lockstep = !probe.lockstep.empty(), replay = !probe.replay.empty(), developer = !probe.developer.empty()](std::string_view what) {
        return (what != "lockstep" || lockstep) && (what != "replay" || replay) && (what != "developer" || developer);
    };
    if (who.subject.empty()) who.subject = std::string(probe.make()->name());
    mlibs::cts::against(
        std::move(who),
        [&probe, at] {
            const std::string of(participant_contract);
            mlibs::cts::declare({.id = "participant.seats", .contract = of, .level = Level::semantic, .body = [&probe](Check& check) {
                                     Table table(probe, probe.start);
                                     auto seats = mlibs::json::Document::parse(said(table.owner, std::format(R"({{"op":"seats","subject":{}}})", json_text(table.subject->name()))).data, "seats");
                                     if (!check.that(seats.has_value(), "`seats` answers")) return;
                                     bool player = false, npc = false;
                                     for (const auto& seat : seats->root()["seats"].items()) {
                                         if (seat["at"].text() == probe.player) player = seat["view"].text() == "player";
                                         if (seat["at"].text() == probe.npc)
                                             npc = seat["view"].text() == "senses" && seat["who"].size() > 0 && seat["who"][0].text().value_or("").starts_with("agent:");
                                     }
                                     check.that(player, std::format("`{}` is a player's seat: the view `player`", probe.player));
                                     check.that(npc, std::format("`{}` is a character's seat: the view `senses`, agents alone", probe.npc));
                                 }},
                                at);
            mlibs::cts::declare({.id = "participant.player", .contract = of, .level = Level::semantic, .body = [&probe](Check& check) {
                                     Table table(probe, probe.start);
                                     auto ana = table.as(openas::Kind::person, "ana");
                                     auto bo = table.as(openas::Kind::person, "bo");
                                     const std::string subject(table.subject->name());
                                     check.that(said(ana, sit_at(subject, probe.player)).done, "a person sits in the player's seat");
                                     check.equal(said(bo, sit_at(subject, probe.player)).code, std::string(openas::error_code::refused), "a second does not share it");
                                     check.that(said(ana, from_seat(probe.act, probe.player)).done, "its sitter acts from it");
                                     check.equal(said(bo, from_seat(probe.act, probe.player)).code, std::string(openas::error_code::refused), "one who does not sit there does not act from it");
                                     const auto recorded = table.facts->read({.limit = 200, .actor = "person:ana"});
                                     check.that(std::ranges::any_of(recorded, [&](const Fact& fact) { return fact.operation == operation_of(probe.act) && fact.outcome == "done"; }),
                                                "the action is on record as the person's");
                                     check.that(said(ana, sit_at(subject, probe.player, "leave")).done && said(bo, sit_at(subject, probe.player)).done, "left, the other sits");
                                 }},
                                at);
            mlibs::cts::declare({.id = "participant.npc", .contract = of, .level = Level::semantic, .body = [&probe](Check& check) {
                                     Table table(probe, probe.start);
                                     auto ana = table.as(openas::Kind::person, "ana");
                                     auto helper = table.as(openas::Kind::agent, "helper");
                                     const std::string subject(table.subject->name());
                                     check.equal(said(ana, sit_at(subject, probe.npc)).code, std::string(openas::error_code::refused), "a person may not sit where agents alone may");
                                     check.that(said(helper, sit_at(subject, probe.npc)).done, "an agent sits in the character's seat, as a player sits");
                                     check.that(said(helper, from_seat(probe.act, probe.npc)).done, "and acts from it through the same request");
                                     const Said sensed = said(helper, from_seat(probe.observe, probe.npc));
                                     const Said shown = said(helper, from_seat(probe.observe, probe.player));
                                     check.that(sensed.done && shown.done && sensed.data != shown.data, "what the character senses is not what a player is shown");
                                 }},
                                at);
            mlibs::cts::declare({.id = "participant.developer", .contract = of, .level = Level::semantic, .needs = {"developer"}, .body = [&probe](Check& check) {
                                     Table table(probe, probe.start);
                                     auto builder = table.as(openas::Kind::agent, "builder");
                                     auto other = table.as(openas::Kind::agent, "other");
                                     auto ana = table.as(openas::Kind::person, "ana");
                                     const std::string subject(table.subject->name());
                                     check.that(said(builder, std::format(R"({{"op":"claim","subject":{},"at":{},"intent":"shaping it"}})", json_text(subject), json_text(probe.developer))).done,
                                                "a developer claims the part it shapes");
                                     check.that(said(builder, probe.write).done, "and writes there");
                                     check.equal(said(other, probe.write).code, std::string(openas::error_code::refused), "another agent's write there waits");
                                     check.that(said(ana, probe.write).done, "a person's write takes it over");
                                 }},
                                at);
            mlibs::cts::declare({.id = "participant.one.book", .contract = of, .level = Level::semantic, .needs = {"developer"}, .body = [&probe](Check& check) {
                                     Table table(probe, probe.start);
                                     auto ana = table.as(openas::Kind::person, "ana");
                                     auto helper = table.as(openas::Kind::agent, "helper");
                                     auto builder = table.as(openas::Kind::agent, "builder");
                                     const std::string subject(table.subject->name());
                                     (void)said(ana, sit_at(subject, probe.player));
                                     (void)said(helper, sit_at(subject, probe.npc));
                                     (void)said(builder, std::format(R"({{"op":"claim","subject":{},"at":{}}})", json_text(subject), json_text(probe.developer)));
                                     (void)said(ana, from_seat(probe.act, probe.player));
                                     (void)said(helper, from_seat(probe.act, probe.npc));
                                     (void)said(builder, probe.write);
                                     auto held = mlibs::json::Document::parse(said(table.owner, R"({"op":"claim","list":true})").data, "held");
                                     std::set<std::string> kinds, by;
                                     if (held)
                                         for (const auto& claim : held->root()["held"].items()) kinds.insert(claim["kind"].text().value_or("")), by.insert(claim["by"].text().value_or(""));
                                     check.that(kinds == std::set<std::string>{"edit", "seat"}, "the seats and the claim are one book's");
                                     check.that(by.size() >= 3, "held by the three");
                                     std::set<std::string> actors;
                                     for (const Fact& fact : table.facts->read({.limit = 200})) actors.insert(openas::short_form(fact.actor));
                                     check.that(actors.contains("person:ana") && actors.contains("agent:helper") && actors.contains("agent:builder"), "the three in one book of facts");
                                 }},
                                at);
            mlibs::cts::declare({.id = "participant.lockstep", .contract = of, .level = Level::semantic, .needs = {"lockstep"}, .body = [&probe](Check& check) {
                                     Table table(probe, probe.lockstep);
                                     auto ana = table.as(openas::Kind::person, "ana");
                                     auto helper = table.as(openas::Kind::agent, "helper");
                                     const std::string subject(table.subject->name());
                                     (void)said(ana, sit_at(subject, probe.player));
                                     (void)said(helper, sit_at(subject, probe.npc));
                                     const Said early = said(ana, probe.step);
                                     check.that(early.data.contains("\"waiting\""), std::format("before both act, the step waits: {}", early.data));
                                     (void)said(ana, from_seat(probe.act, probe.player));
                                     (void)said(helper, from_seat(probe.act, probe.npc));
                                     const Said stepped = said(ana, probe.step);
                                     check.that(stepped.done && !stepped.data.contains("\"waiting\":[\""), std::format("both acted, it steps: {}", stepped.data));
                                 }},
                                at);
            mlibs::cts::declare({.id = "participant.replay", .contract = of, .level = Level::exact, .needs = {"replay"}, .body = [&probe](Check& check) {
                                     Table table(probe, probe.start);
                                     auto ana = table.as(openas::Kind::person, "ana");
                                     auto helper = table.as(openas::Kind::agent, "helper");
                                     const std::string subject(table.subject->name());
                                     (void)said(ana, sit_at(subject, probe.player));
                                     (void)said(helper, sit_at(subject, probe.npc));
                                     for (int round = 0; round < 3; ++round) {
                                         (void)said(ana, from_seat(probe.act, probe.player));
                                         (void)said(helper, from_seat(probe.act, probe.npc));
                                         (void)said(table.owner, probe.step);
                                     }
                                     const Said again = said(helper, probe.replay);
                                     check.that(again.done && again.data.contains("\"same\":true"), std::format("the episode played again, no one seated: the same bits ({})", again.data));
                                 }},
                                at);
        },
        at);
}

}  // namespace meng::agent::cts
