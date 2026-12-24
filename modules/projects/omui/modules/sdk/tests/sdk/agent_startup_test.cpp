import std;
import omui;
import mcpplibs.mtest;
import mcpplibs.os;
import mcpplibs.cmdline;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {
int exit_of(const std::vector<Value>& reply) {
    return reply.empty() || !reply.back().get("exitCode") ? -100 : static_cast<int>(reply.back().get("exitCode")->as_int());
}
std::vector<Value> talk(agent::Protocol& protocol, std::string_view request) {
    std::vector<Value> reply;
    protocol.request(request, [&](std::string_view line) { reply.push_back(parse_json(line).value()); });
    return reply;
}
RunOptions headless() {
    RunOptions options;
    options.headless = true;
    options.frames = 1;
    options.level = 0;
    return options;
}
} // namespace

static UTest cases{"sdk.agent_startup", [] {
    "the actual mcpp profile selects the automatic startup policy before setup"_test = [] {
        const auto profile = application_build_profile();
        expect(!profile.empty()) << "this is generated build metadata, not a runtime environment fallback";
        const auto external = mcpplibs::os::env::get("OMUI_EXPECT_BUILD_PROFILE");
        const std::string_view expected_profile = external && !external->empty() ? std::string_view(*external) : profile;
        std::println("    SDK profile: actual={}, external expectation={}", profile, external.value_or("<unset>"));
        if (external && !external->empty())
            expect(profile == *external) << std::format("generated profile `{}` must match external build expectation `{}`", profile, *external);
        // An independent test oracle: do not derive the expected mode using
        // the same production helper that resolves the Runtime's preset.
        const auto expected = expected_profile == "dev" ? AgentMode::development : AgentMode::dual_user;
        int sent = 0;
        bool setup = false;
        AppSpec app;
        app.id = "policy-profile-cts";
        app.verbs.push_back({{.name = "mail.send", .effect = Effect::external, .answer = "send"}, [&](const Value&) -> VerbResult {
                                 ++sent;
                                 return Value{};
                             }});
        app.setup = [&](Runtime& rt) {
            setup = true;
            expect(rt.agent_access_binding() != nullptr);
            const auto actual = rt.agent_access().effective().mode;
            std::println("    SDK automatic policy: actual profile={}, mode={}; expected profile={}, mode={}", profile,
                agent_mode_name(actual), expected_profile, agent_mode_name(expected));
            expect(actual == expected);
            agent::Protocol protocol(rt);
            const auto reply = talk(protocol, R"({"op":"invoke","verb":"mail.send"})");
            std::println("    SDK default external request: actual exit={}, expected exit={}", exit_of(reply),
                expected == AgentMode::development ? 0 : 2);
            expect(exit_of(reply) == (expected == AgentMode::development ? 0 : 2));
            const auto description = talk(protocol, R"({"op":"describe"})");
            const auto* policy = description.front().get("data")->get("agent_policy");
            expect(policy->get("mode")->as_string() == agent_mode_name(expected));
            expect(policy->get("source")->as_string() == std::format("profile:{}", expected_profile));
            expect(policy->get("development_grant")->as_bool() == (expected == AgentMode::development));
        };
        expect(run(std::move(app), headless()) == 0);
        expect(setup && sent == (expected == AgentMode::development ? 1 : 0));
    };

    "explicit deployment mode and all narrowing layers survive actual startup"_test = [] {
        AppSpec app;
        app.id = "policy-layers-cts";
        app.agent_mode = AgentMode::development;
        app.agent_developer.cap = openas::Cap{openas::Effect::irreversible};
        app.agent_user.cap = openas::Cap{openas::Effect::read};
        app.agent_user.input = false;
        int sent = 0;
        app.verbs.push_back({{.name = "mail.send", .effect = Effect::external, .answer = "send"}, [&](const Value&) -> VerbResult {
                                 ++sent;
                                 return Value{};
                             }});
        app.setup = [&](Runtime& rt) {
            agent::Protocol protocol(rt, {.input = true});
            expect(exit_of(talk(protocol, R"({"op":"invoke","verb":"mail.send","answer":"send"})")) == 1);
            expect(exit_of(talk(protocol, R"({"op":"input","events":[{"type":"text","text":"x"}]})")) == 1);
            const auto state = rt.agent_access().effective();
            expect(state.mode == AgentMode::development && cap_name(state.cap) == "read" && !state.input);
        };
        expect(run(std::move(app), headless()) == 0 && sent == 0);
    };

    "a page's switches, from its address, say what a command line's would"_test = [] {
        const std::array<std::string, 4> switches{"dark", "gpu", "dev", "serve"};
        const std::array<std::string_view, 1> more{"dev"};
        std::vector<std::string_view> given;
        const auto options = page_switches(switches, more, given);
        const std::array<std::string_view, 3> words{"--dark", "--gpu", "--serve"};
        const auto parsed = RunOptions::parse(words);
        expect(options && parsed);
        if (!options || !parsed) return;
        expect(options->dark && options->gpu == parsed->gpu && options->serve && options->headless && options->level == parsed->level && options->agent);
        expect(given.size() == 1u && given.front() == "dev");
        const std::array<std::string, 1> valued{"frames"};
        const auto no = page_switches(valued, {}, given);
        expect(!no && no.error() == 2) << "a switch with a value is no page's";
        expect(shown_switches().empty()) << "off the Web there is no page's address";
    };

    "trusted startup options override the preset without changing caps or developer limits"_test = [] {
        const std::array<std::string_view, 2> args{"--agent-mode", "dual-user"};
        auto options = RunOptions::parse(args);
        expect(options && options->agent_mode == AgentMode::dual_user);
        const std::array<std::string_view, 2> invalid{"--agent-mode", "external"};
        expect(!RunOptions::parse(invalid));
        AppSpec app;
        app.agent_mode = AgentMode::development;
        app.agent_developer.cap = openas::Cap{openas::Effect::read};
        auto policy = application_agent_policy(app, options->agent_mode);
        expect(policy && policy->mode == AgentMode::dual_user && policy->developer.cap.has_value());
        app.agent = "development";
        expect(!application_agent_policy(app)) << "deployment mode cannot be smuggled into the effect-cap parser";
    };

    "a tool's command line answers --agent-skill-doc from its tree and parses its own switches beside RunOptions' (D-324)"_test = [] {
        const auto line = [] {
            mcpplibs::cmdline::App app("probe");
            (void)app.option(mcpplibs::cmdline::Option("rate").takes_value().value_name("N").help("pieces a second"));
            return app;
        };
        std::array<char*, 2> sheet{const_cast<char*>("probe"), const_cast<char*>("--agent-skill-doc")};
        const auto answered = tool_command_line(line(), 2, sheet.data());
        expect(!answered && eq(answered.error(), 0)) << "the sheet said, nothing left to run";
        std::array<char*, 4> given{const_cast<char*>("probe"), const_cast<char*>("--rate"), const_cast<char*>("3"), const_cast<char*>("--headless")};
        const auto parsed = tool_command_line(line(), 4, given.data());
        expect(fatal(parsed.has_value()));
        expect(parsed->args.value("rate") == std::optional<std::string>("3") && parsed->options.headless) << "its own switch and RunOptions' alike";
    };

    "two SDK startups preserve isolated instances and leave the legacy fallback unchanged"_test = [] {
        const auto global_cap = agent_access().cap();
        std::shared_ptr<AgentAccess> first;
        std::shared_ptr<const AgentSession> session;
        AppSpec a;
        a.agent_mode = AgentMode::development;
        a.setup = [&](Runtime& rt) {
            first = rt.agent_access_binding();
            session = first->open_session();
        };
        expect(run(std::move(a), headless()) == 0);
        AppSpec b;
        b.agent = "none";
        b.agent_mode = AgentMode::dual_user;
        b.setup = [&](Runtime& rt) { expect(rt.agent_access_binding() != first && cap_name(rt.agent_access().cap()) == "none"); };
        expect(run(std::move(b), headless()) == 0);
        expect(first && session &&
              first->decide("mail.send", Effect::external, false, {"agent", "tester", {}}, session.get()) == openas::Decision::run);
        expect(cap_name(agent_access().cap()) == cap_name(global_cap));
    };

    "no-agent startup disables execution while retaining an explanation"_test = [] {
        AppSpec app;
        app.agent_mode = AgentMode::development;
        app.setup = [&](Runtime& rt) {
            agent::Protocol p(rt);
            expect(exit_of(talk(p, R"({"op":"snapshot"})")) == 1);
            const auto d = talk(p, R"({"op":"describe"})");
            expect(exit_of(d) == 0 && !d.front().get("data")->get("agent_policy")->get("enabled")->as_bool());
        };
        auto options = headless();
        options.agent = false;
        expect(run(std::move(app), options) == 0);
    };
}};
