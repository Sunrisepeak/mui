module meng.agent.control;

import std;
import openas;
import mlibs.log;
import mlibs.trace;

namespace meng::agent::control {

bool covers(std::string_view pattern, std::string_view name) noexcept {
    return pattern == "*" || pattern == name || (pattern.ends_with(".*") && name.starts_with(pattern.substr(0, pattern.size() - 1))) ||
           (pattern.starts_with("*.") && name.size() > pattern.size() - 1 && name.ends_with(pattern.substr(1)));
}

bool lets_in(const std::vector<std::string>& patterns, std::string_view operation) {
    if (patterns.empty()) return false;
    bool includes = false, included = false;
    for (const std::string& pattern : patterns) {
        if (pattern.starts_with('!')) {
            if (covers(std::string_view(pattern).substr(1), operation)) return false;
        } else {
            includes = true;
            included = included || covers(pattern, operation);
        }
    }
    return included || !includes;
}

namespace {
constexpr mlibs::log::Log policy_log{"agent"};
constexpr std::array<std::string_view, 3> layer_names{"developer", "user", "session"};
openas::Cap intersect(openas::Cap a, openas::Cap b) {
    return a.effect && b.effect ? openas::Cap{std::min(*a.effect, *b.effect)} : openas::Cap::none();
}
void restrict(PolicyState& state, const Restrictions& layer) {
    if (layer.cap) state.cap = intersect(state.cap, *layer.cap);
    if (layer.enabled) state.enabled &= *layer.enabled;
    if (layer.input) state.input &= *layer.input;
    if (layer.mode == Mode::dual_user) state.mode = Mode::dual_user;
}
} // namespace
std::optional<openas::Cap> parse_cap(std::string_view text) noexcept {
    if (text == "none") return openas::Cap::none();
    if (auto e = openas::parse_effect(text)) return openas::Cap{*e};
    return std::nullopt;
}
std::string cap_name(const openas::Cap& cap) { return cap.effect ? std::string(openas::name(*cap.effect)) : std::string("none"); }
std::optional<Mode> parse_mode(std::string_view text) noexcept {
    if (text == "automatic" || text == "auto") return Mode::automatic;
    if (text == "development" || text == "dev") return Mode::development;
    if (text == "dual-user" || text == "dual_user") return Mode::dual_user;
    return std::nullopt;
}
std::string_view mode_name(Mode mode) noexcept {
    switch (mode) {
    case Mode::automatic:
        return "automatic";
    case Mode::development:
        return "development";
    case Mode::dual_user:
        return "dual-user";
    }
    return "dual-user";
}
Mode mode_for_profile(std::string_view profile) noexcept {
    return profile == "dev" ? Mode::development : Mode::dual_user;
}
Policy policy_for_profile(std::string_view profile, Mode requested) {
    Policy policy;
    policy.mode = requested == Mode::automatic ? mode_for_profile(profile) : requested;
    policy.source = requested == Mode::automatic ? std::format("profile:{}", profile) :
        std::format("explicit-mode:{} (profile:{})", mode_name(requested), profile);
    return policy;
}
bool OperationPolicy::allows(std::string_view operation) const {
    if (!enabled || !session_valid || (operation == "input" && !input)) return false;
    for (const auto& layer : layers)
        if (layer.operations && !lets_in(*layer.operations, operation)) return false;
    return true;
}
bool PolicyState::allows(std::string_view operation) const {
    return OperationPolicy{enabled, input, session_valid, layers}.allows(operation);
}
std::string_view PolicyState::asks(std::string_view operation) const {
    for (std::size_t index = 0; index < layers.size(); ++index)
        if (layers[index].asks && std::ranges::any_of(*layers[index].asks, [&](const std::string& pattern) { return covers(pattern, operation); })) return layer_names[index];
    return {};
}
Session::Session(std::weak_ptr<const void> issuer, std::uint64_t epoch, bool development, openas::Actor owner,
                           Restrictions restrictions)
    : issuer_(std::move(issuer)), epoch_(epoch), development_(development), owner_(std::move(owner)),
      restrictions_(std::move(restrictions)) {}
openas::Actor Session::attribute(const openas::Actor& requested) const {
    if (!development_) return requested;
    // Claimed provenance cannot mint a host delegation or a present person.
    return openas::delegate(owner_, requested.kind == openas::Kind::person ? openas::Kind::agent : requested.kind, requested.name);
}
std::string Session::owner() const { return openas::format(owner_); }
Access::Access(Policy policy) : policy_(std::move(policy)), identity_(std::make_shared<const std::byte>(std::byte{})) {
    if (policy_.mode == Mode::automatic) policy_.mode = Mode::dual_user;
}
void Access::set_cap(openas::Cap cap) {
    {
        std::scoped_lock lock(mutex_);
        policy_.cap = cap;
    }
    policy_log.debug("Agent cap changed to {}", cap_name(cap));
}
openas::Cap Access::cap() const { return effective().cap; }
void Access::set_policy(Policy policy) {
    mlibs::trace::Span span("control.policy", "control");
    if (policy.mode == Mode::automatic) policy.mode = Mode::dual_user;
    const auto mode = policy.mode;
    const auto cap = cap_name(policy.cap);
    const auto source = policy.source;
    {
        std::scoped_lock lock(mutex_);
        policy_ = std::move(policy);
    }
    // Logging can call an application sink which reads this policy again.
    policy_log.info("Agent policy: mode={}, cap={}, source={}", mode_name(mode), cap, source);
}
Policy Access::policy() const {
    std::scoped_lock lock(mutex_);
    return policy_;
}
bool Access::owns(const Session& session) const { return session.issuer_.lock().get() == identity_.get(); }
PolicyState Access::effective_locked(const Session* session) const {
    PolicyState out;
    out.mode = policy_.mode;
    out.cap = policy_.cap;
    out.enabled = policy_.enabled;
    out.input = policy_.input;
    out.source = policy_.source;
    out.layers[0] = policy_.developer;
    out.layers[1] = policy_.user;
    if (session) {
        out.session_valid = owns(*session) && session->active_.load();
        if (out.session_valid) out.layers[2] = session->restrictions_;
    }
    for (const auto& layer : out.layers)
        restrict(out, layer);
    out.enabled &= out.session_valid;
    out.input &= out.enabled;
    if (!out.enabled) out.cap = openas::Cap::none();
    out.development_grant =
        session && out.session_valid && out.mode == Mode::development && session->development_ && session->epoch_ == grant_epoch_;
    return out;
}
PolicyState Access::effective(const Session* session) const {
    std::scoped_lock lock(mutex_);
    return effective_locked(session);
}
std::shared_ptr<const Session> Access::open_session(Restrictions restrictions) {
    mlibs::trace::Span span("control.open_session", "control");
    std::shared_ptr<const Session> session;
    bool development = false;
    std::string name;
    {
        std::scoped_lock lock(mutex_);
        auto state = effective_locked(nullptr);
        restrict(state, restrictions);
        development = state.enabled && state.mode == Mode::development;
        name = std::format("{}-{}", development ? "development-session" : "agent-session", ++session_next_);
        session = std::shared_ptr<const Session>(
            new Session(identity_, grant_epoch_, development, {openas::Kind::service, name, {}}, std::move(restrictions)));
    }
    policy_log.debug("Agent session opened: owner={}, development={}", name, development);
    return session;
}
bool Access::revoke_session(const Session& session) {
    mlibs::trace::Span span("control.revoke_session", "control");
    if (!owns(session)) return false;
    const bool revoked = session.active_.exchange(false);
    if (revoked) policy_log.debug("Agent session revoked: {}", session.owner());
    return revoked;
}
void Access::give(openas::Grant grant) {
    const auto actor = openas::format(grant.actor);
    {
        std::scoped_lock lock(mutex_);
        grants_.push_back(std::move(grant));
    }
    policy_log.debug("Agent grant added for {}", actor);
}
std::size_t Access::revoke(const openas::Actor& actor) {
    std::size_t removed;
    {
        std::scoped_lock lock(mutex_);
        removed = std::erase_if(grants_, [&](const openas::Grant& g) { return g.actor == actor; });
    }
    if (removed) policy_log.debug("Agent grants revoked for {}: {}", openas::format(actor), removed);
    return removed;
}
void Access::revoke_all() {
    std::uint64_t epoch;
    {
        std::scoped_lock lock(mutex_);
        grants_.clear();
        epoch = ++grant_epoch_;
    }
    policy_log.debug("Agent grants revoked, development epoch={}", epoch);
}
std::vector<openas::Grant> Access::grants() const {
    std::scoped_lock lock(mutex_);
    return grants_;
}
openas::Decision Access::decide(std::string_view name, openas::Effect effect, bool person, const openas::Actor& actor, const Session* session,
                                     std::string_view operation) const {
    return decide_with_basis(name, effect, person, actor, session, operation).decision;
}

Access::Decided Access::decide_with_basis(std::string_view name, openas::Effect effect, bool person, const openas::Actor& actor, const Session* session,
                                          std::string_view operation) const {
    mlibs::trace::Span span("control.decide", "control");
    const openas::Verb verb{.name = std::string(name), .effect = effect, .person = person};
    const std::string_view asked = operation.empty() ? name : operation;
    std::scoped_lock lock(mutex_);
    const auto policy = effective_locked(session);
    const bool allowed = policy.allows(asked);
    const auto cap = allowed ? policy.cap : openas::Cap::none();
    auto grants = grants_;
    if (policy.development_grant) grants.push_back({session->owner_, openas::Effect::external, {"*"}});
    // No remote actor is observed present. A session is an authenticated
    // delegation context, never an exemption from openas or S-10.
    const openas::Actor bound = policy.development_grant ? session->attribute(actor) : actor;
    Decided out{.decision = openas::decide(verb, bound, false, cap, grants), .basis = {}};
    // The basis, from the first thing that settles it.
    const std::string effect_name(openas::name(effect));
    if (!policy.session_valid) out.basis = "the session was revoked";
    else if (!policy.enabled) out.basis = "agents are turned off";
    else if (!allowed) {
        std::string_view layer = "the policy";
        for (std::size_t index = 0; index < policy.layers.size(); ++index)
            if (policy.layers[index].operations && !lets_in(*policy.layers[index].operations, asked)) layer = layer_names[index];
        out.basis = std::format("the {} layer's operations leave `{}` out", layer, asked);
    } else if (person) out.basis = "a person's own verb: only the person present runs it (S-10)";
    else if (!cap.allows(effect)) out.basis = std::format("{} is beyond the cap {}", effect_name, cap_name(cap));
    else {
        const auto granted = std::ranges::find_if(grants, [&](const openas::Grant& grant) {
            return grant.covers(name) && effect <= grant.effect &&
                   openas::acts_for(bound, grant.actor);
        });
        // A layer that asks a person first about it (a merge at `propose`): asked, unless a grant was given for it.
        const bool given = granted != grants.end() && !(policy.development_grant && granted == std::prev(grants.end()));
        if (const std::string_view layer = policy.asks(asked); out.decision == openas::Decision::run && !given && !layer.empty()) {
            out.decision = openas::Decision::ask;
            out.basis = std::format("the {} layer asks a person first about `{}`", layer, asked);
        } else if (granted != grants.end() && out.decision == openas::Decision::run)
            out.basis = policy.development_grant && granted == std::prev(grants.end()) ? std::format("development: the session's owner {}", openas::format(session->owner_))
                                                                                      : std::format("the grant {}", openas::format(*granted));
        else out.basis = std::format("{} {} under the cap {} ({})", effect_name, out.decision == openas::Decision::ask ? "asks a person first" : "runs", cap_name(cap),
                                     mode_name(policy.mode));
    }
    return out;
}
} // namespace meng::agent::control
