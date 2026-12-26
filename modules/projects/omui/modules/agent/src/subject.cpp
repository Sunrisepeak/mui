module omui.agent;

import std;
import openas;
import meng.agent;
import mlibs.hash;
import mlibs.image;
import mlibs.json;

namespace omui::agent {

namespace {

// What a committed step says it changed — a verb's answer with a `commit` beside its `changes`, as the designer's
// steps answer — noted as the kernel's changes: the step's act takes its places and its kind from them as any
// domain's does (D-283, D-434). Without an inverse: a step is taken back through its own history, and one made here
// would take others' steps with it. A step of one place is that place's first, with its values before and after.
void note_step(meng::agent::Answer& answer, const mlibs::json::Node& data, Runtime& runtime) {
    const mlibs::json::Node changes = data["changes"];
    if (!data["commit"] || !changes.is_object()) return;
    const std::optional<Runtime::OnePlace> one_place = runtime.take_changed_one();
    if (one_place) answer.changed(one_place->node, one_place->property, "set", one_place->after, one_place->before);
    const auto told = [&](const mlibs::json::Node& one) { return one_place && one["id"].text().value_or("") == one_place->node; };
    for (const auto& one : changes["added"].items()) answer.changed(one["id"].text().value_or(""), {}, "insert", one["now"].dump());
    for (const auto& one : changes["changed"].items())
        if (!told(one))
            for (const auto& [field, value] : one["fields"].members()) answer.changed(one["id"].text().value_or(""), field, "set", value["after"].dump());
    for (const auto& one : changes["removed"].items()) answer.changed(one["id"].text().value_or(""), {}, "remove");
    // One that changed looks alone is seen where its line draws (`node`): there, it set something.
    if (const auto seen = data["node"].text(); seen && !one_place && changes["added"].size() + changes["changed"].size() + changes["removed"].size() == 0)
        answer.changed(*seen, {}, "set");
}

}  // namespace

InterfaceSubject::~InterfaceSubject() = default;
ProcessSession::~ProcessSession() = default;

InterfaceSubject::InterfaceSubject(Runtime& runtime, Protocol& protocol, InterfaceOptions options)
    : runtime_(runtime), protocol_(protocol), options_(options), tree_(runtime) {}

std::uint64_t InterfaceSubject::state_hash() const { return mlibs::hash::fnv1a(tree_.state().json()); }

meng::agent::control::Guide InterfaceSubject::guide() const noexcept {
    const std::span<const TaskDesc> own = runtime_.verbs().tasks();
    if (own.empty()) return omui::agent::guide;
    // A step as the request that does it: a verb by `ui.invoke`, a node's action by `ui.act`. A task's name and
    // summary go first, so that what is written is all of what the application said.
    std::vector<std::string> written;
    for (const TaskDesc& task : own) {
        written.push_back(task.name);
        written.push_back(task.summary);
        for (const TaskStep& step : task.steps) {
            std::string request = step.verb.empty()
                                      ? std::format("{{\"op\":\"ui.act\",\"node\":{},\"action\":{}", meng::agent::json_text(step.node), meng::agent::json_text(step.action))
                                      : std::format("{{\"op\":\"ui.invoke\",\"verb\":{}", meng::agent::json_text(step.verb));
            if (!step.args.is_null()) request += std::format(",\"args\":{}", step.args.json());
            if (step.dry_run) request += ",\"dry_run\":true";
            request += '}';
            written.push_back(std::move(request));
        }
    }
    // Written again only when the application's tasks changed: what an earlier call returned views this.
    if (written != step_texts_) {
        step_texts_ = std::move(written);
        steps_.assign(step_texts_.begin(), step_texts_.end());
        tasks_.clear();
        std::size_t first = 0;
        for (const TaskDesc& task : own) {
            tasks_.push_back({steps_[first], steps_[first + 1], std::span<const std::string_view>(steps_).subspan(first + 2, task.steps.size())});
            first += 2 + task.steps.size();
        }
        tasks_.append_range(omui::agent::guide.tasks);
    }
    return {omui::agent::guide.about, tasks_};
}

std::vector<meng::agent::Term> InterfaceSubject::terms() const {
    std::vector<meng::agent::Term> out;
    // What the application says it can do: its verbs, each with the request that runs it as far as a dry run
    // (what it would do, and whether it would be allowed — nothing done).
    for (const VerbDesc* verb : runtime_.verbs().list()) {
        if (verb->person) continue;  // a person's alone: never a request's
        std::string takes;
        for (const auto& [name, type] : verb->args) takes += std::format("{}{}: {}", takes.empty() ? "" : ", ", name, type);
        out.push_back({"verb", verb->name, std::format("{}{}", verb->summary, takes.empty() ? std::string() : std::format(" — takes {}", takes)),
                       std::format("{{\"op\":\"ui.invoke\",\"verb\":{},\"dry_run\":true}}", meng::agent::json_text(verb->name))});
    }
    semantic::Query interactive;
    interactive.interactive = true;
    for (const spec::SemanticNode& node : tree_.find(interactive)) {
        std::string actions;
        for (const spec::ActionDesc& action : node.actions) actions += std::format("{}{}", actions.empty() ? "" : ", ", action.name);
        const std::string role(spec::name(node.role));
        out.push_back({"node", node.id,
                       std::format("A {}{}{}{}{}{}", role, node.name.empty() ? "" : " named ", node.name, node.description.empty() ? "" : ": ", node.description,
                                   actions.empty() ? std::string() : std::format(" — actions: {}", actions)),
                       std::format("{{\"op\":\"ui.snapshot\",\"root\":{},\"depth\":0}}", meng::agent::json_text(node.id))});
    }
    return out;
}

std::string InterfaceSubject::recorded_at() const {
    const auto journal = runtime_.action_journal();
    return journal.empty() ? std::string() : std::format("{{\"id\":{}}}", journal.back().id);
}

namespace {

// A contract's type as the design protocol's. A colour is text here: an interface's colours are theme tokens
// ("accent") as often as "#rrggbb".
meng::agent::ValueType value_type_of(spec::PropType type) noexcept {
    switch (type) {
        case spec::PropType::boolean: return meng::agent::ValueType::boolean;
        case spec::PropType::i32:
        case spec::PropType::i64: return meng::agent::ValueType::integer;
        case spec::PropType::f64: return meng::agent::ValueType::number;
        case spec::PropType::string:
        case spec::PropType::color: return meng::agent::ValueType::text;
        case spec::PropType::path: return meng::agent::ValueType::path;
        case spec::PropType::choice: return meng::agent::ValueType::choice;
        case spec::PropType::string_list: return meng::agent::ValueType::list;
        case spec::PropType::any: return meng::agent::ValueType::json;
    }
    return meng::agent::ValueType::json;
}

}  // namespace

std::expected<std::vector<meng::agent::DesignNode>, std::string> InterfaceSubject::children(std::string_view address) {
    const NodeId at = runtime_.find(address);
    if (!runtime_.valid(at)) return std::unexpected(std::format("no node `{}` in the interface (ask `tree`)", address));
    std::vector<meng::agent::DesignNode> out;
    for (const NodeId child : runtime_.children(at)) {
        const std::string kind(runtime_.type(child).name);
        const std::string name = runtime_.semantic_node(child).name;
        out.push_back({.address = runtime_.path(child), .kind = kind, .label = name.empty() ? kind : name, .children = runtime_.children(child).size()});
    }
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> InterfaceSubject::properties(std::string_view address) {
    const NodeId at = runtime_.find(address);
    if (address.empty() || !runtime_.valid(at)) return std::unexpected(std::format("no node `{}` in the interface (ask `tree`)", address));
    const spec::ContractInfo* contract = runtime_.type(at).contract;
    if (!contract) return std::vector<meng::agent::DesignProperty>{};
    // What `set_value` sets, where the node takes it now (a disabled one does not).
    const bool settable = std::ranges::any_of(runtime_.actions(at), [](const spec::ActionDesc& action) { return action.name == "set_value"; });
    const std::string_view set = contract->prop("value") ? "value" : contract->prop("text") ? "text" : "";
    // The designer linked (development mode): its verb, and where a script built this node.
    const bool live = runtime_.verbs().find("design.set") != nullptr;
    const std::string_view built = runtime_.built_at(at);
    std::vector<meng::agent::DesignProperty> out;
    for (const spec::PropInfo& prop : contract->props) {
        const Value now = runtime_.get(at, prop.name);
        std::string values;
        for (const std::string_view word : prop.values) values += std::format("{}{}", values.empty() ? "" : " ", word);
        if (prop.type == spec::PropType::string_list) values = "text";
        meng::agent::DesignProperty property{.name = std::string(prop.name), .type = value_type_of(prop.type), .value = now.json(), .values = std::move(values),
                                             .optional = now.is_null()};
        // A value between bounds the node holds itself (a slider's `min` and `max`).
        if (prop.name == set && contract->prop("min") && contract->prop("max")) {
            property.minimum = runtime_.get(at, "min").as_double();
            property.maximum = runtime_.get(at, "max").as_double();
        }
        if (settable && prop.name == set)
            property.write = std::format(R"({{"op":"ui.act","node":{},"action":"set_value","args":{{"value":{{"$value":{{}}}}}}}})", meng::agent::json_text(runtime_.path(at)));
        // Live Design (D-149): a node a script built takes any property through the designer's `design.set`, which
        // edits the builder call in the source and runs it again — the TypeScript stays the one source.
        else if (live && !built.empty())
            property.write = std::format(R"({{"op":"ui.invoke","verb":"design.set","args":{{"node":{},"props":{{{}:{{"$value":{{}}}}}}}}}})", meng::agent::json_text(runtime_.path(at)),
                                         meng::agent::json_text(prop.name));
        out.push_back(std::move(property));
    }
    return out;
}

void InterfaceSubject::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    // What an action or a verb runs is decided by the runtime's access (the protocol's), and first by the session's
    // that holds this subject, where it has one (Request::may_run): a session that only reads refuses a write, one
    // that asks first about it waits for its person.
    if (request.may_run && !request["dry_run"].boolean().value_or(false)) {
        const auto refused = [&](std::string_view what, Effect effect) {
            // The same four effects in the same order (openas §3.1).
            return !request.may_run(static_cast<openas::Effect>(std::to_underlying(effect)), what, answer);
        };
        if (operation == "ui.invoke")
            if (const VerbDesc* verb = runtime_.verbs().find(request["verb"].text().value_or("")); verb && refused(std::format("the verb `{}`", verb->name), verb->effect)) return;
        if (operation == "ui.act") {
            std::vector<std::pair<std::string, std::string>> steps;
            if (request["steps"].is_array())
                for (const auto& step : request["steps"].items()) steps.emplace_back(step["node"].text().value_or(""), step["action"].text().value_or(""));
            else
                steps.emplace_back(request["node"].text().value_or(""), request["action"].text().value_or(""));
            for (const auto& [path, action] : steps) {
                const NodeId node = runtime_.find(path);
                if (!runtime_.valid(node)) continue;  // the protocol says what is not there
                for (const spec::ActionDesc& offered : runtime_.actions(node))
                    if (offered.name == action && refused(std::format("`{}` on `{}`", action, path), offered.effect)) return;
            }
        }
    }
    // The protocol's own request: the operation without its subject, who asks as the session says (never as
    // the line claimed), no `re` (the kernel's answer echoes it).
    auto asked = parse_json(request.document->root().dump());
    if (!asked || !asked->map()) return answer.fail(openas::error_code::invalid_argument, "a request is a JSON object");
    Value line;
    line.set("op", std::string(operation.substr(name().size() + 1)));
    for (const auto& [key, value] : *asked->map())
        if (key != "op" && key != "re" && key != "actor") line.set(key, value);
    line.set("actor", openas::format(request.actor));

    // Its records, as they come — now, or later for what waits (a condition, frames shown): this copy of the
    // answer ends then, and the session does not end the original.
    auto later = std::make_shared<meng::agent::Answer>(answer.later());
    protocol_.request(line.json(), [this, later, invokes = operation == "ui.invoke"](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed || !parsed->root().is_object()) return;
        std::string kind, members;
        if (invokes) note_step(*later, parsed->root()["data"], runtime_);
        for (const auto& [key, value] : parsed->root().members()) {
            if (key == "kind") {
                kind = value.text().value_or("");
                continue;
            }
            if (key == "re") continue;
            members += std::format("{}{}:{}", members.empty() ? "" : ",", meng::agent::json_text(key), value.dump());
        }
        later->record(kind, members);
    });
}

ProcessSession::ProcessSession(Runtime& runtime, ProtocolOptions options)
    : runtime_(runtime),
      default_actor_(options.default_actor),
      protocol_(runtime, options),
      interface_(runtime, protocol_, {.traces_pixels = static_cast<bool>(options.pixel_owner)}) {}

// Whether what `actor` did last here is a change to a subject held beside the interface (code, a scene) and no step in
// the window: an `undo` that names neither a subject nor a scope is of the later of the two.
bool ProcessSession::last_beside(bool redo, std::string_view actor) const {
    const std::shared_ptr<meng::agent::Changes> book = runtime_.kernel_books().changes;
    if (!book) return false;
    if (redo) return !book->last_taken_back(actor).by.empty();
    const std::vector<meng::agent::Delta> last = book->last_of(actor);
    if (last.empty()) return false;
    const std::vector<HistoryItem> steps = runtime_.history(runtime_.root()).undo;
    return steps.empty() || steps.back().by != actor || steps.back().at < last.front().at;
}

void ProcessSession::request(std::string_view line, const meng::agent::Reply& reply) {
    // The kernel's requests: `subjects` (and `help`, which is asked first), an operation by its whole name (a
    // dot), `describe` a subject or an operation, `log`, and `find` by what is wanted (a `q` in words; the
    // protocol's `find` takes a query that is an object). Everything else — what is no request too — is the
    // protocol's, answered as it always was. A cold start at an application found `log` and `find` answered by
    // the protocol, which has neither: what `subjects` says is there must be.
    bool kernels = false;
    std::string by_name;  // a plain `invoke` of a designer's verb, as the operation it is
    if (auto parsed = mlibs::json::Document::parse(line, "request"); parsed && parsed->root().is_object()) {
        const mlibs::json::Node asked = parsed->root();
        const std::string op = asked["op"].text().value_or("");
        // A session's own requests are the kernel's. Those the protocol has too (`of_both`), for the interface, are the
        // kernel's where they name a subject held beside it.
        const std::string named = asked["subject"].text().value_or("");
        const bool beside = !named.empty() && std::ranges::any_of(runtime_.subjects(), [&](const meng::agent::Subject* held) { return held->name() == named; });
        constexpr std::array<std::string_view, 8> of_both{"describe", "find", "preview", "changes", "undo", "redo", "claim", "release"};
        kernels = op.contains('.') || (op == "describe" && (asked["subject"] || asked["operation"])) || (op == "find" && asked["q"].is_string()) ||
                  (meng::agent::session_request(op) && (beside || !std::ranges::contains(of_both, op))) ||
                  (op == "claim" && (asked["list"] || asked["at"])) ||
                  ((op == "undo" || op == "redo") && named.empty() && !asked["scope"] && last_beside(op == "redo", asked["actor"].text().value_or(default_actor_)));
        // A designer's verb by the protocol's plain `invoke` (what its MCP server sends) is `ui.invoke`: one way of
        // making a participant's act (D-434).
        if (op == "invoke" && asked["verb"].text().value_or("").starts_with("design."))
            if (auto again = parse_json(line); again && again->map()) {
                again->set("op", "ui.invoke");
                by_name = again->json();
                line = by_name, kernels = true;
            }
    }
    if (!kernels) return protocol_.request(line, reply);

    // The kernel's answers say what the person did too (D-472): what the protocol's did not already say for them.
    std::string asker = default_actor_;
    if (auto asked = mlibs::json::Document::parse(line, "request"); asked && asked->root().is_object())
        if (const std::string named = asked->root()["actor"].text().value_or(""); !named.empty()) asker = named;
    const meng::agent::Reply told = [session = std::weak_ptr(self_), reply, asker](std::string_view record) {
        const auto held = session.lock();
        if (held && Actor::parse(asker) && record.contains("\"result\""))
            if (auto whole = parse_json(record); whole && whole->map() && whole->get("kind") && whole->get("kind")->as_string() == "result")
                if (const Value beside = (*held)->protocol_.told(asker); beside.map()) {
                    for (const auto& [key, value] : *beside.map()) whole->set(key, value);
                    return reply(whole->json());
                }
        reply(record);
    };

    std::vector<meng::agent::Subject*> subjects{&interface_};
    for (meng::agent::Subject* held : runtime_.subjects()) subjects.push_back(held);
    const auto session = protocol_.session();
    meng::agent::SessionOptions options;
    options.access = runtime_.agent_access().control_binding();
    if (session) options.session = session->control_session();
    if (const auto actor = Actor::parse(default_actor_)) options.actor = to_openas(*actor);
    // The runtime's books, as they are now: every connection's requests go on one record (`log`), and an application
    // that keeps them elsewhere (a project opened) is followed from then on.
    options.facts = runtime_.kernel_books().facts;
    options.changes = runtime_.kernel_books().changes;
    options.claims = runtime_.kernel_books().claims;
    options.approvals = runtime_.kernel_books().approvals;
    options.levels = runtime_.kernel_books().levels;
    options.annotations = runtime_.kernel_books().annotations;
    options.presence = runtime_.kernel_books().presence;
    options.acts = runtime_.kernel_books().acts;
    options.wake = runtime_.kernel_books().wake;
    options.role_of = runtime_.kernel_books().role_of;
    if (options.role_of) options.role = options.role_of(options.actor);
    options.clock = [&runtime = runtime_] { return runtime.now().count(); };
    options.last = last_;
    meng::agent::SubjectSession(std::move(subjects), std::move(options)).request(line, told);
}

namespace {

class PagePort final : public AgentPort {
public:
    PagePort(Runtime& runtime, ProtocolOptions options) : session_(runtime, std::move(options)) {}
    void request(std::string_view line, const meng::agent::Reply& reply) override { session_.request(line, reply); }
    std::optional<AgentInput> take_input() override { return session_.protocol().take_input(); }
    std::size_t poll() override {
        session_.poll();
        return session_.protocol().pending();
    }

private:
    ProcessSession session_;
};

}  // namespace

std::unique_ptr<AgentPort> make_page_port(Runtime& runtime, PageOptions page) {
    install_captures();  // what a capture, a recording's hash and a reload's pictures are read with
    ProtocolOptions options;
    options.app = std::move(page.app);
    options.default_actor = "agent:page";
    options.input = page.input;
    options.remote = true;
    options.capture = [pixels = std::move(page.pixels)](Rect region) -> std::expected<std::vector<std::uint8_t>, ViewFailure> {
        const auto shown = pixels(region);
        if (!shown) return std::unexpected(shown.error());
        auto png = mlibs::image::encode_png(*shown);
        if (!png) return std::unexpected(ViewFailure{ViewError::capture_failed, std::move(png.error())});
        return std::move(*png);
    };
    options.capture_svg = std::move(page.svg);
    return std::make_unique<PagePort>(runtime, std::move(options));
}

}  // namespace omui::agent
