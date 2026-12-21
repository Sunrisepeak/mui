// meng.agent:approvals (approvals.cppm).
module meng.agent;

import std;
import openas;

namespace meng::agent {

std::string_view state_name(Approval::State state) noexcept {
    switch (state) {
    case Approval::State::waiting: return "waiting";
    case Approval::State::granted: return "granted";
    case Approval::State::refused: return "refused";
    case Approval::State::used: return "used";
    }
    return "waiting";
}

std::string json_of(const Approval& approval) {
    return std::format(R"({{"approval":{},"subject":{},"operation":{},"effect":{},"by":{},"basis":{},"state":{},"scope":{},"answered_by":{},"through":{},"request":{}}})",
                       approval.id, json_text(approval.subject), json_text(approval.operation), json_text(openas::name(approval.effect)),
                       json_text(openas::short_form(approval.actor)), json_text(approval.basis), json_text(state_name(approval.state)), json_text(approval.scope),
                       json_text(approval.by), approval.through.empty() ? std::string("null") : json_text(approval.through),
                       approval.request.empty() ? std::string("null") : approval.request);
}

std::uint64_t Approvals::ask(Approval approval) {
    approval.id = ++last_;
    approval.state = Approval::State::waiting;
    kept_.push_back(std::move(approval));
    if (kept_.size() > 1024) kept_.pop_front();
    return last_;
}

std::vector<Approval> Approvals::list(std::string_view actor, bool waiting) const {
    std::vector<Approval> out;
    for (const Approval& approval : kept_)
        if ((actor.empty() || openas::short_form(approval.actor) == actor) && (!waiting || approval.state == Approval::State::waiting)) out.push_back(approval);
    return out;
}

std::optional<Approval> Approvals::find(std::uint64_t id) const {
    const auto found = std::ranges::find(kept_, id, &Approval::id);
    return found == kept_.end() ? std::nullopt : std::optional(*found);
}

std::expected<Approval, std::string> Approvals::answer(std::uint64_t id, bool yes, std::string_view scope, std::string_view by, std::string_view through) {
    const auto found = std::ranges::find(kept_, id, &Approval::id);
    if (found == kept_.end()) return std::unexpected(std::format("no approval {} here (ask `approvals`)", id));
    if (found->state != Approval::State::waiting) return std::unexpected(std::format("approval {} is {} already", id, state_name(found->state)));
    found->state = yes ? Approval::State::granted : Approval::State::refused;
    found->scope = yes ? std::string(scope.empty() ? "once" : scope) : std::string();
    found->by = std::string(by);
    found->through = std::string(through);
    if (yes && found->scope != "once") standing_.insert_or_assign({openas::short_form(found->actor), found->operation}, *found);
    return *found;
}

std::optional<Approval> Approvals::admits(std::optional<std::uint64_t> id, std::string_view actor, std::string_view operation) {
    if (const auto standing = standing_.find({std::string(actor), std::string(operation)}); standing != standing_.end()) return standing->second;
    if (!id) return std::nullopt;
    const auto found = std::ranges::find(kept_, *id, &Approval::id);
    if (found == kept_.end() || found->state != Approval::State::granted || openas::short_form(found->actor) != actor || found->operation != operation) return std::nullopt;
    const Approval used = *found;
    if (found->scope == "once") found->state = Approval::State::used;
    return used;
}

void Approvals::stop(std::string_view by) {
    standing_.clear();
    for (Approval& approval : kept_)
        if (approval.state == Approval::State::waiting) {
            approval.state = Approval::State::refused;
            approval.by = std::string(by);
        }
}

}  // namespace meng::agent
