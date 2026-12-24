// mstudio:status — the workbench at a glance (status.cppm).
module mstudio;

import std;
import meng.agent;
import meng.agent.control;
import openas;

namespace mstudio {

using meng::agent::json_text;

namespace {

std::string name_in(std::string_view participant) { return std::string(participant.substr(participant.find(':') + 1)); }

// Where a participant is: what they point at, else where they type, else what they chose last.
const meng::agent::Target* place_in(const meng::agent::Participant& one) {
    if (one.pointer) return &one.pointer->target;
    if (one.focus) return &*one.focus;
    return one.selection.empty() ? nullptr : &one.selection.back();
}

std::string project_json(const Workbench& workbench) {
    const Layout& layout = workbench.layout();
    std::string out = std::format("{{\"name\":{}", json_text(layout.windows.empty() ? std::string() : layout.windows.front().title));
    const std::optional<Unsaved> left = workbench.unsaved();
    out += left ? std::format(",\"unsaved\":{}", left->files) : std::string(",\"unsaved\":null");
    if (left && !left->why.empty()) out += std::format(",\"why\":{}", json_text(left->why));
    return out + "}";
}

struct Activity {
    std::string who, kind, subject, at, property, words;
    bool own = false;  // the words are someone's, not an operation's name
    double since = 0;
    bool under_way = false;
};

// What goes on: what one says they are at, the newest; else what was done last, by whoever did it. A reading, a look round
// or a choice is no news.
std::optional<Activity> activity_of(const Governance& rule, const std::vector<WindowStatus::Doing>& doing, std::string_view self) {
    using enum meng::agent::ActKind;
    std::optional<Activity> out;
    if (rule.acts) {
        constexpr std::uint64_t looked_through = 32;
        const std::uint64_t last = rule.acts->last();
        for (const meng::agent::Act& act : rule.acts->read(last > looked_through ? last - looked_through : 0)) {
            if (act.kind == look || act.kind == point || act.kind == select || act.kind == hold) continue;
            // Where somebody looks, in the canvas or in an area, is no more news than that.
            // (Said why, it is what they say.)
            if (act.intent.empty() && (act.operation == "workbench.canvas.view" || act.operation == "workbench.area.state")) continue;
            // How the person themselves arranges their window is no news to them.
            if (act.intent.empty() && act.actor == self && act.operation.starts_with("workbench.")) continue;
            const meng::agent::Target target = act.targets.empty() ? meng::agent::Target{} : act.targets.front();
            const bool answered = act.kind == ask || act.kind == refuse;
            out = Activity{.who = act.actor, .kind = std::string(meng::agent::act_kind_name(act.kind)), .subject = target.subject, .at = target.at, .property = act.property,
                           .words = !act.intent.empty() ? act.intent : act.text.empty() || answered ? act.operation : act.text,  // (what was said to its asker is theirs)
                           .own = !act.intent.empty() || (!act.text.empty() && !answered),
                           .since = act.at, .under_way = act.ended < 0};
        }
    }
    for (const WindowStatus::Doing& one : doing)
        if (!out || (one.under_way && !out->under_way) || (one.under_way == out->under_way && one.since >= out->since))
            out = Activity{.who = one.participant, .kind = "say", .subject = {}, .at = one.at, .property = {}, .words = one.words, .own = true, .since = one.since, .under_way = one.under_way};
    return out;
}

std::string activity_json(const std::optional<Activity>& now, std::size_t number) {
    if (!now) return "null";
    return std::format(R"({{"who":{},"name":{},"number":{},"kind":{},"subject":{},"at":{},"property":{},"words":{},"own":{},"since":{:.2f},"under_way":{}}})", json_text(now->who), json_text(name_in(now->who)), number, json_text(now->kind),
                       json_text(now->subject), json_text(now->at), json_text(now->property), json_text(now->words), now->own, now->since, now->under_way);
}

std::string people_json(const Governance& rule, std::string_view self, std::size_t& waiting) {
    std::string out = "[";
    waiting = 0;
    const std::vector<meng::agent::Approval> asked = rule.approvals ? rule.approvals->list({}, true) : std::vector<meng::agent::Approval>{};
    if (rule.presence)
        for (const meng::agent::Participant& one : rule.presence->all()) {
            if (one.actor == self) continue;
            const auto actor = openas::parse(one.actor);
            const bool person = actor && actor->kind == openas::Kind::person;
            const auto theirs = static_cast<std::size_t>(std::ranges::count_if(asked, [&](const meng::agent::Approval& each) { return openas::short_form(each.actor) == one.actor; }));
            const meng::agent::Target* const place = place_in(one);
            const std::uint64_t read_to = rule.acts ? rule.acts->read_to() : 0;
            const std::vector<meng::agent::Act> later = rule.acts ? rule.acts->read(read_to, one.actor) : std::vector<meng::agent::Act>{};
            const auto unread = std::ranges::count(later, meng::agent::ActKind::say, &meng::agent::Act::kind);
            out += std::format(R"({}{{"participant":{},"name":{},"number":{},"person":{},"subject":{},"at":{},"level":{},"waiting":{},"unread":{},"since":{:.2f}}})", out.size() > 1 ? "," : "", json_text(one.actor),
                               json_text(name_in(one.actor)), rule.presence->number(one.actor), person, json_text(place ? place->subject : std::string()), json_text(place ? place->at : std::string()),
                               person || !rule.levels || !actor ? std::string("null") : json_text(meng::agent::control::level_name(rule.levels->of(*actor))), theirs, unread,
                               std::max({one.came, one.pointed, one.focused, one.selected}));
        }
    waiting = asked.size();
    return out + "]";
}

// The person's review of a design: the one they are making, its marks so far; the one they left with marks, not handed
// over; else the last they handed over that has a mark not closed yet, how many are done and how many ask back.
std::string review_json(const Governance& rule, std::string_view self) {
    if (!rule.annotations) return "null";
    const auto theirs = [&](const meng::agent::Review& one) { return meng::agent::participant_of(one.by) == self; };
    const std::vector<meng::agent::Annotation> all = rule.annotations->read({});
    for (const meng::agent::Review& review : rule.annotations->reviews() | std::views::reverse) {
        if (!theirs(review)) continue;
        using enum meng::agent::MarkState;
        std::size_t marks = 0, finished = 0, asks = 0, left_open = 0;
        for (const meng::agent::Annotation& one : all) {
            if (!one.mark || one.mark->review != review.id) continue;
            ++marks, finished += one.mark->state == done || one.mark->state == closed, asks += one.mark->state == asked, left_open += one.mark->state != closed;
        }
        const bool making = review.state == meng::agent::ReviewState::making;
        if (!making && left_open == 0) continue;
        return std::format(R"({{"making":{},"left":{},"marks":{},"done":{},"asked":{}}})", making, review.state == meng::agent::ReviewState::left, marks, finished, asks);
    }
    return "null";
}

std::string plugins_json(Workbench& workbench) {
    std::size_t active = 0, failed = 0;
    std::string all;
    for (const PluginEntry* one : workbench.plugins().plugins()) {
        const bool wrong = one->state == PluginState::failed || one->state == PluginState::refused || (one->service && one->service->state == ServiceState::given_up);
        active += one->state == PluginState::active, failed += wrong;
        all += std::format(R"({}{{"name":{},"summary":{},"state":{})", all.empty() ? "" : ",", json_text(one->manifest.name), json_text(one->manifest.summary), json_text(wrong ? std::string_view("failed") : state_name(one->state)));
        if (!one->why.empty()) all += std::format(",\"why\":{}", json_text(one->why));
        if (one->usage.calls) all += std::format(",\"calls\":{},\"longest_ms\":{:.1f}", one->usage.calls, one->usage.longest * 1000);
        all += "}";
    }
    return std::format(R"({{"active":{},"failed":{},"all":[{}]}})", active, failed, all);
}

}  // namespace

std::string status_of(Workbench& workbench, std::string_view self) {
    const Governance& rule = workbench.governance();
    std::size_t waiting = 0;
    const std::string people = people_json(rule, self, waiting);
    const WindowStatus window = workbench.window_status().value_or(WindowStatus{.runs = "null", .doing = {}});
    const std::optional<Activity> now = activity_of(rule, window.doing, self);
    std::string out = std::format(R"({{"project":{},"activity":{},"people":{},"waiting":{},"review":{},"level":{},"plugins":{},"window":{})", project_json(workbench), activity_json(now, now && rule.presence && meng::agent::participant_of(now->who) != self ? rule.presence->number(now->who) : 0),  // (one's own takes no colour)
                                 
                                  people, waiting, review_json(rule, self), rule.levels ? json_text(meng::agent::control::level_name(rule.levels->level)) : std::string("null"), plugins_json(workbench), window.runs);
    for (const auto& [member, json] : workbench.status_told()) out += std::format(",{}:{}", json_text(member), json);
    return out + "}";
}

}  // namespace mstudio
