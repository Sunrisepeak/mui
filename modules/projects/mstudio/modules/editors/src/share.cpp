// mstudio.editors: the workbench shared with other machines (editors.cppm; the plan 2026-12-21's CO1).
module mstudio.editors;

import std;
import meng.agent;
import meng.agent.remote;

namespace mstudio::editors {

std::expected<std::unique_ptr<meng::agent::remote::Authority>, std::string> authority_for(Studio& studio, meng::agent::remote::AuthorityOptions options) {
    const Governance& rule = studio.workbench().governance();
    if (!rule.access) return std::unexpected("the workbench governs no agents yet: attach it to its runtime first (its access decides each participant's requests)");
    // The same books as the person's: a participant's facts, changes, claims and approvals are the workbench's.
    options.access = rule.access;
    options.levels = rule.levels;
    options.facts = rule.facts;
    options.changes = rule.changes;
    options.claims = rule.claims;
    options.approvals = rule.approvals;
    options.clock = rule.clock;
    options.presence = rule.presence;
    options.acts = rule.acts;
    auto started = meng::agent::remote::Authority::start(studio.subjects(), std::move(options));
    if (!started) return std::unexpected(std::move(started.error()));
    studio.add_subject(&(*started)->subject());
    return started;
}

}  // namespace mstudio::editors
