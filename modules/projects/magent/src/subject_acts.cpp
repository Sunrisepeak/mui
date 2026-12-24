// meng.agent:subject — the act each request of a session's makes (meng.agent:acts, D-434): who, which kind, at which
// places, from what to what, how it ended, why. Read off the request, what it changed and its answer, so a subject's
// operation, a plugin's too, is an act without a line of its own. Nothing is made where nobody is told.
module meng.agent;

import std;
import openas;
import mlibs.json;
import :design;
import :history;

namespace meng::agent {

namespace {

// What only asks who is here or what happened: no act.
constexpr std::array<std::string_view, 13> asking{"subjects", "help", "describe", "find", "log", "changes", "presence", "acts", "role", "chain", "seats", "approvals", "reviews"};

// The session's own requests that do something, and the kind of act each is. (`begin`, `release` and `leave` too: a
// record plays again only with them.)
constexpr std::array<std::pair<std::string_view, ActKind>, 15> own{{{"begin", ActKind::run},
                                                                     {"release", ActKind::hold},
                                                                     {"leave", ActKind::hold},
                                                                     {"point", ActKind::point},
                                                                     {"select", ActKind::select},
                                                                     {"claim", ActKind::hold},
                                                                     {"sit", ActKind::hold},
                                                                     {"undo", ActKind::undo},
                                                                     {"redo", ActKind::run},
                                                                     {"discard", ActKind::undo},
                                                                     {"commit", ActKind::run},
                                                                     {"place", ActKind::move},
                                                                     {"annotate", ActKind::say},
                                                                     {"approve", ActKind::say},
                                                                     {"resolve", ActKind::say}}};

// Whether a property of a node is a text, or the node a source's text.
bool writes_text(Subject& subject, std::string_view address, std::string_view property) {
    Design* const design = subject.design();
    if (!design) return false;
    if (property.empty()) {
        Sources* const sources = design->sources();
        return sources && sources->texts().contains(std::string(address));
    }
    const auto properties = design->properties(address);
    return properties && std::ranges::any_of(*properties, [&](const DesignProperty& one) { return one.name == property && one.type == ValueType::text; });
}

}  // namespace

double SubjectSession::Doing::now() const {
    return time_by(clock);
}

void SubjectSession::Doing::begin() {
    if (begun) return;
    begun = true;
    if (presence) presence->come(act.actor, act.at);
    act.number = book->begin(act);
}

void SubjectSession::Doing::aim(std::string_view subject, std::string_view at) {
    const Target target{std::string(subject), std::string(at)};
    if (!std::ranges::contains(act.targets, target)) act.targets.push_back(target);
}

void SubjectSession::Doing::changed(Subject* subject, std::string_view address, std::string_view property, std::string_view kind) {
    if (fixed || made) return;
    made = true;
    act.kind = kind == "insert"   ? ActKind::insert
               : kind == "remove" ? ActKind::remove
               : kind == "move"   ? ActKind::move
               : subject && writes_text(*subject, address, property) ? ActKind::type
                                                                     : ActKind::set;
}

void SubjectSession::Doing::took(Subject& subject, const Answer::Noted& noted, std::uint64_t batch) {
    // (An undo's places are those of the batch it takes back, a redo's those of what it does again, told as it begins: its
    // way back may name whole files.)
    if (act.kind != ActKind::undo && !placed)
        for (const Answer::Noted::Change& change : noted.changes) aim(change.subject.empty() ? subject.name() : std::string_view(change.subject), change.address);
    if (!noted.changes.empty()) changed(&subject, noted.changes.front().address, noted.changes.front().property, noted.changes.front().kind);
    // One value set: from what to what, told with it, else as the way back has it.
    if (!noted.changes.empty() && noted.changes.front().kind == "set" && !noted.changes.front().before.empty()) {
        act.property = noted.changes.front().property;
        act.before = noted.changes.front().before;
        act.after = noted.changes.front().value;
    } else if (act.targets.size() <= 1 && noted.changes.size() == 1 && noted.changes.front().kind == "set") {
        act.property = noted.changes.front().property;
        act.after = noted.changes.front().value;
        if (const auto back = mlibs::json::Document::parse(noted.undo, "undo"); back && back->root().is_object())
            if (const auto value = back->root()["value"]) act.before = value.dump();
    }
    // What an undo or a discard publishes is not its own batch: it names the one it took back (`undoes`).
    if (batch != 0 && act.kind != ActKind::undo) act.batch = batch;
}

void SubjectSession::Doing::end(std::string_view code, std::string_view text) {
    if (none || (!begun && code.empty() && !worth)) return;
    begin();  // one that failed before it could run was none yet
    act.ended = now();
    if (!code.empty()) {
        act.kind = code == openas::error_code::needs_answer ? ActKind::ask : ActKind::refuse;
        act.code = std::string(code);
        act.text = std::string(text);
    }
    book->end(act);
    // An agent that changed something somewhere is there: who shows participants without their way to it (a list, a window
    // with less motion) has them where they last did something. What they pointed at within the same thing stands.
    constexpr std::array<ActKind, 6> changing{ActKind::set, ActKind::type, ActKind::insert, ActKind::move, ActKind::run, ActKind::undo};
    if (!presence || !code.empty() || act.targets.empty() || !act.actor.starts_with("agent:") || !std::ranges::contains(changing, act.kind)) return;
    const Participant* const known = presence->of(act.actor);
    if (known && known->pointer && known->pointer->target == act.targets.front()) return;
    presence->point(act.actor, Pointed{.target = act.targets.front(), .place = act.place, .time = act.time, .doing = act.operation}, act.ended);
}

std::shared_ptr<SubjectSession::Doing> SubjectSession::act_of(const Request& request, std::string_view line) const {
    if (!options_.acts->followed() || std::ranges::contains(asking, request.op)) return nullptr;
    // What is written of a review not handed over is its reviewer's: no act tells it.
    if (request.op == "annotate" && options_.annotations->making(openas::format(options_.actor))) {
        const auto id = request["id"].integer();
        const auto one = id && *id > 0 ? options_.annotations->find(static_cast<std::uint64_t>(*id)) : std::nullopt;
        if (!id || (one && one->mark && one->mark->state == MarkState::draft)) return nullptr;
    }
    auto doing = std::make_shared<Doing>();
    doing->book = options_.acts;
    doing->presence = options_.presence;
    doing->clock = options_.clock;
    Act& act = doing->act;
    act.actor = openas::short_form(options_.session ? options_.session->attribute(options_.actor) : options_.actor);
    act.operation = request.op;
    act.request = std::string(line);
    act.intent = request["intent"].text().value_or("");
    act.at = now();
    if (const auto moment = request["time"].number()) act.time = *moment;
    if (const auto place = request["place"]; place && place.is_array())
        for (std::size_t index = 0; index < std::min(place.size(), act.place.at.size()); ++index)
            if (const auto value = place[index].number(); value && std::isfinite(*value)) act.place.at[act.place.count++] = *value;

    const std::string subject = request["subject"].text().value_or(""), at = request["at"].text().value_or("");
    const auto kind = std::ranges::find(own, std::string_view(request.op), &std::pair<std::string_view, ActKind>::first);
    // What one says they are about to do (an interface's `ui.intend`): words of theirs, at the node they name.
    if (request.op.ends_with(".intend")) {
        act.kind = ActKind::say;
        act.text = request["text"].text().value_or("");
        doing->worth = !act.text.empty();
        doing->fixed = true;
        const std::string node = request["node"].text().value_or(at);
        if (!node.empty()) doing->aim(subject.empty() ? std::string_view(request.op).substr(0, request.op.find('.')) : std::string_view(subject), node);
        return doing;
    }
    if (kind != own.end()) {
        if (request.op == "claim" && request["list"].boolean().value_or(false)) return doing;  // who holds what: a reading
        act.kind = kind->second;
        doing->worth = true;
        doing->fixed = request.op != "commit" && request.op != "redo";
        // Its places as far as they are said before it runs: where a thing still is that it moves or takes out.
        if (request.op == "select" && request["at"].is_array()) {
            for (const auto& one : request["at"].items()) doing->aim(subject, one.text().value_or(""));
        } else if (request.op == "undo") {
            const std::vector<Delta> last = options_.changes->last_of(act.actor);
            if (!last.empty()) act.undoes = last.front().batch;
            for (const Delta& delta : last) doing->aim(delta.subject, delta.address);
        } else if (request.op == "redo") {
            // As what it was, where it was: the change that was taken back.
            const std::vector<Delta> again = options_.changes->last_taken_back(act.actor).changes;
            for (const Delta& delta : again) doing->aim(delta.subject, delta.address);
            if (!again.empty()) {
                const auto held = std::ranges::find(subjects_, again.front().subject, [](const Subject* each) { return each->name(); });
                doing->changed(held == subjects_.end() ? nullptr : *held, again.front().address, again.front().property, again.front().kind);
                doing->placed = true;
            }
        } else if (request.op == "commit" || request.op == "discard") {
            if (const auto pending = mine()) {
                for (const Delta& delta : pending->deltas) doing->aim(delta.subject, delta.address);
                if (request.op == "commit" && !pending->deltas.empty()) {
                    const Delta& first = pending->deltas.front();
                    const auto held = std::ranges::find(subjects_, first.subject, [](const Subject* each) { return each->name(); });
                    doing->changed(held == subjects_.end() ? nullptr : *held, first.address, first.property, first.kind);
                }
            }
        } else if (request.op == "place") {
            for (Subject* each : subjects_)
                if (each->design() && each->design()->facets().world && (subject.empty() || each->name() == subject)) {
                    if (!at.empty()) doing->aim(each->name(), at);
                    break;
                }
        } else if (request.op == "approve") {
            // An answer is given where what was asked would be done; a no is their refusal of it.
            act.text = request["answer"].text().value_or("");
            if (act.text == "no") act.kind = ActKind::refuse;
            const auto id = request["approval"].integer();
            const auto asked = id && options_.approvals ? options_.approvals->find(static_cast<std::uint64_t>(*id)) : std::nullopt;
            const auto held = std::ranges::find(subjects_, asked ? std::string_view(asked->subject) : std::string_view(), [](const Subject* each) { return each->name(); });
            if (const auto waiting = asked ? parse_request(asked->request) : std::unexpected(std::string()); waiting && held != subjects_.end())
                if (const std::string address = address_of(**held, *waiting); !address.empty()) doing->aim(asked->subject, address);
        } else if (!at.empty()) {
            doing->aim(subject, at);
        }
        if (request.op == "annotate" || request.op == "resolve") act.text = request["text"].text().value_or("");
        doing->begin();
    } else if (design_request(request.op)) {
        if (options_.actor.kind == openas::Kind::person) return nullptr;  // (as in aim_operation)
        act.kind = ActKind::look;
        // The designed subject named, or the only one there is.
        Subject* designed = nullptr;
        std::size_t count = 0;
        for (Subject* each : subjects_)
            if (each->design() && (subject.empty() || each->name() == subject)) ++count, designed = each;
        if (const std::string address = count == 1 ? address_of(*designed, request) : std::string(); !address.empty()) {
            doing->aim(designed->name(), address);
            doing->worth = true;
            doing->begin();
        }
    }
    return doing;  // a subject's operation is aimed once it is found; anything else is an act if it fails
}

void SubjectSession::aim_operation(Subject& subject, bool reads, const Request& request) const {
    if (!doing_ || inner_) return;
    // What is read in a person's name their window reads, to show it: where they look nobody is told.
    if (reads && options_.actor.kind == openas::Kind::person) return void(doing_->none = true);
    doing_->act.kind = reads ? ActKind::look : ActKind::run;  // a write is a `run` until what it changed is known
    if (const auto place = subject.design() ? subject.design()->place_of(request) : std::nullopt) doing_->act.property = place->property;
    if (const std::string address = address_of(subject, request); !address.empty()) doing_->aim(subject.name(), address);
    doing_->worth = !reads || !doing_->act.targets.empty();
}

}  // namespace meng::agent
