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

bool holds(std::span<const std::string> places, std::string_view place) noexcept {
    return std::ranges::any_of(places, [&](const std::string& held) {
        return place == held || (place.size() > held.size() && place.starts_with(held) && place[held.size()] == '/');
    });
}

Restrictions restrictions_of(const openas::Grant& grant) {
    Restrictions out;
    out.cap = openas::Cap{grant.effect};
    out.operations = grant.scope;
    if (!grant.places.empty()) out.places = grant.places;
    out.until = grant.until;
    if (grant.runs) out.budgets.push_back({.operations = grant.scope, .runs = *grant.runs});
    return out;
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
bool PolicyState::bounded() const noexcept {
    return std::ranges::any_of(layers, [](const Restrictions& layer) { return layer.places.has_value(); });
}
bool PolicyState::reaches(std::optional<std::string_view> place) const {
    return std::ranges::all_of(layers, [&](const Restrictions& layer) { return !layer.places || (place && holds(*layer.places, *place)); });
}
std::vector<std::string> PolicyState::places() const {
    std::vector<std::string> out;
    for (const Restrictions& layer : layers)
        if (layer.places)
            for (const std::string& place : *layer.places)
                if (!std::ranges::contains(out, place)) out.push_back(place);
    return out;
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
        spent_ = {};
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
std::uint64_t Access::give(openas::Grant grant) {
    const auto actor = openas::format(grant.actor);
    std::uint64_t number;
    {
        std::scoped_lock lock(mutex_);
        number = ++grant_next_;
        grants_.push_back({.grant = std::move(grant), .number = number, .ran = 0});
    }
    policy_log.debug("Agent grant {} added for {}", number, actor);
    return number;
}
std::size_t Access::revoke(const openas::Actor& actor) {
    std::size_t removed;
    {
        std::scoped_lock lock(mutex_);
        removed = std::erase_if(grants_, [&](const Given& given) { return given.grant.actor == actor; });
    }
    if (removed) policy_log.debug("Agent grants revoked for {}: {}", openas::format(actor), removed);
    return removed;
}
bool Access::revoke(std::uint64_t number) {
    std::size_t removed;
    {
        std::scoped_lock lock(mutex_);
        removed = std::erase_if(grants_, [&](const Given& given) { return given.number == number; });
    }
    if (removed) policy_log.debug("Agent grant {} revoked", number);
    return removed > 0;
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
    std::vector<openas::Grant> out;
    for (const Given& given : grants_) out.push_back(given.grant);
    return out;
}
std::vector<Given> Access::given() const {
    std::scoped_lock lock(mutex_);
    return grants_;
}
void Access::set_clock(std::function<std::chrono::sys_seconds()> clock) {
    std::scoped_lock lock(mutex_);
    clock_ = std::move(clock);
}
std::chrono::sys_seconds Access::now() const {
    std::scoped_lock lock(mutex_);
    return now_locked();
}

std::chrono::sys_seconds Access::now_locked() const {
    return clock_ ? clock_() : std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
}
openas::Decision Access::decide(std::string_view name, openas::Effect effect, bool person, const openas::Actor& actor, const Session* session,
                                std::string_view operation, std::optional<std::string_view> place) const {
    return decide_with_basis(name, effect, person, actor, session, operation, place).decision;
}

namespace {
// The budgets of a layer that cover an operation and are spent: the first, as the basis says it.
std::optional<std::size_t> spent_budget(const Restrictions& layer, const std::vector<std::uint32_t>& spent, std::string_view operation) {
    for (std::size_t index = 0; index < layer.budgets.size(); ++index)
        if (lets_in(layer.budgets[index].operations, operation) && (index < spent.size() ? spent[index] : 0) >= layer.budgets[index].runs) return index;
    return std::nullopt;
}
const std::vector<std::uint32_t> none_spent;
std::string joined(const std::vector<std::string>& words) {
    std::string out;
    for (const std::string& word : words) out += std::format("{}{}", out.empty() ? "" : ", ", word);
    return out;
}
} // namespace

Access::Decided Access::decide_with_basis(std::string_view name, openas::Effect effect, bool person, const openas::Actor& actor, const Session* session,
                                          std::string_view operation, std::optional<std::string_view> place) const {
    mlibs::trace::Span span("control.decide", "control");
    const openas::Verb verb{.name = std::string(name), .effect = effect, .person = person};
    const std::string_view asked = operation.empty() ? name : operation;
    std::scoped_lock lock(mutex_);
    const auto policy = effective_locked(session);
    const auto now = now_locked();
    const bool allowed = policy.allows(asked);
    // A layer's places, end and budgets (openas §5.6–§5.8, as a layer narrows): the first that leaves it out.
    std::string outside;
    for (std::size_t index = 0; index < policy.layers.size() && outside.empty(); ++index) {
        const Restrictions& layer = policy.layers[index];
        if (layer.until && now >= *layer.until)
            outside = std::format("the {} layer ended at {}", layer_names[index], openas::format_time(*layer.until));
        else if (layer.places && !(place && holds(*layer.places, *place)))
            outside = place ? std::format("the {} layer's places ({}) do not hold `{}`", layer_names[index], joined(*layer.places), *place)
                            : std::format("the {} layer's places ({}) bound it, and where `{}` reaches cannot be told", layer_names[index], joined(*layer.places), asked);
        else if (const auto spent = spent_budget(layer, index < 2 ? spent_[index] : session ? session->spent_ : none_spent, asked))
            outside = std::format("the {} layer's budget of {} for {} is spent", layer_names[index], layer.budgets[*spent].runs, joined(layer.budgets[*spent].operations));
    }
    const auto cap = allowed && outside.empty() ? policy.cap : openas::Cap::none();
    std::vector<openas::Grant> grants;
    std::vector<std::uint32_t> ran;
    for (const Given& given : grants_) {
        grants.push_back(given.grant);
        ran.push_back(given.ran);
    }
    if (policy.development_grant) {
        grants.push_back({session->owner_, openas::Effect::external, {"*"}});
        ran.push_back(0);
    }
    // No remote actor is observed present. A session is an authenticated
    // delegation context, never an exemption from openas or S-10.
    const openas::Actor bound = policy.development_grant ? session->attribute(actor) : actor;
    const openas::Context context{.place = place, .now = now, .ran = ran};
    Decided out{.decision = openas::decide(verb, bound, false, cap, grants, context), .basis = {}, .grant = 0};
    // The basis, from the first thing that settles it.
    const std::string effect_name(openas::name(effect));
    if (!policy.session_valid) out.basis = "the session was revoked";
    else if (!policy.enabled) out.basis = "agents are turned off";
    else if (!allowed) {
        std::string_view layer = "the policy";
        for (std::size_t index = 0; index < policy.layers.size(); ++index)
            if (policy.layers[index].operations && !lets_in(*policy.layers[index].operations, asked)) layer = layer_names[index];
        out.basis = std::format("the {} layer's operations leave `{}` out", layer, asked);
    } else if (!outside.empty()) out.basis = outside;
    else if (person) out.basis = "a person's own verb: only the person present runs it (S-10)";
    else if (!cap.allows(effect)) out.basis = std::format("{} is beyond the cap {}", effect_name, cap_name(cap));
    else {
        const auto granted = openas::granted_by(verb, bound, false, cap, grants, context);
        const bool development = policy.development_grant && granted && *granted == grants.size() - 1;
        if (granted && !development) out.grant = grants_[*granted].number;
        // A layer that asks a person first about it (a merge at `propose`): asked, unless a grant was given for it.
        if (const std::string_view layer = policy.asks(asked); out.decision == openas::Decision::run && !out.grant && !layer.empty()) {
            out.decision = openas::Decision::ask;
            out.basis = std::format("the {} layer asks a person first about `{}`", layer, asked);
        } else if (granted && out.decision == openas::Decision::run)
            out.basis = development ? std::format("development: the session's owner {}", openas::format(session->owner_))
                                    : std::format("the grant {} ({})", grants_[*granted].number, openas::format(grants[*granted]));
        else {
            out.basis = std::format("{} {} under the cap {} ({})", effect_name, out.decision == openas::Decision::ask ? "asks a person first" : "runs", cap_name(cap),
                                    mode_name(policy.mode));
            // A grant for it that holds no more: why, so the one who asked knows what to ask for.
            for (std::size_t index = 0; index < grants_.size(); ++index) {
                const openas::Grant& grant = grants_[index].grant;
                if (grant.answers || !grant.covers(name) || effect > grant.effect || !openas::acts_for(bound, grant.actor)) continue;
                if (!grant.reaches(place)) out.basis += std::format("; the grant {} is not at `{}`", grants_[index].number, place.value_or("?"));
                else if (!grant.holds_at(now)) out.basis += std::format("; the grant {} ended at {}", grants_[index].number, openas::format_time(*grant.until));
                else if (!grant.within(grants_[index].ran)) out.basis += std::format("; the grant {} has let its {} runs", grants_[index].number, *grant.runs);
                else continue;
                break;
            }
        }
    }
    return out;
}

std::optional<Access::Decided> Access::approval_for(std::string_view name, openas::Effect effect, const openas::Actor& asking, const openas::Actor& answering,
                                                    std::optional<std::string_view> place) const {
    const openas::Verb verb{.name = std::string(name), .effect = effect, .person = false};
    std::scoped_lock lock(mutex_);
    const auto policy = effective_locked(nullptr);
    std::vector<openas::Grant> grants;
    std::vector<std::uint32_t> ran;
    for (const Given& given : grants_) {
        grants.push_back(given.grant);
        ran.push_back(given.ran);
    }
    const auto approval = openas::approved_by(verb, asking, answering, policy.cap, grants, {.place = place, .now = now_locked(), .ran = ran});
    if (!approval) return std::nullopt;
    return Decided{.decision = openas::Decision::run,
                   .basis = std::format("the approval {} ({})", grants_[*approval].number, openas::format(grants[*approval])),
                   .grant = grants_[*approval].number};
}

void Access::spend(std::string_view operation, const Decided& decided, const Session* session) const {
    std::scoped_lock lock(mutex_);
    const auto policy = effective_locked(session);
    for (std::size_t index = 0; index < policy.layers.size(); ++index) {
        const auto& budgets = policy.layers[index].budgets;
        if (budgets.empty() || (index == 2 && !session)) continue;
        auto& spent = index < 2 ? spent_[index] : session->spent_;
        spent.resize(budgets.size(), 0);
        for (std::size_t budget = 0; budget < budgets.size(); ++budget)
            if (lets_in(budgets[budget].operations, operation)) ++spent[budget];
    }
    if (decided.grant)
        for (Given& given : grants_)
            if (given.number == decided.grant) ++given.ran;
}

void Access::spend(const Decided& answered) const {
    std::scoped_lock lock(mutex_);
    if (answered.grant)
        for (Given& given : grants_)
            if (given.number == answered.grant) ++given.ran;
}
} // namespace meng::agent::control
