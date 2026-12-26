import std;
import meng.agent.control;
import mcpplibs.mtest;

using namespace meng::agent::control;
using namespace mcpplibs::mtest;

UTest cases{"control.policy", [] {
    const openas::Actor actor{openas::Kind::agent, "tester", {}};

    "profile presets are typed separately from effect caps"_test = [] {
        expect(mode_for_profile("dev") == Mode::development);
        for (std::string_view profile : {"release", "sanitize", "custom", "", "Dev"})
            expect(mode_for_profile(profile) == Mode::dual_user);
        expect(parse_mode("development") == Mode::development);
        expect(parse_mode("dual-user") == Mode::dual_user);
        expect(!parse_cap("development") && !parse_cap("dual-user"));
    };

    "only a host-created session receives the development owner grant"_test = [&] {
        Access access;
        access.set_policy({.mode = Mode::development, .source = "test-dev-provider"});
        auto session = access.open_session();
        expect(access.effective(session.get()).development_grant);
        expect(access.decide("mail.send", openas::Effect::external, false, actor) == openas::Decision::ask);
        expect(access.decide("mail.send", openas::Effect::external, false, actor, session.get()) == openas::Decision::run);
        const auto delegated = session->attribute({openas::Kind::person, "owner", {"person:forged"}});
        expect(delegated.kind == openas::Kind::agent);
        expect(delegated.via.size() == 1 && delegated.via.front() == session->owner());
        expect(access.decide("mail.send", openas::Effect::external, false, delegated) == openas::Decision::ask) << "a forged or replayed delegation string is not a session handle";
        expect(access.decide("permission.confirm", openas::Effect::read, true, delegated, session.get()) == openas::Decision::refuse) << "development does not manufacture the person's physical presence "
              "(S-10)";
        Access another;
        another.set_policy({.mode = Mode::development});
        expect(another.decide("mail.send", openas::Effect::external, false, actor, session.get()) == openas::Decision::refuse);
        expect(!another.revoke_session(*session));
    };

    "developer user and session restrictions intersect without widening"_test = [&] {
        Access access;
        Policy policy{.mode = Mode::development};
        policy.developer.cap = openas::Cap{openas::Effect::irreversible};
        policy.developer.operations = std::vector<std::string>{"invoke", "input", "read.*"};
        policy.user.cap = openas::Cap{openas::Effect::reversible};
        policy.user.input = false;
        policy.user.operations = std::vector<std::string>{"invoke", "input"};
        access.set_policy(policy);
        Restrictions limits;
        limits.cap = openas::Cap{openas::Effect::external};
        limits.input = true;
        limits.operations = std::vector<std::string>{"invoke", "input", "snapshot"};
        auto session = access.open_session(limits);
        auto state = access.effective(session.get());
        expect(cap_name(state.cap) == "reversible");
        expect(state.allows("invoke") && !state.allows("input") && !state.allows("snapshot"));
        expect(access.decide("task.change", openas::Effect::reversible, false, actor, session.get(), "invoke") == openas::Decision::run);
        expect(access.decide("file.delete", openas::Effect::irreversible, false, actor, session.get(), "invoke") == openas::Decision::refuse);
        expect(access.decide("task.read", openas::Effect::read, false, actor, session.get(), "snapshot") == openas::Decision::refuse);
    };

    "dual-user mode and disabled layers cannot be widened by a session"_test = [&] {
        Access access;
        access.set_policy({.mode = Mode::dual_user});
        Restrictions request;
        request.mode = Mode::development;
        request.enabled = true;
        auto session = access.open_session(request);
        expect(!access.effective(session.get()).development_grant);
        expect(access.decide("file.write", openas::Effect::external, false, actor, session.get()) == openas::Decision::ask);
        Policy policy{.mode = Mode::development};
        policy.developer.enabled = false;
        access.set_policy(policy);
        auto disabled = access.open_session(request);
        expect(!access.effective(disabled.get()).enabled);
        expect(access.decide("data.read", openas::Effect::read, false, actor, disabled.get()) == openas::Decision::refuse);
        policy.developer.enabled = true;
        policy.user.mode = Mode::dual_user;
        access.set_policy(policy);
        expect(access.effective(session.get()).mode == Mode::dual_user);
    };

    "revocation does not silently create a replacement development grant"_test = [&] {
        Access access;
        access.set_policy({.mode = Mode::development});
        auto session = access.open_session();
        expect(access.decide("file.write", openas::Effect::external, false, actor, session.get()) == openas::Decision::run);
        access.revoke_all();
        expect(!access.effective(session.get()).development_grant);
        expect(access.decide("file.write", openas::Effect::external, false, actor, session.get()) == openas::Decision::ask);
        expect(access.decide("data.read", openas::Effect::read, false, actor, session.get()) == openas::Decision::run);
        expect(access.revoke_session(*session));
        expect(!access.revoke_session(*session));
        expect(access.decide("data.read", openas::Effect::read, false, actor, session.get()) == openas::Decision::refuse);
        auto fresh = access.open_session();
        expect(access.decide("file.write", openas::Effect::external, false, actor, fresh.get()) == openas::Decision::run) << "only another trusted C++ session creation issues a fresh grant";
    };

    "an explicit empty operation list denies all operations"_test = [&] {
        Access access;
        Restrictions limits;
        limits.operations = std::vector<std::string>{};
        auto session = access.open_session(limits);
        expect(!access.effective(session.get()).allows("snapshot"));
        expect(access.decide("data.read", openas::Effect::read, false, actor, session.get(), "snapshot") == openas::Decision::refuse);
    };
    "omitting the operation uses the verb name instead of bypassing the filter"_test = [&] {
        Access access(policy_for_profile("dev"));
        auto session = access.open_session({.operations = std::vector<std::string>{"animation.capture"}});
        expect(access.decide("animation.capture", openas::Effect::read, false, actor, session.get()) == openas::Decision::run);
        expect(access.decide("animation.seek", openas::Effect::reversible, false, actor, session.get()) == openas::Decision::refuse);
    };

    "exclusions take out what the other patterns let in; a suffix pattern matches a dotted tail"_test = [&] {
        Access access;
        auto session = access.open_session({.operations = std::vector<std::string>{"design.*", "!design.history.merge"}});
        const auto state = access.effective(session.get());
        expect(state.allows("design.edit") && !state.allows("design.history.merge") && !state.allows("ui.click"));
        auto all_but = access.open_session({.operations = std::vector<std::string>{"!*.history.merge"}});
        const auto rest = access.effective(all_but.get());
        expect(rest.allows("ui.click") && !rest.allows("design.history.merge") && !rest.allows("matter.history.merge") && rest.allows("history.merge"))
            << "exclusions alone let in everything else; `*.history.merge` needs a dotted head";
    };

    "the four levels: names, presets, and the policy@1 snapshot read and written back the same"_test = [&] {
        for (const std::string_view name : {"observe", "propose", "edit", "open"}) expect(parse_level(name) && level_name(*parse_level(name)) == name);
        expect(!parse_level("development"));
        const std::vector<std::string> merges{std::string(default_merges)};
        expect(policy_of(Level::open, merges).mode == Mode::development && policy_of(Level::edit, merges).mode == Mode::dual_user);
        expect(restrictions_of(Level::observe, merges).cap == openas::Cap{openas::Effect::read});
        const auto propose = restrictions_of(Level::propose, merges);
        expect(propose.cap == openas::Cap{openas::Effect::reversible} && !propose.operations && propose.asks && propose.asks->front() == "*.history.merge");
        const std::string text = R"({"$format":"policy@1","policy":{"level":"propose","agents":{"agent:helper":"observe","agent:lead":"open"},"merges":["design.history.merge"]}})";
        const auto levels = read_levels(text);
        expect(fatal(levels.has_value())) << (levels ? std::string() : levels.error());
        expect(levels->of({openas::Kind::agent, "helper", {}}) == Level::observe && levels->of({openas::Kind::agent, "other", {}}) == Level::propose);
        expect(levels->of({openas::Kind::agent, "lead", {"person:ana"}}) == Level::open) << "a delegate by its own name";
        expect(write_levels(*levels) == text) << write_levels(*levels);
        const auto wrong = read_levels(R"({"$format":"policy@1","policy":{"level":"full"}})");
        expect(!wrong && wrong.error().contains("/policy/level") && wrong.error().contains("observe, propose, edit, open"));
        const auto typo = read_levels(R"({"$format":"policy@1","policy":{"levle":"edit"}})");
        expect(!typo && typo.error().contains("/policy/levle"));
    };

    "a decision's basis names the layer, the grant, or the cap and the mode"_test = [&] {
        Access access(policy_of(Level::propose, std::vector<std::string>{"design.history.merge"}));
        auto merged = access.decide_with_basis("design.history.merge", openas::Effect::reversible, false, actor);
        expect(merged.decision == openas::Decision::ask && merged.basis.contains("user layer asks")) << merged.basis;
        // A grant given for the merge lets it run.
        access.give({actor, openas::Effect::reversible, {"design.history.merge"}});
        expect(access.decide_with_basis("design.history.merge", openas::Effect::reversible, false, actor).decision == openas::Decision::run);
        auto beyond = access.decide_with_basis("file.delete", openas::Effect::irreversible, false, actor);
        expect(beyond.decision == openas::Decision::refuse && beyond.basis.contains("beyond the cap reversible")) << beyond.basis;
        access.give({actor, openas::Effect::reversible, {"design.*"}});
        auto granted = access.decide_with_basis("design.edit", openas::Effect::reversible, false, actor);
        expect(granted.decision == openas::Decision::run && granted.basis.contains("the grant 2 (agent:tester=reversible@design.*)")) << granted.basis;
        expect(access.decide("design.edit", openas::Effect::reversible, false, actor) == granted.decision) << "one path: decide is the same decision";
    };

    // The plan's MK6: a grant's places, end and budget (openas 0.2.3–0.2.5) decided where the system tells them, and
    // a session opened on a grant refused outside it.
    "a session opened on a grant runs within its places unasked and is refused elsewhere, or where it cannot tell"_test = [&] {
        Access access(policy_of(Level::edit, std::vector<std::string>{}));
        const auto grant = openas::parse_grant("agent:tester=irreversible@poster.*#poster/sky,poster/ground/house");
        expect(fatal(grant.has_value()));
        access.give(*grant);
        const auto session = access.open_session(restrictions_of(*grant));
        const auto inside = access.decide_with_basis("poster.remove", openas::Effect::irreversible, false, actor, session.get(), {}, "poster/sky/sun");
        expect(inside.decision == openas::Decision::run && inside.grant == 1) << inside.basis;
        const auto outside = access.decide_with_basis("poster.remove", openas::Effect::irreversible, false, actor, session.get(), {}, "poster/skyline");
        expect(outside.decision == openas::Decision::refuse && outside.basis.contains("places (poster/sky, poster/ground/house) do not hold `poster/skyline`")) << outside.basis;
        const auto untold = access.decide_with_basis("poster.set", openas::Effect::reversible, false, actor, session.get());
        expect(untold.decision == openas::Decision::refuse && untold.basis.contains("cannot be told")) << untold.basis;
        expect(access.decide("poster.set", openas::Effect::read, false, actor, session.get(), {}, "poster") == openas::Decision::refuse) << "a reading above its places too";
        expect(access.decide("notes.read", openas::Effect::read, false, actor, session.get(), {}, "poster/sky") == openas::Decision::refuse) << "its operations alone";
        // Without the session, the grant alone: outside its places it does not hold, and the request asks.
        const auto asked = access.decide_with_basis("poster.remove", openas::Effect::irreversible, false, actor, nullptr, {}, "poster/skyline");
        expect(asked.decision == openas::Decision::ask && asked.basis.contains("the grant 1 is not at `poster/skyline`")) << asked.basis;
    };

    "a grant's and a layer's end: decided on the access's clock"_test = [&] {
        Access access(policy_of(Level::edit, std::vector<std::string>{}));
        std::chrono::sys_seconds now = std::chrono::sys_days{std::chrono::year{2026} / std::chrono::December / 22} + std::chrono::hours{8};
        access.set_clock([&] { return now; });
        const auto grant = openas::parse_grant("agent:tester=irreversible@notes.*|until=2026-12-22T09:00:00Z");
        expect(fatal(grant.has_value()));
        access.give(*grant);
        const auto session = access.open_session(restrictions_of(*grant));
        expect(access.decide("notes.delete", openas::Effect::irreversible, false, actor, session.get()) == openas::Decision::run);
        now += std::chrono::hours{1};
        const auto ended = access.decide_with_basis("notes.delete", openas::Effect::irreversible, false, actor, session.get());
        expect(ended.decision == openas::Decision::refuse && ended.basis.contains("session layer ended at 2026-12-22T09:00:00Z")) << ended.basis;
        const auto alone = access.decide_with_basis("notes.delete", openas::Effect::irreversible, false, actor);
        expect(alone.decision == openas::Decision::ask && alone.basis.contains("the grant 1 ended at 2026-12-22T09:00:00Z")) << alone.basis;
    };

    "budgets: a grant's runs and a layer's are spent by what runs, and refuse or ask after"_test = [&] {
        Access access(policy_of(Level::edit, std::vector<std::string>{}));
        const auto grant = openas::parse_grant("agent:tester=irreversible@notes.*|runs=2");
        expect(fatal(grant.has_value()));
        access.give(*grant);
        Restrictions layer = restrictions_of(*grant);
        layer.budgets.push_back({.operations = {"notes.render"}, .runs = 1});
        const auto session = access.open_session(layer);
        for (int run = 0; run < 2; ++run) {
            const auto decided = access.decide_with_basis("notes.delete", openas::Effect::irreversible, false, actor, session.get());
            expect(decided.decision == openas::Decision::run && decided.grant == 1) << decided.basis;
            access.spend("notes.delete", decided, session.get());
        }
        const auto spent = access.decide_with_basis("notes.delete", openas::Effect::irreversible, false, actor, session.get());
        expect(spent.decision == openas::Decision::refuse && spent.basis.contains("session layer's budget of 2 for notes.* is spent")) << spent.basis;
        expect(access.given().front().ran == 2u);
        const auto alone = access.decide_with_basis("notes.delete", openas::Effect::irreversible, false, actor);
        expect(alone.decision == openas::Decision::ask && alone.basis.contains("the grant 1 has let its 2 runs")) << alone.basis;
        // A budget of its own operations: renders, counted apart.
        const auto other = access.open_session({.budgets = {{.operations = {"notes.render"}, .runs = 1}}});
        const auto render = access.decide_with_basis("notes.render", openas::Effect::read, false, actor, other.get());
        expect(render.decision == openas::Decision::run);
        access.spend("notes.render", render, other.get());
        expect(access.decide("notes.render", openas::Effect::read, false, actor, other.get()) == openas::Decision::refuse);
        expect(access.decide("notes.read", openas::Effect::read, false, actor, other.get()) == openas::Decision::run) << "another operation, not in that budget";
    };

    // The plan's MK7: an approver answers in the person's stead (openas 0.2.6), within its approval and its budget.
    "an approval names who may answer for whom; never one's own, and its budget counts answers"_test = [&] {
        Access access(policy_of(Level::edit, std::vector<std::string>{}));
        const openas::Actor writer{openas::Kind::agent, "writer", {}}, reviewer{openas::Kind::agent, "reviewer", {}};
        const auto approval = openas::parse_grant("agent:reviewer=irreversible@notes.*#notes/drafts|answers=agent:writer|runs=1");
        expect(fatal(approval.has_value()));
        access.give(*approval);
        expect(access.decide("notes.delete", openas::Effect::irreversible, false, reviewer, nullptr, {}, "notes/drafts/a") == openas::Decision::ask) << "an approval lets nothing run";
        const auto answers = access.approval_for("notes.delete", openas::Effect::irreversible, writer, reviewer, "notes/drafts/a");
        expect(fatal(answers.has_value()));
        expect(answers->grant == 1 && answers->basis.contains("the approval 1 (agent:reviewer=irreversible@notes.*#notes/drafts|")) << answers->basis;
        expect(!access.approval_for("notes.delete", openas::Effect::irreversible, writer, reviewer, "notes/published")) << "not at its places";
        expect(!access.approval_for("notes.delete", openas::Effect::irreversible, reviewer, reviewer, "notes/drafts/a")) << "never its own";
        expect(!access.approval_for("notes.delete", openas::Effect::irreversible, {openas::Kind::agent, "other", {}}, reviewer, "notes/drafts/a")) << "for the writer alone";
        access.spend(*answers);
        expect(!access.approval_for("notes.delete", openas::Effect::irreversible, writer, reviewer, "notes/drafts/a")) << "its one answer given";
    };
}};
