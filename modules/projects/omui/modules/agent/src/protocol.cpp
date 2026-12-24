module omui.agent;

import std;
import mlibs.stats;
import mlibs.error;
import omui.core;
import omui.view;
import omui.semantic;
import meng.agent;
import mlibs.trace;
import mlibs.pipeline;
import meng.agent.control;
import mlibs.base64;
import mlibs.image;
import mlibs.hash;
import mrender.vector;
import mrender.vector.svg;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::Log;
using mlibs::log::LoggedRecord;
using mlibs::log::recent_logs;
using mlibs::log::set_log_filter;
using mlibs::log::Level;
}

namespace omui::agent {

namespace {

constexpr std::size_t default_children_limit = 256;
constexpr Log protocol_log{"agent"};


// The protocol's operations are its catalog's (omui.ops.xdef.ts), named on the
// wire without their `ui.` domain.
constexpr std::string_view wire_domain = "ui.";
constexpr std::string_view wire_name(const meng::agent::control::CatalogEntry& entry) { return entry.operation.name.substr(wire_domain.size()); }
static_assert(std::ranges::all_of(catalog, [](const auto& entry) { return entry.operation.name.starts_with(wire_domain); }),
              "every operation of the protocol is in the ui domain");
const meng::agent::control::CatalogEntry* entry_of(std::string_view op) {
    const auto it = std::ranges::find(catalog, op, wire_name);
    return it == catalog.end() ? nullptr : &*it;
}

// Policy classifies protocol controls too: an operation that runs what it names
// (act, invoke) is admitted as a read here and checked again by the Runtime
// against the action's or verb's declared effect; showing the clock or the
// pipeline reads. No caller-supplied mode, cap, grant or presence field
// participates in authorization.
Effect operation_effect(const meng::agent::control::CatalogEntry& entry, const Value& req) {
    if (entry.delegated) return Effect::read;
    const auto op = wire_name(entry);
    const auto* action = req.get("action");
    if ((op == "clock" || op == "pipeline") && (!action || action->as_string().empty() || action->as_string() == "show"))
        return Effect::read;
    switch (entry.operation.effect) {
    case openas::Effect::read: return Effect::read;
    case openas::Effect::reversible: return Effect::reversible;
    case openas::Effect::irreversible: return Effect::irreversible;
    default: return Effect::external;
    }
}

// A stage's configuration from a request's JSON object.
mlibs::pipeline::Config config_of(const Value* v) {
    mlibs::pipeline::Config c;
    if (!v || !v->map()) return c;
    for (const auto& [k, x] : *v->map()) {
        switch (x.type()) {
            case Value::Type::boolean: c.set(k, x.as_bool()); break;
            case Value::Type::integer: c.set(k, x.as_int()); break;
            case Value::Type::real: c.set(k, x.as_double()); break;
            case Value::Type::text: c.set(k, std::string(x.as_string())); break;
            default: break;
        }
    }
    return c;
}

Value value_of(const mlibs::pipeline::ConfigValue& v) {
    return std::visit([](const auto& x) { return Value(x); }, v);
}

// What `pipeline` answers: the stages in order with their plugins, the last
// frame's time per stage, the plugins there are, and the description as TOML.
Value pipeline_value(Runtime& rt) {
    mlibs::pipeline::Pipeline& p = rt.frame_pipeline();
    const mlibs::pipeline::Description& d = p.description();
    Value v;
    v.set("name", d.name);
    Value::List stages;
    for (const mlibs::pipeline::StageTime& t : p.timings()) {
        Value s;
        s.set("name", t.name).set("ms", t.ms);
        if (auto it = std::ranges::find(d.stages, t.name, &mlibs::pipeline::StageDesc::name); it != d.stages.end()) {
            s.set("plugin", it->plugin);
            Value cfg = Value(Value::Map{});
            for (const auto& [k, x] : it->config.entries()) cfg.set(k, value_of(x));
            s.set("config", std::move(cfg));
        }
        stages.push_back(std::move(s));
    }
    v.set("stages", Value(std::move(stages)));
    Value::List plugins;
    for (const mlibs::pipeline::PluginInfo& info : rt.stage_plugins().plugins()) {
        Value x;
        x.set("name", info.name).set("kind", info.kind).set("description", info.description);
        plugins.push_back(std::move(x));
    }
    v.set("plugins", Value(std::move(plugins)));
    v.set("graph", p.describe());
    if (auto description = parse_json(mlibs::pipeline::to_json(d))) v.set("description", *description->get("pipeline"));
    return v;
}

// What helps, as openas's envelope and the tool kernel's carry it: a step that is a request, in `next` with why
// (sent as it is); a step that is none, in words (`hint`).
Value helps(std::string_view step, std::string_view why) {
    Value extra;
    if (step.empty()) return extra;
    if (auto request = parse_json(step); request && request->map() && request->get("op")) {
        Value way;
        way.set("why", why).set("request", std::move(*request));
        extra.set("next", Value(Value::List{std::move(way)}));
    } else
        extra.set("hint", step);
    return extra;
}

// What usually follows an answer, at run time: requests to send as they are, each with why (openas §6.6), on the
// result; the protocol's own names, which it answers to.
Value way(std::string_view why, Value request) { return Value{}.set("why", why).set("request", std::move(request)); }
Value next_of(Value::List ways) { return Value{}.set("next", Value(std::move(ways))); }

Envelope invalid(std::string message, std::string_view step = {}) {
    Envelope e;
    e.error(spec::error_code::invalid_argument, message, helps(step, "a request of it that is well formed")).result(spec::exit_code::failure);
    return e;
}


std::string_view text_of(const Value& req, std::string_view key) {
    const Value* v = req.get(key);
    return v ? v->as_string() : std::string_view{};
}

// A request's steps, as a transaction and steps in order take them: {node, action, args, answer} each.
std::expected<std::vector<semantic::Step>, Envelope> steps_of(const Value& req, std::string_view what, std::string_view example) {
    const Value* steps = req.get("steps");
    if (!steps || !steps->list() || steps->list()->empty())
        return std::unexpected(invalid(std::format("`{}` needs `steps`: a list of {{node, action, args, answer}}", what), example));
    std::vector<semantic::Step> list;
    for (const Value& st : *steps->list()) {
        if (!st.map() || text_of(st, "node").empty() || text_of(st, "action").empty()) return std::unexpected(invalid("each step names its `node` and `action`", example));
        list.push_back({std::string(text_of(st, "node")), std::string(text_of(st, "action")), st.get("args") ? *st.get("args") : Value{}, std::string(text_of(st, "answer"))});
    }
    return list;
}

// What must hold after the steps (C7): wait's condition without `settled` — the state they make, not their motion.
std::expected<std::vector<semantic::Condition>, Envelope> expectations_of(const Value& req, std::string_view example) {
    std::vector<semantic::Condition> out;
    const Value* listed = req.get("expect");
    if (!listed) return out;
    if (!listed->list()) return std::unexpected(invalid("`expect` is a list of {q, absent}", example));
    for (const Value& one : *listed->list()) {
        if (one.get("settled")) return std::unexpected(invalid("an expectation is about the state the steps make, not motion: wait for `settled` with `wait`", example));
        auto condition = semantic::Condition::parse(one);
        if (!condition) return std::unexpected(invalid(condition.error().message, example));
        out.push_back(std::move(*condition));
    }
    return out;
}

Value history_value(const History& h) {
    auto items = [](const std::vector<HistoryItem>& from) {
        Value::List out;
        for (const HistoryItem& i : from) {
            Value x;
            x.set("label", i.label).set("steps", static_cast<std::int64_t>(i.steps));
            if (i.barrier) x.set("barrier", true);
            out.push_back(std::move(x));
        }
        return Value(std::move(out));
    };
    Value v;
    v.set("scope", h.scope).set("undo", items(h.undo)).set("redo", items(h.redo));
    return v;
}


constexpr std::string_view input_example =
    R"({"op":"input","events":[{"type":"click","node":"main/save"},{"type":"click","x":120,"y":48},{"type":"text","text":"hi"},)"
    R"({"type":"key","key":"Enter"},{"type":"drag","from":[10,10],"to":[200,10]},{"type":"wheel","x":300,"y":200,"dy":-120},{"type":"wait","frames":30}]})";

std::optional<MouseButton> button_of(std::string_view b) {
    if (b.empty() || b == "left") return MouseButton::left;
    if (b == "right") return MouseButton::right;
    if (b == "middle") return MouseButton::middle;
    return std::nullopt;
}

std::uint32_t held_bit(MouseButton b) {
    switch (b) {
        case MouseButton::left: return 1;
        case MouseButton::right: return 2;
        case MouseButton::middle: return 4;
        default: return 0;
    }
}

// The frames a list of input events takes, one batch a frame, as a
// person's devices would give them: a click is a move, a press and, a frame
// later, a release; a drag presses, moves in steps and releases; a key is
// pressed and released a frame later (or after `hold` frames).
std::expected<std::deque<std::vector<InputEvent>>, std::string> frames_of(const Value& events, Runtime& rt) {
    if (!events.list() || events.list()->empty()) return std::unexpected(std::string("`input` needs `events`: a list of events"));
    std::deque<std::vector<InputEvent>> out;
    Point at{};
    auto number = [](const Value& e, std::string_view k, double fallback) {
        const Value* v = e.get(k);
        return v && v->is_number() ? v->as_double() : fallback;
    };
    // A point: [x, y], or the centre of the node as currently presented.
    // Target layout can be far ahead of a moving control. drawn_bounds also
    // retains the layout-only fallback for hosts that do not paint.
    auto point = [&](const Value& e, std::string_view xy, std::string_view node) -> std::expected<Point, std::string> {
        if (const Value* v = e.get(node); v && !v->as_string().empty()) {
            const NodeId n = rt.find(v->as_string());
            if (!rt.valid(n)) return std::unexpected(std::format("no node '{}'", v->as_string()));
            const Rect b = rt.drawn_bounds(n);
            if (b.empty()) return std::unexpected(std::format("'{}' has no bounds (not laid out, or not shown)", v->as_string()));
            return b.center();
        }
        if (const Value* v = e.get(xy); v && v->list() && v->list()->size() == 2)
            return Point{static_cast<float>((*v->list())[0].as_double()), static_cast<float>((*v->list())[1].as_double())};
        if (e.get("x") && e.get("y")) return Point{static_cast<float>(number(e, "x", 0)), static_cast<float>(number(e, "y", 0))};
        return std::unexpected(std::string("an event names where: `x` and `y` (logical pixels), or `node` (its centre)"));
    };
    auto mods_of = [](const Value& e) -> std::expected<Modifiers, std::string> {
        Modifiers m;
        if (const Value* v = e.get("mods"); v && v->list())
            for (const Value& x : *v->list()) {
                const std::string_view n = x.as_string();
                if (n == "shift") m = m | Modifier::shift;
                else if (n == "ctrl" || n == "control") m = m | Modifier::ctrl;
                else if (n == "alt") m = m | Modifier::alt;
                else if (n == "meta" || n == "cmd") m = m | Modifier::meta;
                else return std::unexpected(std::format("`{}` is not a modifier (shift, ctrl, alt, meta)", n));
            }
        return m;
    };
    auto pointer = [&](PointerKind kind, Point p, MouseButton b, std::uint32_t held, Modifiers m, std::uint8_t clicks = 1) {
        PointerEvent e;
        e.kind = kind;
        e.position = p;
        e.button = kind == PointerKind::move ? MouseButton::none : b;
        e.buttons = held;
        e.mods = m;
        e.clicks = clicks;
        return InputEvent{e};
    };
    for (const Value& e : *events.list()) {
        const std::string_view type = text_of(e, "type");
        auto mods = mods_of(e);
        if (!mods) return std::unexpected(mods.error());
        auto button = button_of(text_of(e, "button"));
        if (!button) return std::unexpected(std::format("`{}` is not a button (left, right, middle)", text_of(e, "button")));
        const std::uint32_t bit = held_bit(*button);
        if (type == "move" || type == "click" || type == "double_click" || type == "down" || type == "up" || type == "wheel") {
            if (type != "up" || e.get("x") || e.get("node")) {
                auto p = point(e, "at", "node");
                if (!p) return std::unexpected(std::format("{}: {}", type, p.error()));
                at = *p;
            }
        }
        if (type == "move") {
            out.push_back({pointer(PointerKind::move, at, *button, 0, *mods)});
        } else if (type == "click" || type == "double_click") {
            out.push_back({pointer(PointerKind::move, at, *button, 0, *mods), pointer(PointerKind::down, at, *button, bit, *mods)});
            out.push_back({pointer(PointerKind::up, at, *button, 0, *mods)});
            if (type == "double_click") {
                out.push_back({pointer(PointerKind::down, at, *button, bit, *mods, 2)});
                out.push_back({pointer(PointerKind::up, at, *button, 0, *mods, 2)});
            }
        } else if (type == "down") {
            out.push_back({pointer(PointerKind::move, at, *button, 0, *mods), pointer(PointerKind::down, at, *button, bit, *mods)});
        } else if (type == "up") {
            out.push_back({pointer(PointerKind::up, at, *button, 0, *mods)});
        } else if (type == "drag") {
            auto from = point(e, "from", "from_node");
            auto to = point(e, "to", "to_node");
            if (!from || !to) return std::unexpected(std::format("drag: {} (`from` and `to`: [x, y], or `from_node` and `to_node`)",
                                                                 !from ? from.error() : to.error()));
            const int steps = std::clamp(static_cast<int>(number(e, "steps", 12)), 1, 600);
            out.push_back({pointer(PointerKind::move, *from, *button, 0, *mods), pointer(PointerKind::down, *from, *button, bit, *mods)});
            for (int i = 1; i <= steps; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(steps);
                out.push_back({pointer(PointerKind::move, {from->x + (to->x - from->x) * t, from->y + (to->y - from->y) * t}, *button, bit, *mods)});
            }
            out.push_back({pointer(PointerKind::up, *to, *button, 0, *mods)});
            at = *to;
        } else if (type == "wheel") {
            WheelEvent w;
            w.position = at;
            w.delta = {static_cast<float>(number(e, "dx", 0)), static_cast<float>(number(e, "dy", 0))};
            w.precise = e.get("precise") && e.get("precise")->as_bool();
            w.mods = *mods;
            out.push_back({pointer(PointerKind::move, at, *button, 0, *mods), InputEvent{w}});
        } else if (type == "key" || type == "key_down" || type == "key_up") {
            const auto key = parse_key(text_of(e, "key"));
            if (!key) return std::unexpected(std::format("`{}` is not a key (A, Enter, Escape, Tab, Space, Left, PageUp, F5 …)", text_of(e, "key")));
            KeyEvent k;
            k.key = *key;
            k.mods = *mods;
            if (type != "key_up") {
                k.kind = KeyKind::down;
                out.push_back({InputEvent{k}});
            }
            if (type == "key") {
                const int hold = std::clamp(static_cast<int>(number(e, "hold", 1)), 1, 600);
                for (int i = 1; i < hold; ++i) out.emplace_back();
            }
            if (type != "key_down") {
                k.kind = KeyKind::up;
                out.push_back({InputEvent{k}});
            }
        } else if (type == "keys") {
            // Several keys pressed in the same frame, held, released together (a chord: LP+LK).
            const Value* list = e.get("keys");
            if (!list || !list->list() || list->list()->empty()) return std::unexpected(std::string("keys: needs `keys`, a list: [\"U\", \"J\"]"));
            std::vector<KeyEvent> held;
            for (const Value& k : *list->list()) {
                const auto key = parse_key(k.as_string());
                if (!key) return std::unexpected(std::format("`{}` is not a key", k.as_string()));
                held.push_back({.kind = KeyKind::down, .key = *key, .mods = *mods});
            }
            std::vector<InputEvent> down, up;
            for (KeyEvent k : held) {
                down.push_back(k);
                k.kind = KeyKind::up;
                up.push_back(k);
            }
            out.push_back(std::move(down));
            const int hold = std::clamp(static_cast<int>(number(e, "hold", 1)), 1, 600);
            for (int i = 1; i < hold; ++i) out.emplace_back();
            out.push_back(std::move(up));
        } else if (type == "text") {
            const std::string_view text = text_of(e, "text");
            if (text.empty()) return std::unexpected(std::string("text: needs `text`"));
            out.push_back({InputEvent{TextEvent{std::string(text)}}});
        } else if (type == "wait") {
            const int frames = std::clamp(static_cast<int>(number(e, "frames", 1)), 1, 3600);
            for (int i = 0; i < frames; ++i) out.emplace_back();
        } else {
            return std::unexpected(std::format("`{}` is not an input event (move, click, double_click, down, up, drag, wheel, key, keys, key_down, "
                                               "key_up, text, wait)",
                                               type));
        }
    }
    return out;
}

}  // namespace

std::vector<std::string> lines(const Envelope& envelope, const Value& re, const Value& beside) {
    std::vector<std::string> out;
    for (const spec::Record& r : envelope.records()) {
        const Value::Map* more = r.kind == spec::RecordKind::result ? beside.map() : nullptr;
        if (re.is_null() && !more) {
            out.push_back(r.json());
            continue;
        }
        Value v;
        v.set("kind", spec::name(r.kind));
        if (const Value::Map* m = r.body.map())
            for (const auto& [k, x] : *m) v.set(k, x);
        if (more)
            for (const auto& [k, x] : *more) v.set(k, x);
        if (!re.is_null()) v.set("re", re);
        out.push_back(v.json());
    }
    return out;
}

namespace {

// The operation a policy names the telling by: what `agents.watch` takes out and puts back.
constexpr std::string_view watch_operation = "agents.watch";

// One thing the person did, as the answer says it: what there is to say of it.
Value deed_value(const PersonDeed& deed) {
    Value said;
    said.set("what", deed.what);
    if (!deed.node.empty()) said.set("node", deed.node);
    if (!deed.action.empty()) said.set("action", deed.action);
    if (deed.what == "resize") said.set("size", deed.value);
    else if (!deed.value.is_null()) said.set("value", deed.value);
    if (deed.chars > 0) said.set("chars", static_cast<std::int64_t>(deed.chars));
    if (deed.what == "rest") said.set("seconds", std::round(deed.seconds * 10) / 10);
    if (deed.times > 1) said.set("times", static_cast<std::int64_t>(deed.times));
    if (!deed.taken) said.set("taken", false);
    if (deed.failed) said.set("failed", true);
    if (!deed.built.empty()) said.set("built", deed.built);
    return said;
}

}  // namespace

void offer_watch(Runtime& runtime) {
    if (runtime.verbs().find(watch_operation)) return;
    (void)runtime.verbs().add(
        {.name = std::string(watch_operation), .summary = "Whether your agents are told what you do in this window (`on`)", .effect = Effect::read, .answer = {},
         .args = {{"on", "bool"}}, .person = true},
        [&runtime](const Value& args) -> VerbResult {
            const Value* on = args.get("on");
            if (!on || on->type() != Value::Type::boolean) return std::unexpected(Failure("`agents.watch` takes `on`: true or false"));
            AgentPolicy policy = runtime.agent_access().policy();
            std::vector<std::string> names = policy.user.operations.value_or(std::vector<std::string>{});
            const std::string off = std::format("!{}", watch_operation);
            std::erase(names, off);
            if (!on->as_bool()) names.push_back(off);
            policy.user.operations.reset();
            if (!names.empty()) policy.user.operations = std::move(names);
            runtime.agent_access().set_policy(std::move(policy));
            runtime.forget_person();  // what was done meanwhile is told to no one
            return Value(on->as_bool());
        });
}

bool Protocol::person_watched() const { return runtime_.agent_access().effective(session_.get()).allows(watch_operation); }

bool Protocol::may_read_person() const {
    return person_watched() && (person_records_ || runtime_.agent_access().effective(session_.get()).development_grant);
}

Value Protocol::told(std::string_view actor) {
    ensure_session();
    if (!options_.remote) return {};
    Value out;
    // A review is said to agents, whatever they read of the person: its marks are addressed to them (D-482).
    if (const auto books = runtime_.kernel_books(); books.annotations && books.changes && !actor.starts_with("person:"))
        if (const auto news = books.annotations->news(actor, *books.changes))
            if (auto value = parse_json(*news)) out.set("review", std::move(*value));
    // What the checks of a design found in what this participant changed (D-486).
    if (const std::vector<std::string> found = runtime_.take_checks(meng::agent::participant_of(actor)); !found.empty()) {
        Value::List lines;
        for (const std::string& line : found) lines.push_back(Value(line));
        out.set("checks", Value(std::move(lines)));
    }
    if (!may_read_person()) return out;
    const PersonDid did = runtime_.person_did(meng::agent::participant_of(actor));
    const auto list = [&](std::string_view name, const std::vector<PersonDeed>& deeds) {
        if (deeds.empty()) return;
        Value::List items;
        for (const PersonDeed& deed : deeds) items.push_back(deed_value(deed));
        out.set(name, Value(std::move(items)));
    };
    list("person", did.done);
    list("unanswered", did.unanswered);
    return out;
}

namespace {

// `report: "changes"` (an agent that would otherwise snapshot again to see
// what its step did, W4): the step's answer and, done, the semantic changes
// it made — added, removed, changed node by node — in one round trip.
template <class Step>
Envelope with_changes(Runtime& runtime, semantic::Tree& tree, const Value& req, const Invocation& call, Step step) {
    if (text_of(req, "report") != "changes" || call.dry_run) return step();
    const auto before = tree.snapshot();
    Envelope e = step();
    if (e.exit_code().value_or(1) != spec::exit_code::success) return e;
    // A frame at this very time (as a preview's): what the step made, its
    // reactive updates applied and laid out, before it is read.
    FrameInput still;
    still.time = runtime.now();
    (void)runtime.frame(still);
    // The result stays the last record: its data first, then the changes, then the result
    // (an answer of another shape — notices, logs — goes as it is).
    Envelope out;
    for (const spec::Record& r : e.records()) {
        if (r.kind == spec::RecordKind::result) break;
        if (r.kind != spec::RecordKind::data || !r.body.get("data")) return e;
        out.data(*r.body.get("data"));
    }
    out.data(Value{}.set("changes", semantic::changes_between(before, tree.snapshot())));
    return std::move(out.result(spec::exit_code::success));
}

}  // namespace

Protocol::Protocol(Runtime& runtime, ProtocolOptions options)
    : runtime_(runtime), tree_(runtime), options_(std::move(options)) {
    offer_watch(runtime_);
}

Protocol::~Protocol() = default;

void Protocol::ensure_session() {
    if (!options_.remote || options_.session) {
        session_ = options_.session;
        return;
    }
    auto& access = runtime_.agent_access();
    if (session_access_ == &access) return;
    // A host may have constructed the endpoint before AppSpec::prepare.
    // Rebind only when its instance changes, never on cap/grant revocation.
    session_binding_ = runtime_.agent_access_binding();
    session_access_ = &access;
    session_ = access.open_session(options_.session_limits);
}

std::optional<Envelope> Protocol::denied(const Invocation& given, Effect effect) const {
    if (!given.remote) return std::nullopt;
    Invocation call = given;
    call.access = runtime_.agent_access_binding();
    if (clearance(call.operation, effect, false, call) == openas::Decision::refuse)
        return above_cap(std::format("Agent operation `{}`", call.operation), call);
    return std::nullopt;
}

Value Protocol::waited(bool asked_by, bool holds, bool marked, std::string_view who) {
    Value data = Value{}.set("satisfied", true).set("revision", static_cast<std::int64_t>(tree_.revision()));
    if (asked_by) data.set("by", holds ? "q" : marked ? "review" : "person");
    if (const auto books = runtime_.kernel_books(); marked && books.changes) {
        // Said whole here: not again beside the answer.
        (void)books.annotations->news(who, *books.changes);
        if (auto reviews = parse_json(books.annotations->work(who, *books.changes))) data.set("reviews", std::move(*reviews));
    }
    return data;
}

void Protocol::send(const Reply& reply, const Envelope& envelope, const Value& re, std::string_view who) {
    const Value beside = who.empty() || !envelope.exit_code() ? Value{} : told(who);
    for (const std::string& l : lines(envelope, re, beside)) reply(l);
}

void Protocol::request(std::string_view line, const Reply& reply) {
    mlibs::trace::Span span("request", "agent");
    auto req = parse_json(line);
    if (!req) {
        send(reply, invalid(std::format("the request is not JSON: {}; a request is one JSON object a line", req.error().text()), R"({"op":"snapshot"})"), {});
        return;
    }
    if (!req->map()) {
        send(reply, invalid("a request is a JSON object", R"({"op":"snapshot"})"), {});
        return;
    }
    const Value re = req->get("re") ? *req->get("re") : Value{};
    const std::string_view named = text_of(*req, "actor");
    const auto asker = Actor::parse(named.empty() ? std::string_view(options_.default_actor) : named);
    bool deferred = false;
    Envelope e = handle(*req, re, reply, deferred);
    const auto op = text_of(*req, "op");
    if (op == "clock" || op == "pipeline" || op == "profile" || op == "debug") {
        auto by = Actor::parse(text_of(*req, "actor").empty() ? options_.default_actor : text_of(*req, "actor"));
        if (by && session_ && runtime_.agent_access().effective(session_.get()).development_grant) *by = session_->attribute(*by);
        protocol_log.info("Agent control {} by {}: exit={}", op, by ? by->text() : "invalid-actor", e.exit_code().value_or(-1));
    }
    if (!deferred) send(reply, e, re, asker ? asker->text() : std::string());
}

Envelope Protocol::handle(const Value& req, const Value& re, const Reply& reply, bool& deferred) {
    const std::string_view op = text_of(req, "op");
    Envelope e;
    ensure_session();
    // Who asks, with what: the actor, the answer, the arguments, a dry run.
    auto invocation = [&](const Value& from) -> std::expected<Invocation, Envelope> {
        Invocation call;
        if (const Value* a = from.get("args")) call.args = *a;
        call.answer = std::string(text_of(from, "answer"));
        if (call.answer.empty()) call.answer = std::string(text_of(req, "answer"));
        const std::string_view actor = text_of(req, "actor");
        auto parsed = Actor::parse(actor.empty() ? std::string_view(options_.default_actor) : actor);
        if (!parsed)
            return std::unexpected(invalid(std::format("`{}` is not an actor", actor), "kind:name[;via=kind:name], e.g. agent:planner;via=person:alice"));
        call.actor = std::move(*parsed);
        call.access = runtime_.agent_access_binding();
        call.session = session_;
        call.operation = std::string(op);
        call.remote = options_.remote;  // over the bus: whatever actor it names (S-10)
        if (const Value* d = req.get("dry_run")) call.dry_run = d->as_bool();  // only what would happen (S-13)
        return call;
    };
    auto current = invocation(req);
    if (!current) return current.error();
    if (const auto* entry = entry_of(op); entry && op != "describe")
        if (auto stopped = denied(*current, operation_effect(*entry, req))) return std::move(*stopped);
    if (op == "describe") {
        Value::List ops;
        for (const auto& entry : catalog) ops.emplace_back(wire_name(entry));
        Value d;
        d.set("interface", interface_name).set("spec", spec::version).set("app", options_.app).set("operations", Value(std::move(ops)));
        // Where the process shows several windows: which this endpoint is of, and where each one's is.
        if (options_.windows) {
            d.set("window", options_.window);
            Value::List shown;
            for (const WindowInfo& w : options_.windows())
                shown.push_back(Value{}.set("name", w.name).set("endpoint", w.endpoint).set("title", w.title).set("parent", w.parent).set("focused", w.focused));
            d.set("windows", Value(std::move(shown)));
        }
        // What the endpoint is and the tasks to begin with (D-186), as the tool kernel's `describe` gives a catalog's
        // guide: an agent that knows nothing of it reads where to start here, not only the operations' names.
        d.set("about", std::string(guide.about));
        Value::List tasks;
        for (const meng::agent::control::Task& task : guide.tasks) {
            Value::List steps;
            for (const std::string_view step : task.steps) steps.push_back(parse_json(step).value_or(Value{}));
            tasks.push_back(Value{}.set("name", std::string(task.name)).set("summary", std::string(task.summary)).set("steps", Value(std::move(steps))));
        }
        d.set("tasks", Value(std::move(tasks)));
        d.set("revision", static_cast<std::int64_t>(runtime_.semantic_revision()));
        d.set("capture", static_cast<bool>(options_.capture));
        const auto state = runtime_.agent_access().effective(session_.get());
        Value policy = state.to_value();
        constexpr std::array<std::string_view, 4> mutable_controls{"clock", "pipeline", "profile", "debug"};
        const bool preauthorized_control = state.enabled && state.development_grant && state.cap.allows(openas::Effect::reversible) &&
            std::ranges::any_of(mutable_controls, [&](std::string_view name) { return state.allows(name); });
        policy.set("binding", runtime_.agent_access_binding() ? "instance" : "legacy-global")
            .set("transport_input", options_.input)
            .set("input", options_.input && state.allows("input") && state.cap.allows(openas::Effect::reversible))
            .set("development_controls", preauthorized_control)
            .set("development_controls_meaning", "At least one mutable control is preauthorized by this development session; not all controls. "
                "Published or explicitly granted configurations use per-operation decisions.");
        if (session_) policy.set("session_owner", session_->owner());
        Value::List permissions;
        for (const auto& entry : catalog) {
            const std::string_view name = wire_name(entry);
            Value permission;
            const bool allowed = name == "describe" || (!denied(Invocation{.actor = current->actor, .remote = options_.remote,
                .access = current->access, .session = session_, .operation = std::string(name)},
                operation_effect(entry, Value{})) && (name != "input" || options_.input));
            permission.set("operation", name).set("allowed", allowed);
            if (!allowed) permission.set("reason", !state.session_valid ? "session-invalid" :
                !state.enabled ? "disabled" : name == "input" && !options_.input ? "host-input-disabled" :
                !state.allows(name) ? "restricted-by-layer" : "above-cap");
            permissions.push_back(std::move(permission));
        }
        policy.set("operations", Value(std::move(permissions)));
        d.set("agent_policy", std::move(policy));
        // What the person does in the window (D-472): told with every answer, or why not.
        const bool watched = person_watched(), told_now = may_read_person();
        d.set("person", Value{}.set("watched", watched).set("told", told_now).set("how",
            told_now ? "each answer's result says what the person did since your last request (`person`; presses on what looks like a control and took nothing "
                       "in `unanswered`); `wait` with `person: true` waits for it"
            : !watched ? "the person turned it off for this window (`agents.watch`)"
                       : "their input is theirs outside development: ask them, then send `wait` {\"person\": true} with answer: \"yes\""));
        // The application's verbs: what ui_invoke / invoke can name, with what they take.
        Value::List verbs;
        for (const VerbDesc* v : runtime_.verbs().list()) {
            Value args = Value(Value::Map{});
            for (const auto& [n, t] : v->args) args.set(n, t);
            Value one;
            one.set("name", v->name).set("summary", v->summary).set("effect", spec::name(v->effect)).set("args", std::move(args));
            if (!v->answer.empty()) one.set("answer", v->answer);
            if (v->person) one.set("person", true);
            if (v->undoable) one.set("undoable", true);
            const auto decision = runtime_.agent_access().decide(v->name, v->effect, v->person, current->actor, session_.get(), "invoke");
            one.set("agent_decision", decision == openas::Decision::run ? "run" : decision == openas::Decision::ask ? "needs-answer" : "refused");
            verbs.push_back(std::move(one));
        }
        d.set("verbs", Value(std::move(verbs)));
        // What writing for this application takes (W3, D-145): the builders, natives and tokens, from the
        // same source as its TypeScript declarations.
        if (const Value* api = req.get("api"); api && api->as_bool()) d.set("api", api_of(runtime_));
        return e.data(std::move(d)).result(spec::exit_code::success);
    }
    if (op == "snapshot") {
        semantic::SnapshotOptions o;
        o.root = std::string(text_of(req, "root"));
        if (const Value* v = req.get("depth")) o.depth = static_cast<int>(v->as_int(-1));
        if (const Value* v = req.get("interactive")) o.interactive = v->as_bool();
        if (const Value* v = req.get("offset")) o.offset = static_cast<std::size_t>(std::max<std::int64_t>(0, v->as_int()));
        if (const Value* v = req.get("limit")) o.limit = static_cast<std::size_t>(std::max<std::int64_t>(0, v->as_int()));
        // A node's child ids bounded unless asked otherwise (0: all): a list of thirty thousand rows answers with
        // its first 256 and how many there are, the rest paged with `root`.
        o.children_limit = default_children_limit;
        if (const Value* v = req.get("children_limit")) o.children_limit = static_cast<std::size_t>(std::max<std::int64_t>(0, v->as_int()));
        if (!o.root.empty() && !tree_.node(o.root)) {
            e.error(spec::error_code::not_found, std::format("no node '{}'", o.root)).result(spec::exit_code::failure);
            return e;
        }
        return e.data(tree_.snapshot(o).to_value()).result(spec::exit_code::success);
    }
    if (op == "changes") {
        return e.data(spec::to_value(tree_.changes())).result(spec::exit_code::success);
    }
    if (op == "find") {
        const Value* q = req.get("q");
        if (!q) return invalid("`find` needs a query `q`", R"({"op":"find","q":{"role":"button","name":"Save*"}})");
        auto query = semantic::Query::parse(*q);
        if (!query) return invalid(query.error().message);
        Value::List nodes;
        const auto found = tree_.find(*query);
        for (const spec::SemanticNode& n : found) nodes.push_back(spec::to_value(n));
        // What follows: the first one acted on (its first action) and seen as drawn; nothing found, the tree to ask again.
        Value::List ways;
        if (found.empty()) ways.push_back(way("what there is, to ask for otherwise", Value{}.set("op", "snapshot")));
        else {
            const spec::SemanticNode& first = found.front();
            if (!first.actions.empty()) ways.push_back(way("the first found, its first action", Value{}.set("op", "act").set("node", first.id).set("action", first.actions.front().name)));
            ways.push_back(way("the first found, as drawn", Value{}.set("op", "capture").set("node", first.id)));
        }
        return e.data(Value{}.set("nodes", Value(std::move(nodes)))).result(spec::exit_code::success, next_of(std::move(ways)));
    }
    if (op == "act" && req.get("steps")) {
        // Several actions in order, in one request (C7): each as `act` alone — its own effect, answer and history —
        // for what a transaction cannot hold; those done stay done, and what must hold after is checked.
        constexpr std::string_view example =
            R"({"op":"act","steps":[{"node":"main/compose","action":"set_value","args":{"value":"Milk"}},{"node":"main/add","action":"activate"}],"expect":[{"q":{"name":"Milk"}}]})";
        auto list = steps_of(req, "act", example);
        if (!list) return std::move(list.error());
        auto expect = expectations_of(req, example);
        if (!expect) return std::move(expect.error());
        auto call = invocation(req);
        if (!call) return call.error();
        call->args = {};
        call->answer.clear();  // the person's answer is a step's own: one answer never approves the rest
        return with_changes(runtime_, tree_, req, *call, [&] { return tree_.sequence(*list, *call, *expect); });
    }
    if (op == "act") {
        const std::string_view node = text_of(req, "node");
        const std::string_view action = text_of(req, "action");
        if (node.empty() || action.empty())
            return invalid("`act` needs `node` and `action`", R"({"op":"act","node":"main/save","action":"activate","dry_run":false})");
        auto call = invocation(req);
        if (!call) return call.error();
        return with_changes(runtime_, tree_, req, *call, [&] { return tree_.act(node, action, *call); });
    }
    if (op == "invoke") {
        // An application verb (S-1 as for a person's: an irreversible or
        // external one needs its answer).
        const std::string_view verb = text_of(req, "verb");
        if (verb.empty()) return invalid("`invoke` needs a `verb`", R"({"op":"invoke","verb":"notes.new","args":{"title":"Today"}})");
        auto call = invocation(req);
        if (!call) return call.error();
        return with_changes(runtime_, tree_, req, *call, [&] { return runtime_.invoke(verb, *call); });
    }
    if (op == "undo" || op == "redo") {
        // The history of a scope (S-12): the window's, or a node's with `undo_scope`.
        const std::string_view scope = text_of(req, "scope");
        auto call = invocation(req);
        if (!call) return call.error();
        call->args = {};
        return tree_.act(scope.empty() ? std::string_view("app") : scope, op, *call);
    }
    if (op == "state") return e.data(tree_.state()).result(spec::exit_code::success);
    if (op == "restore") {
        const Value* state = req.get("state");
        if (!state || !state->map()) return invalid("`restore` needs `state`: what `state` answered", R"({"op":"restore","state":{"nodes":[{"id":"main/name","role":"text_box","value":"Ada"}]}})");
        auto call = invocation(req);
        if (!call) return call.error();
        return e.data(tree_.restore(*state, *call)).result(spec::exit_code::success);
    }
    if (op == "history") {
        const std::string_view scope = text_of(req, "scope");
        if (const std::string_view subject = text_of(req, "subject"); !subject.empty() && subject != "ui")
            return invalid(std::format("`history` is the window's; what changed in `{}`, and whose it was, is its `changes`", subject), std::format(R"({{"op":"changes","subject":"{}"}})", subject));
        NodeId n = scope.empty() ? runtime_.root() : runtime_.find(scope);
        if (!runtime_.valid(n)) {
            e.error(spec::error_code::not_found, std::format("no node '{}'", scope)).result(spec::exit_code::failure);
            return e;
        }
        // A node's own history is its scope's: the nearest around it.
        return e.data(history_value(runtime_.history(runtime_.undo_scope(n)))).result(spec::exit_code::success);
    }
    if (op == "transaction") {
        // Steps performed as one (S-13): all done, or all taken back — and what must hold after, checked (C7).
        constexpr std::string_view example =
            R"({"op":"transaction","label":"rename","steps":[{"node":"main/title","action":"set_value","args":{"value":"Plan"}},{"node":"main/done","action":"toggle"}],"expect":[{"q":{"id":"main/done","state":["checked"]}}]})";
        auto list = steps_of(req, "transaction", example);
        if (!list) return std::move(list.error());
        auto expect = expectations_of(req, example);
        if (!expect) return std::move(expect.error());
        auto call = invocation(Value{});
        if (!call) return call.error();
        return with_changes(runtime_, tree_, req, *call, [&] { return tree_.transaction(*list, *call, std::string(text_of(req, "label")), *expect); });
    }
    if (op == "preview") {
        // What the steps would make, shown before it is allowed (Part 2 §4.1, A): the picture now and the
        // picture after, the semantic changes, the steps that would ask the person (shown, not done) —
        // and after it all, the interface as it was.
        const Value* steps = req.get("steps");
        constexpr std::string_view example =
            R"({"op":"preview","steps":[{"node":"main/title","action":"set_value","args":{"value":"Plan"}},{"node":"main/publish","action":"activate"}]})";
        if (!steps || !steps->list() || steps->list()->empty()) return invalid("`preview` needs `steps`: a list of {node, action, args}", example);
        std::vector<semantic::Step> list;
        for (const Value& st : *steps->list()) {
            if (!st.map() || text_of(st, "node").empty() || text_of(st, "action").empty()) return invalid("each step names its `node` and `action`", example);
            list.push_back({std::string(text_of(st, "node")), std::string(text_of(st, "action")), st.get("args") ? *st.get("args") : Value{},
                            std::string(text_of(st, "answer"))});
        }
        auto call = invocation(Value{});
        if (!call) return call.error();
        const Rect region{0, 0, runtime_.size().width, runtime_.size().height};
        const bool pictures = static_cast<bool>(options_.capture) && !(req.get("pictures") && !req.get("pictures")->as_bool());
        auto picture = [&]() -> Value {
            if (!pictures) return Value{};
            auto png = options_.capture(region);
            if (!png) return Value{}.set("error", png.error().message);
            return Value{}.set("format", "png").set("base64", mlibs::base64::encode(*png));
        };
        Value before = picture();
        Envelope shown = tree_.preview(list, *call, [&] { return picture(); });
        if (const Value* d = shown.data_value()) {
            Value data(Value::Map{});
            if (d->map())
                for (const auto& [key, value] : *d->map())
                    if (key != "seen") data.set(key, value);
            if (pictures) {
                data.set("before", std::move(before));
                if (const Value* seen = d->get("seen")) data.set("after", *seen);
            }
            Envelope out;
            for (const spec::Record& r : shown.records())
                if (r.kind == spec::RecordKind::error && r.body.get("text"))
                    out.error(r.body.get("code") ? std::string(r.body.get("code")->as_string()) : std::string(spec::error_code::failed),
                              std::string(r.body.get("text")->as_string()));
            return out.data(std::move(data)).result(shown.exit_code().value_or(spec::exit_code::success));
        }
        return shown;
    }
    if (op == "record") {
        // A recording a fresh instance replays to the same bytes (W12): every frame since the recorder kept
        // everything, its time and its input, and what it ended as — the tree's hash and the pixels'.
        if (runtime_.record_level() != RecordLevel::full)
            return e.error(spec::error_code::failed, "the recorder keeps every frame only at full (development mode)").result(spec::exit_code::failure);
        if (current->answer == "yes") person_records_ = true;
        if (!person_watched())
            return e.error(spec::error_code::refused, "a recording holds what the person did and typed, and they turned off what agents see of it (`agents.watch`)")
                .result(spec::exit_code::failure);
        if (!may_read_person())
            return e.error(spec::error_code::needs_answer, "a recording holds what the person did and typed: ask them, then send answer: \"yes\"")
                .result(spec::exit_code::needs_answer);
        Value scenario = runtime_.input_scenario();
        scenario.set("app", options_.app);
        Value expect;
        expect.set("tree", tree_hash(tree_));
        // The pixels' hash where the program has captures (a terminal's has none: the tree alone).
        if (const CaptureService* pictures = captures(); options_.capture && pictures)
            if (auto png = options_.capture(Rect{0, 0, runtime_.size().width, runtime_.size().height}))
                if (auto hash = pictures->pixels_hash(*png)) expect.set("pixels", *hash);
        scenario.set("expect", std::move(expect));
        return e.data(std::move(scenario)).result(spec::exit_code::success);
    }
    if (op == "reload") {
        // Agent hot reload (W2): what a saved file changed, said so that no screenshot need be compared — the
        // semantic changes (the reloader's), where the pixels changed (that region before and after) and the
        // motion it started, sampled over time with the clock held.
        const bool last = req.get("last") && req.get("last")->as_bool();
        // Pictures where the program has captures to read them with (a terminal's has none: the semantic changes alone).
        const CaptureService* coder = captures();
        const bool pictures = static_cast<bool>(options_.capture) && coder && !last && !(req.get("pictures") && !req.get("pictures")->as_bool());
        const Rect window{0, 0, runtime_.size().width, runtime_.size().height};
        mlibs::image::Image before;
        if (pictures)
            if (auto png = options_.capture(window))
                if (auto decoded = coder->decode(*png)) before = std::move(*decoded);
        auto answer = runtime_.reload_sources(req);
        if (!answer) return failed(e, {answer.error().kind(), answer.error().message, std::string(answer.error().way())});
        const Value* reloaded = answer->get("reloaded");
        if (!pictures || before.empty() || !reloaded || !reloaded->list() || reloaded->list()->empty())
            return e.data(std::move(*answer)).result(spec::exit_code::success);
        Reload sampling{.re = re, .reply = reply, .answer = std::move(*answer), .before = before, .previous = std::move(before), .who = current->actor.text()};
        if (const Value* every = req.get("every"); every && every->is_number()) sampling.every = std::clamp(every->as_double(), 1.0 / 240, 1.0);
        if (const Value* samples = req.get("samples"); samples && samples->is_number()) sampling.left = std::clamp(static_cast<int>(samples->as_int()), 1, 120);
        sampling.held = !runtime_.time_state().controlled;
        if (sampling.held) runtime_.pause_time(true);
        reloads_.push_back(std::move(sampling));
        deferred = true;
        runtime_.request_frame();
        return e;
    }
    if (op == "wait") {
        // The condition's fields sit in the request itself: q, absent, settled; `person`: or until the person has
        // done something this participant was not told of (D-472), `review`: or until a review's marks wait for them
        // (D-483), whichever comes first.
        const bool person = req.get("person") && req.get("person")->as_bool();
        const bool review = req.get("review") && req.get("review")->as_bool();
        Value fields = Value(Value::Map{});
        for (std::string_view k : {"q", "absent", "settled"})
            if (const Value* v = req.get(k)) fields.set(k, *v);
        std::optional<semantic::Condition> condition;
        if ((!person && !review) || !fields.map()->empty()) {
            auto parsed = semantic::Condition::parse(fields);
            if (!parsed) return invalid(parsed.error().message, R"({"op":"wait","q":{"id":"main/toast"},"settled":true,"timeout":5})");
            condition = std::move(*parsed);
        }
        if (person) {
            if (current->answer == "yes") person_records_ = true;
            if (!person_watched())
                return e.error(spec::error_code::refused, "the person turned off what agents see of what they do in this window (`agents.watch`)")
                    .result(spec::exit_code::failure);
            if (!may_read_person())
                return e.error(spec::error_code::needs_answer, "what the person does is theirs outside development: ask them, then send this again with answer: \"yes\"")
                    .result(spec::exit_code::needs_answer);
        }
        const double timeout = req.get("timeout") ? req.get("timeout")->as_double(options_.default_timeout) : options_.default_timeout;
        const bool holds = condition && tree_.check(*condition).satisfied;
        const std::string who = current->actor.text();
        const auto books = runtime_.kernel_books();
        const bool marked = review && books.annotations && books.annotations->awaits(who);
        if (holds || marked || (person && runtime_.person_has_done(meng::agent::participant_of(who))))
            return e.data(waited(person || review, holds, marked, who)).result(spec::exit_code::success);
        deferred = true;
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(std::max(0.0, timeout)));
        waits_.push_back({std::move(condition), person, review, re, deadline, reply, *current});
        runtime_.request_frame();
        return e;
    }
    if (op == "capture") {
        const std::string_view format = text_of(req, "format");
        if (!format.empty() && format != "png" && format != "svg")
            return invalid("`format` is png (pixels, the default) or svg (vectors, the nodes marked)", R"({"op":"capture","format":"svg"})");
        if (format == "svg" && !options_.capture_svg) {
            e.error(spec::error_code::refused, "this host gives no vector picture: capture as png").result(spec::exit_code::failure);
            return e;
        }
        if (format != "svg" && !options_.capture) {
            e.error(spec::error_code::refused, "this host does not render (headless without a renderer)").result(spec::exit_code::failure);
            return e;
        }
        Rect region{0, 0, runtime_.size().width, runtime_.size().height};
        if (const std::string_view id = text_of(req, "node"); !id.empty()) {
            NodeId n = runtime_.find(id);
            if (!runtime_.valid(n)) {
                e.error(spec::error_code::not_found, std::format("no node '{}'", id)).result(spec::exit_code::failure);
                return e;
            }
            region = runtime_.screen_bounds(n);
        }
        // A part of it, to look closer (a hand, a joint): [x, y, width, height], from the node's corner (or the window's).
        if (const Value* r = req.get("region")) {
            const Value::List* l = r->list();
            if (!l || l->size() != 4 || !std::ranges::all_of(*l, [](const Value& v) { return v.is_number(); }))
                return invalid("`region` is [x, y, width, height] in logical pixels", R"({"op":"capture","region":[100,80,200,150]})");
            const Rect want{region.x + static_cast<float>((*l)[0].as_double()), region.y + static_cast<float>((*l)[1].as_double()),
                            static_cast<float>((*l)[2].as_double()), static_cast<float>((*l)[3].as_double())};
            const float x0 = std::max(want.x, region.x), y0 = std::max(want.y, region.y);
            const float x1 = std::min(want.x + want.width, region.x + region.width), y1 = std::min(want.y + want.height, region.y + region.height);
            if (!(x1 > x0 && y1 > y0)) return invalid("`region` lies outside what is captured", R"({"op":"capture","region":[100,80,200,150]})");
            region = {x0, y0, x1 - x0, y1 - y0};
        }
        if (format == "svg") {
            auto picture = options_.capture_svg(region);
            if (!picture) return failed(e, {picture.error().kind(), picture.error().message, std::string(picture.error().way())});
            Value::List islands;
            for (const VectorIsland& island : picture->islands) {
                Value one;
                one.set("why", island.why)
                    .set("bounds", Value(Value::List{Value(island.bounds.x), Value(island.bounds.y), Value(island.bounds.width), Value(island.bounds.height)}));
                islands.push_back(std::move(one));
            }
            Value d;
            d.set("format", "svg").set("bounds", Value(Value::List{Value(region.x), Value(region.y), Value(region.width), Value(region.height)}));
            d.set("svg", std::move(picture->svg)).set("islands", Value(std::move(islands)));
            return e.data(std::move(d)).result(spec::exit_code::success);
        }
        auto png = options_.capture(region);
        if (!png) return failed(e, {png.error().kind(), png.error().message, std::string(png.error().way())});
        Value d;
        d.set("format", "png").set("bounds", Value(Value::List{Value(region.x), Value(region.y), Value(region.width), Value(region.height)}));
        d.set("base64", mlibs::base64::encode(*png));
        // What follows a picture: which node drew a place of it (its middle), and why it is there.
        const Value middle(Value::List{Value(region.x + region.width / 2), Value(region.y + region.height / 2)});
        return e.data(std::move(d)).result(spec::exit_code::success, next_of({way("which node drew its middle, and the steps that put it there", Value{}.set("op", "drew").set("at", middle))}));
    }
    if (op == "input") {
        // A person's input, as their devices give it, delivered a frame at a
        // time; answered once the last of it has been through a frame, with
        // what each press hit and the actions it performed.
        if (!options_.input) {
            e.error(spec::error_code::refused,
                    "this application takes no input from agents (AppSpec::agent_input off, or --no-agent-input): act on its nodes instead")
                .result(spec::exit_code::failure);
            return e;
        }
        const Value* events = req.get("events");
        if (!events) return invalid("`input` needs `events`", input_example);
        const std::string_view device = text_of(req, "device");
        if (!device.empty() && device != "virtual" && device != "system")
            return invalid(std::format("`{}` is not a device: \"virtual\" (yours, the default) or \"system\" (the person's)", device), input_example);
        // The system's devices move the person's pointer and focus: what an interface test does, in development.
        if (device == "system" && !runtime_.agent_access().effective(session_.get()).development_grant) {
            e.error(spec::error_code::refused, "input as the system's devices would give it is a development tool",
                    helps(R"({"op":"input","events":[{"type":"click","node":"main/save"}]})", "your own pointer and focus, without `device`"))
                .result(spec::exit_code::failure);
            return e;
        }
        auto frames = frames_of(*events, runtime_);
        if (!frames) return invalid(frames.error(), input_example);
        auto call = invocation(req);
        if (!call) return call.error();
        // What the input does is the agent's, through the input (openas §2.7).
        Actor by = call->actor;
        by.via.emplace_back("service:input");
        deferred = true;
        static std::atomic<std::uint64_t> orders{0};
        deliveries_.push_back({re, reply, std::move(by), std::move(*frames), 0, runtime_.action_journal().size(), {}, *call,
                               device == "system" ? InputFrom::system_devices : InputFrom::virtual_devices, ++orders, {}});
        runtime_.request_frame();
        return e;
    }
    if (op == "intend") {
        // What the agent is about to do, or hands back with (openas §4.4, §5.3): said to the person —
        // its presence shows it — before it acts or as it stops; nothing in the application changes. What it is about to
        // do is under way from now on, and it is seen where that is (D-470).
        const Value* text = req.get("text");
        if (!text || text->type() != Value::Type::text)
            return invalid("`intend` needs `text`: what it is about to do (or, with hands_back, what it did and what is left); \"\" withdraws it",
                           R"({"op":"intend","text":"Sort the list by date, then remove the duplicates","node":"main/list"})");
        const bool hands_back = req.get("hands_back") && req.get("hands_back")->as_bool(), says = !text->as_string().empty();
        std::string about(text_of(req, "node"));
        // Or a place of a domain's, as `point` says one: `subject` and `at`, the address in it.
        const std::string subject(text_of(req, "subject")), place(text_of(req, "at"));
        if (!subject.empty() || !place.empty()) {
            if (!about.empty() || subject.empty() || place.empty())
                return invalid("`intend` says where by `node` (the interface's) or by `subject` and `at` (a domain's place), one of the two",
                               R"({"op":"intend","text":"Warm the key light","subject":"world","at":"lights/key"})");
            std::string served = "ui";
            bool known = subject == "ui";
            for (const meng::agent::Subject* held : runtime_.subjects()) {
                served += std::format(", {}", held->name());
                known = known || held->name() == subject;
            }
            if (!known) {
                e.error(spec::error_code::not_found, std::format("no subject here is named `{}`: there are {}", subject, served),
                        helps(R"({"op":"subjects"})", "what this process serves"))
                    .result(spec::exit_code::failure);
                return e;
            }
            if (subject == "ui") about = place;
        }
        const bool elsewhere = !subject.empty() && subject != "ui";
        const NodeId node = about.empty() ? NodeId{} : runtime_.find(about);
        const std::string at = runtime_.valid(node) ? runtime_.path(node) : std::string();
        runtime_.note({.actor = current->actor.text(), .text = std::string(text->as_string()), .node = at, .hands_back = hands_back, .under_way = says && !hands_back});
        // What it is about to do there is seen as its place for a while (D-488), and refuses no one.
        if (says && !hands_back && !at.empty() && current->actor.kind != "person")
            (void)runtime_.claim({.part = at, .intent = std::string(text->as_string()), .seconds = 30, .kind = meng::agent::ClaimKind::work}, current->actor);
        if (const auto book = runtime_.kernel_books().presence; book && (elsewhere || !at.empty()) && says)
            book->point(meng::agent::participant_of(current->actor.text()),
                        meng::agent::Pointed{.target = {elsewhere ? subject : "ui", elsewhere ? place : at}, .place = {}, .time = {}, .doing = {}}, runtime_.now().count());
        const std::string shown = elsewhere ? std::format("{}/{}", subject, place) : at;
        e.data(Value{}.set("said", says).set("hands_back", hands_back).set("shown_at", shown.empty() ? Value{} : Value(shown)));
        if (!about.empty() && at.empty()) e.notice(std::format("no node `{}`: what you say is shown without a place", about));
        return e.result(spec::exit_code::success);
    }
    if (op == "claim" || op == "release" || op == "claims") {
        // Claims (D-160): a part held while an actor designs it.
        const auto claim_value = [&](const meng::agent::Claim& held) {
            return Value{}
                .set("node", held.part)
                .set("property", held.property)
                .set("subtree", held.subtree)
                .set("actor", held.actor)
                .set("intent", held.intent)
                .set("kind", held.kind == meng::agent::ClaimKind::work ? "working" : "claim")  // working: refuses no one
                .set("seconds_left", std::max(0.0, held.until - runtime_.now().count()));
        };
        if (op == "claims") {
            Value::List held;
            for (const meng::agent::Claim& one : runtime_.claims()) held.push_back(claim_value(one));
            // … and what is held of the subjects beside the window: its place as `<subject>/<address>`.
            if (const auto book = runtime_.kernel_books().claims)
                for (const meng::agent::Claim& one : book->held(runtime_.now().count())) held.push_back(claim_value(one));
            return e.data(Value{}.set("claims", Value(std::move(held)))).result(spec::exit_code::success);
        }
        const std::string_view node = text_of(req, "node");
        if (node.empty())
            return invalid(std::format("`{}` needs `node`: the part's path (with `property` for one of its properties, `subtree` for all inside it)", op),
                           R"({"op":"claim","node":"main/settings/notifications","subtree":true,"intent":"redesigning the notifications","seconds":60})");
        if (op == "release") {
            const bool let_go = runtime_.release_claim(node, text_of(req, "property"), current->actor);
            return e.data(Value{}.set("released", let_go)).result(let_go ? spec::exit_code::success : spec::exit_code::failure);
        }
        if (!runtime_.valid(runtime_.find(node))) {
            e.error(spec::error_code::not_found, std::format("no node '{}' to claim", node)).result(spec::exit_code::failure);
            return e;
        }
        meng::agent::ClaimRequest request{.part = std::string(node), .property = std::string(text_of(req, "property")),
                             .subtree = req.get("subtree") && req.get("subtree")->as_bool(), .intent = std::string(text_of(req, "intent"))};
        if (const Value* seconds = req.get("seconds"); seconds && seconds->is_number()) request.seconds = seconds->as_double();
        auto made = runtime_.claim(request, current->actor);
        if (!made) {
            e.error(spec::error_code::conflict,
                    std::format("{} holds '{}'{} ({}): claim another part, or after it", made.error().actor, made.error().part,
                                made.error().property.empty() ? "" : "." + made.error().property, made.error().intent.empty() ? "it said nothing" : made.error().intent),
                    claim_value(made.error()).set("retry_after", std::max(0.0, made.error().until - runtime_.now().count())))
                .result(spec::exit_code::failure);
            return e;
        }
        return e.data(claim_value(*made)).result(spec::exit_code::success);
    }
    if (op == "timeline" || op == "explain") {
        // What input did (D-148): the interaction recorder's records, and a press explained — the facts
        // of "I clicked and nothing happened", not the person's account of them.
        constexpr std::array levels{"off", "errors", "actions", "interactions", "full"};
        const std::string level = levels[static_cast<std::size_t>(runtime_.record_level())];
        auto record_value = [](const InteractionRecord& r) {
            Value v;
            v.set("cause", static_cast<double>(r.cause)).set("at", r.at).set("kind", r.kind).set("text", r.text).set("actor", r.actor);
            if (!r.node.empty()) v.set("node", r.node);
            if (r.position) v.set("position", Value(Value::List{Value(r.position->x), Value(r.position->y)}));
            return v;
        };
        // A person's input is theirs (D-148, W12): outside development, an agent reads it once the person
        // has said yes (`answer: "yes"`, then for the rest of the session); its own input it always reads.
        if (current->answer == "yes") person_records_ = true;
        const bool may_read_people = may_read_person();
        const auto a_persons = [](const InteractionRecord& r) { return r.actor.starts_with("person:"); };
        constexpr std::string_view ask = "the person's input is theirs to show: ask them, then send the request again with answer: \"yes\"";
        if (op == "timeline") {
            const auto since = static_cast<std::uint64_t>(req.get("since") ? std::max<std::int64_t>(0, req.get("since")->as_int()) : 0);
            const auto limit = static_cast<std::size_t>(req.get("limit") ? std::clamp<std::int64_t>(req.get("limit")->as_int(), 1, 4096) : 200);
            auto records = runtime_.interactions(since);
            if (records.size() > limit) records.erase(records.begin(), records.end() - static_cast<std::ptrdiff_t>(limit));
            const double last = records.empty() ? static_cast<double>(since) : static_cast<double>(records.back().cause);
            std::size_t withheld = 0;
            Value::List list;
            for (const auto& r : records) {
                if (!may_read_people && a_persons(r)) {
                    ++withheld;
                    continue;
                }
                list.push_back(record_value(r));
            }
            // What was done, whoever did it and whatever led to it — a press, a key, an agent's request: the
            // action journal, kept at every level of the recorder. Each names its actor (D-174: who acted is in
            // the model); one that came of an input event carries its cause.
            const auto after = static_cast<std::uint64_t>(req.get("after") ? std::max<std::int64_t>(0, req.get("after")->as_int()) : 0);
            const auto journal = runtime_.action_journal();
            Value::List actions;
            for (std::size_t index = journal.size() > limit ? journal.size() - limit : 0; index < journal.size(); ++index) {
                const ActionEntry& done = journal[index];
                if (done.id <= after) continue;
                if (!may_read_people && done.actor.starts_with("person:")) {
                    ++withheld;
                    continue;
                }
                Value one = Value{}
                                .set("id", static_cast<double>(done.id))
                                .set("at", done.at)
                                .set("node", done.path)
                                .set("action", done.action)
                                .set("actor", done.actor)
                                .set("exitCode", static_cast<std::int64_t>(done.exit_code));
                if (done.cause) one.set("cause", static_cast<double>(done.cause));
                actions.push_back(std::move(one));
            }
            Value data = Value{}.set("level", level).set("records", Value(std::move(list))).set("last", last).set("actions", Value(std::move(actions)));
            if (!withheld) return e.data(std::move(data)).result(spec::exit_code::success);
            data.set("withheld", static_cast<double>(withheld));
            if (!person_watched())
                return e.data(std::move(data))
                    .error(spec::error_code::refused, std::format("{} of the person's records withheld: they turned off what agents see (`agents.watch`)", withheld))
                    .result(spec::exit_code::failure);
            return e.data(std::move(data))
                .error(spec::error_code::needs_answer, std::format("{} of the person's records withheld: {}", withheld, ask))
                .result(spec::exit_code::needs_answer);
        }
        constexpr std::string_view example = R"({"op":"explain","at":[120,48]})";
        std::optional<Point> at;
        if (const Value* p = req.get("at")) {
            if (!p->list() || p->list()->size() != 2 || !(*p->list())[0].is_number() || !(*p->list())[1].is_number())
                return invalid("`at` is [x, y] in logical pixels", example);
            at = Point{static_cast<float>((*p->list())[0].as_double()), static_cast<float>((*p->list())[1].as_double())};
        }
        const auto cause = static_cast<std::uint64_t>(req.get("cause") ? std::max<std::int64_t>(0, req.get("cause")->as_int()) : 0);
        if (!at && !cause) return invalid("`explain` needs `at` (where the press was) or `cause` (its number, from `timeline`)", example);
        const auto found = runtime_.explain(at, cause);
        if (!found)
            return e.data(Value{}.set("found", false).set("level", level).set("why", level == "off" || level == "errors"
                                                                                      ? "no press is recorded there: the recorder keeps " + level + " (development mode keeps everything)"
                                                                                      : std::string("no press is recorded there")))
                .result(spec::exit_code::success);
        if (!person_watched() && std::ranges::any_of(found->records, a_persons))
            return e.data(Value{}.set("found", true).set("cause", static_cast<double>(found->cause)).set("withheld", true))
                .error(spec::error_code::refused, "a press of the person's, and they turned off what agents see of it (`agents.watch`)")
                .result(spec::exit_code::failure);
        if (!may_read_people && std::ranges::any_of(found->records, a_persons))
            return e.data(Value{}.set("found", true).set("cause", static_cast<double>(found->cause)).set("withheld", true))
                .error(spec::error_code::needs_answer, std::format("a press of the person's: {}", ask))
                .result(spec::exit_code::needs_answer);
        Value::List records, actions;
        for (const auto& r : found->records) records.push_back(record_value(r));
        for (const auto& a : found->actions)
            actions.push_back(Value{}.set("node", a.path).set("action", a.action).set("actor", a.actor).set("exit_code", a.exit_code));
        return e.data(Value{}
                          .set("found", true)
                          .set("cause", static_cast<double>(found->cause))
                          .set("summary", found->summary)
                          .set("records", Value(std::move(records)))
                          .set("actions", Value(std::move(actions))))
            .result(spec::exit_code::success);
    }
    // ── development: inspection, statistics, profiling, logs, debug overlays ──
    if (op == "drew") {
        // What drew a pixel (Part 2 §4.1, B): the node its colour came from, the nodes it sits in, and
        // where in the program each was built — from the picture to the line to change.
        const Value* at = req.get("at");
        constexpr std::string_view example = R"({"op":"drew","at":[120,48]})";
        if (!at || !at->list() || at->list()->size() != 2 || !(*at->list())[0].is_number() || !(*at->list())[1].is_number())
            return invalid("`drew` needs `at`: [x, y] in logical pixels", example);
        if (!options_.pixel_owner) {
            e.error(spec::error_code::refused, "this host cannot say which node drew a pixel (it keeps no object ids)").result(spec::exit_code::failure);
            return e;
        }
        const Point p{static_cast<float>((*at->list())[0].as_double()), static_cast<float>((*at->list())[1].as_double())};
        NodeId n = options_.pixel_owner(p);
        if (!runtime_.valid(n)) {
            return e.data(Value{}.set("at", *at).set("node", Value{}).set("why", "no node drew it: the background")).result(spec::exit_code::success);
        }
        auto source = [&](NodeId node) {
            // A script's line (development mode keeps it) before the C++ that ran the script.
            if (const std::string_view script = runtime_.built_at(node); !script.empty()) return Value(std::string(script));
            const std::source_location where = runtime_.origin(node);
            return where.line() == 0 ? Value{} : Value(std::format("{}:{}:{}", where.file_name(), where.line(), where.column()));
        };
        Value::List chain;
        for (NodeId up = n; runtime_.valid(up); up = runtime_.parent(up))
            chain.push_back(Value{}.set("id", runtime_.path(up)).set("source", source(up)));
        Value d;
        d.set("at", *at).set("node", runtime_.path(n)).set("source", source(n)).set("chain", Value(std::move(chain)));
        // A node that shows something drawn elsewhere (a world in a viewport) says what, and where in it: the
        // way from this pixel on to the world's own subject.
        if (Value shows = runtime_.shown_at(n, p); !shows.is_null()) d.set("shows", std::move(shows));
        return e.data(std::move(d)).result(spec::exit_code::success);
    }
    if (op == "inspect") {
        const std::string_view id = text_of(req, "node");
        const NodeId n = id.empty() ? runtime_.root() : runtime_.reveal(id);
        if (!runtime_.valid(n)) {
            e.error(spec::error_code::not_found, std::format("no node '{}'", id)).result(spec::exit_code::failure);
            return e;
        }
        return e.data(runtime_.inspect(n)).result(spec::exit_code::success);
    }
    if (op == "frames") {
        const auto frames = runtime_.frame_history();
        Value d;
        d.set("frames", static_cast<std::int64_t>(frames.size()));
        if (!frames.empty()) {
            std::vector<double> totals;
            FrameTimings mean;
            for (const FrameStats& f : frames) {
                totals.push_back(f.timings.total);
                for (auto [m, x] : {std::pair{&mean.timers, f.timings.timers}, {&mean.input, f.timings.input}, {&mean.regions, f.timings.regions},
                                    {&mean.animations, f.timings.animations}, {&mean.layout, f.timings.layout},
                                    {&mean.bounds, f.timings.bounds}, {&mean.paint, f.timings.paint}, {&mean.total, f.timings.total}})
                    *m += x / static_cast<double>(frames.size());
            }
            const mlibs::stats::Summary all = mlibs::stats::summary(std::move(totals));
            d.set("mean_ms", mean.total).set("p50_ms", all.p50).set("p95_ms", all.p95).set("p99_ms", all.p99).set("max_ms", all.max);
            Value phases;
            phases.set("timers", mean.timers).set("input", mean.input).set("regions", mean.regions).set("animations", mean.animations);
            phases.set("layout", mean.layout).set("bounds", mean.bounds).set("paint", mean.paint);
            d.set("phases_mean_ms", std::move(phases));
            const FrameStats& last = frames.back();
            Value l;
            l.set("nodes", static_cast<std::int64_t>(last.nodes)).set("laid_out", static_cast<std::int64_t>(last.laid_out));
            l.set("painted", static_cast<std::int64_t>(last.painted)).set("bindings", static_cast<std::int64_t>(last.bindings));
            l.set("animating", static_cast<std::int64_t>(last.animating));
            d.set("last", std::move(l));
            // "history": N — the last N frames, oldest first: total and the phases (a frame-time graph).
            if (const Value* h = req.get("history"); h && h->is_number()) {
                const auto want = static_cast<std::size_t>(std::clamp<std::int64_t>(h->as_int(0), 0, 240));
                Value::List recent;
                for (std::size_t i = frames.size() - std::min(want, frames.size()); i < frames.size(); ++i) {
                    const FrameTimings& ft = frames[i].timings;
                    Value f;
                    f.set("total", ft.total).set("layout", ft.layout).set("paint", ft.paint).set("animations", ft.animations);
                    f.set("other", ft.timers + ft.input + ft.regions + ft.bounds + ft.other);
                    recent.push_back(std::move(f));
                }
                d.set("history", Value(std::move(recent)));
            }
        }
        // As a display showed them, where frames were wanted at its rate without a pause.
        if (const FramePacing pacing = runtime_.frame_pacing(); pacing.stretches > 0) {
            const mlibs::stats::Pacing& steady = pacing.steady;
            const auto count = [](std::size_t value) { return static_cast<std::int64_t>(value); };
            Value shown;
            shown.set("refresh_hz", steady.refresh).set("frames", count(steady.intervals)).set("average_fps", steady.average);
            if (steady.low1) shown.set("low_1_fps", *steady.low1);
            shown.set("p99_ms", steady.p99_ms).set("longest_ms", steady.worst_ms).set("missed", count(steady.missed)).set("missed_in_a_row", count(steady.missed_in_a_row));
            shown.set("stretches", static_cast<std::int64_t>(pacing.stretches));
            shown.set("at_start", Value{}.set("longest_ms", pacing.longest_at_start_ms).set("missed", count(pacing.missed_at_start)));
            d.set("shown", std::move(shown));
        }
        Value::List slowest;
        const auto most = static_cast<std::size_t>(req.get("slowest") ? std::clamp<std::int64_t>(req.get("slowest")->as_int(5), 0, 16) : 5);
        for (const SlowFrame& frame : runtime_.slow_frames() | std::views::take(most)) {
            Value one;
            one.set("frame", static_cast<std::int64_t>(frame.number)).set("at", frame.at.count());
            if (frame.interval_ms > 0) one.set("interval_ms", frame.interval_ms).set("missed", static_cast<std::int64_t>(frame.missed));
            if (frame.cost_ms >= 0) one.set("cost_ms", frame.cost_ms);
            if (frame.device_ms >= 0) one.set("device_ms", frame.device_ms);
            one.set("work_ms", frame.stats.timings.total).set("layout_ms", frame.stats.timings.layout).set("paint_ms", frame.stats.timings.paint);
            one.set("laid_out", static_cast<std::int64_t>(frame.stats.laid_out)).set("painted", static_cast<std::int64_t>(frame.stats.painted));
            if (!frame.reason.empty()) one.set("reason", frame.reason);
            if (frame.cause > 0) one.set("cause", static_cast<std::int64_t>(frame.cause));  // ui.explain {cause}
            slowest.push_back(std::move(one));
        }
        if (!slowest.empty()) d.set("slowest", Value(std::move(slowest)));
        return e.data(std::move(d)).result(spec::exit_code::success);
    }
    if (op == "profile") {
        const std::string_view what = text_of(req, "action");
        if (what == "start") {
            mlibs::trace::start();
            return e.data(Value{}.set("recording", true)).result(spec::exit_code::success);
        }
        if (what == "stop") {
            const mlibs::trace::Trace t = mlibs::trace::stop();
            Value::List stats;
            for (const mlibs::trace::Stat& st : t.summary()) {
                Value x;
                x.set("name", st.name).set("category", st.category).set("count", static_cast<std::int64_t>(st.count));
                x.set("total_ms", st.total_ms).set("mean_ms", st.mean_ms).set("p50_ms", st.p50_ms).set("p95_ms", st.p95_ms);
                x.set("p99_ms", st.p99_ms).set("max_ms", st.max_ms);
                stats.push_back(std::move(x));
            }
            Value d;
            d.set("summary", Value(std::move(stats))).set("events", static_cast<std::int64_t>(t.events.size()));
            d.set("dropped", static_cast<std::int64_t>(t.dropped));
            if (const Value* c = req.get("chrome"); c && c->as_bool()) d.set("chrome", t.chrome_json());
            return e.data(std::move(d)).result(spec::exit_code::success);
        }
        return invalid("`profile` takes action start or stop", R"({"op":"profile","action":"stop","chrome":true})");
    }
    if (op == "logs") {
        Level at_least = Level::trace;
        if (const std::string_view lv = text_of(req, "level"); !lv.empty()) {
            bool known = false;
            for (Level l : {Level::trace, Level::debug, Level::info, Level::warning, Level::error})
                if (name(l) == lv) {
                    at_least = l;
                    known = true;
                }
            if (!known) return invalid(std::format("`{}` is not a level", lv), "trace, debug, info, warning, error");
        }
        const auto limit = static_cast<std::size_t>(std::max<std::int64_t>(1, req.get("limit") ? req.get("limit")->as_int(100) : 100));
        const std::string_view category = text_of(req, "category");
        Value::List records;
        for (const LoggedRecord& r : recent_logs(10'000, at_least)) {
            if (!category.empty() && r.category != category) continue;
            records.push_back(parse_json(to_json(r)).value_or(Value{}));
        }
        if (records.size() > limit) records.erase(records.begin(), records.end() - static_cast<std::ptrdiff_t>(limit));
        return e.data(Value{}.set("records", Value(std::move(records)))).result(spec::exit_code::success);
    }
    if (op == "clock") {
        // The application's time (F4): pause, step, slow down, seek — the
        // animation inspector and time-travel debugging drive these.
        const std::string_view action = text_of(req, "action");
        auto number = [&](std::string_view key) -> std::optional<double> {
            const Value* v = req.get(key);
            if (!v || !v->is_number()) return std::nullopt;
            return v->as_double();
        };
        if (action.empty() || action == "show") {
        } else if (action == "pause") {
            runtime_.pause_time(true);
        } else if (action == "resume") {
            runtime_.pause_time(false);
        } else if (action == "rate") {
            const auto r = number("rate");
            if (!r || *r < 0) return invalid("`clock` rate needs a \"rate\" ≥ 0", R"({"op":"clock","action":"rate","rate":0.25})");
            runtime_.set_time_rate(*r);
        } else if (action == "step") {
            const auto dt = number("seconds");
            if (!dt) return invalid("`clock` step needs \"seconds\"", R"({"op":"clock","action":"step","seconds":0.016})");
            runtime_.step_time(seconds(*dt));
        } else if (action == "seek") {
            const auto t = number("seconds");
            if (!t) return invalid("`clock` seek needs \"seconds\"", R"({"op":"clock","action":"seek","seconds":1.5})");
            runtime_.seek_time(seconds(*t));
        } else if (action == "release") {
            runtime_.release_time();
        } else {
            return invalid(std::format("`clock` has no action `{}`", action), "actions: show, pause, resume, rate, step, seek, release");
        }
        runtime_.request_frame();
        const Runtime::TimeState ts = runtime_.time_state();
        Value d;
        d.set("host", ts.host.count()).set("now", ts.shown.count()).set("controlled", ts.controlled);
        d.set("paused", ts.paused).set("rate", ts.rate);
        d.set("pending", action == "step" || action == "seek");  // shown at the next frame
        return e.data(std::move(d)).result(spec::exit_code::success);
    }
    if (op == "pipeline") {
        // The frame's pipeline (D-66): read it, or change one stage between frames.
        const std::string_view action = text_of(req, "action");
        std::expected<void, std::vector<mlibs::pipeline::Problem>> changed;
        if (action.empty() || action == "show") {
        } else if (action == "replace") {
            changed = runtime_.frame_pipeline().replace(text_of(req, "stage"), text_of(req, "plugin"), config_of(req.get("config")),
                                                         runtime_.stage_plugins());
        } else if (action == "remove") {
            changed = runtime_.frame_pipeline().remove(text_of(req, "stage"), runtime_.stage_plugins());
        } else if (action == "insert") {
            mlibs::pipeline::StageDesc s;
            s.name = std::string(text_of(req, "stage"));
            s.plugin = std::string(text_of(req, "plugin"));
            if (const Value* after = req.get("after"); after && after->list())
                for (const Value& a : *after->list()) s.after.emplace_back(a.as_string());
            s.config = config_of(req.get("config"));
            changed = runtime_.frame_pipeline().insert(std::move(s), runtime_.stage_plugins());
        } else {
            return invalid(std::format("`pipeline` has no action `{}`", action),
                           R"({"op":"pipeline","action":"replace","stage":"paint","plugin":"omui.view.paint"} — actions: show, replace, insert, remove)");
        }
        if (!changed) {
            e.error(spec::error_code::invalid_argument, mlibs::pipeline::to_text(changed.error())).result(spec::exit_code::failure);
            return e;
        }
        runtime_.request_frame();
        return e.data(pipeline_value(runtime_)).result(spec::exit_code::success);
    }
    if (op == "debug") {
        DebugOptions o = runtime_.debug();
        for (auto [k, field] : {std::pair{"bounds", &o.bounds}, {"repaints", &o.repaints}, {"inspector", &o.inspector}, {"hud", &o.hud}})
            if (const Value* v = req.get(k)) *field = v->as_bool();
        if (const Value* v = req.get("slow_frame_ms")) o.slow_frame_ms = v->as_double();
        if (const Value* v = req.get("log")) {
            if (auto r = set_log_filter(v->as_string()); !r) return invalid(r.error(), R"({"op":"debug","log":"layout=debug,*=info"})");
        }
        runtime_.set_debug(o);
        Value d;
        d.set("bounds", o.bounds).set("repaints", o.repaints).set("inspector", o.inspector).set("hud", o.hud);
        d.set("slow_frame_ms", o.slow_frame_ms);
        return e.data(std::move(d)).result(spec::exit_code::success);
    }
    // Not one of them: their names in words, and the request that describes them.
    std::string known;
    for (const auto& entry : catalog) known += std::format("{}{}", known.empty() ? "" : ", ", wire_name(entry));
    Value extra = helps(R"({"op":"describe"})", "what this application is, its operations and the tasks to begin with");
    extra.set("hint", std::format("operations: {}", known));
    return e.error(spec::error_code::invalid_argument, op.empty() ? std::string("a request names its operation in `op`") : std::format("no operation `{}`", op), std::move(extra))
        .result(spec::exit_code::failure);
}

std::optional<AgentInput> Protocol::take_input() {
    Protocol* const self = this;
    return take_input(std::span<Protocol* const>(&self, 1), turn_);
}

std::optional<AgentInput> Protocol::take_input(std::span<Protocol* const> protocols, std::string& turn) {
    // Each participant's oldest request with frames left; the participants take turns, a frame each.
    struct Next {
        std::string   who;
        std::uint64_t order;
        Protocol*     of;
    };
    std::vector<Next> next;
    for (Protocol* protocol : protocols)
        for (const Delivery& d : protocol->deliveries_) {
            if (d.frames.empty()) continue;
            const std::string who = d.actor.kind + ":" + d.actor.name;
            const auto it = std::ranges::find(next, who, &Next::who);
            if (it == next.end()) next.push_back({who, d.order, protocol});
            else if (d.order < it->order) *it = {who, d.order, protocol};
        }
    if (next.empty()) return std::nullopt;
    std::ranges::sort(next, {}, &Next::who);
    auto at = std::ranges::upper_bound(next, turn, {}, &Next::who);
    if (at == next.end()) at = next.begin();
    turn = at->who;
    return at->of->take_frame(at->order);
}

std::optional<AgentInput> Protocol::take_frame(std::uint64_t order) {
    for (auto it = deliveries_.begin(); it != deliveries_.end(); ++it) {
        Delivery& d = *it;
        if (d.order != order) continue;
        // Grants, policy or binding may have changed while frames queued.
        // Refuse before dispatch, including text/key events whose component
        // may commit state directly rather than invoke a semantic action.
        std::optional<Envelope> stopped = denied(d.call, Effect::reversible);
        if (!stopped && runtime_.taken_over()) {
            stopped.emplace();
            stopped->error(spec::error_code::conflict, "the person has taken over: input waits until they hand back (S-14)").result(spec::exit_code::failure);
        }
        if (stopped) {
            send(d.reply, *stopped, d.re, d.actor.text());
            const bool began = d.delivered > 0;
            AgentInput cleanup{{PointerEvent{.kind = PointerKind::cancel}}, d.actor, d.call.session, d.from};
            deliveries_.erase(it);
            // No activation is synthesized. Cancel only releases capture and
            // the transient pressed state from a prior authorized down frame.
            if (began) return cleanup;
            return std::nullopt;
        }
        // What was said of this actor before the request began is not about it (unless another of its own is under way,
        // and has yet to hear it).
        if (d.delivered == 0 && std::ranges::none_of(deliveries_, [&](const Delivery& other) {
                return &other != &d && other.delivered > 0 && other.told.empty() && other.actor.kind == d.actor.kind && other.actor.name == d.actor.name;
            }))
            (void)runtime_.take_input_notices(d.actor);
        std::vector<InputEvent> batch = std::move(d.frames.front());
        d.frames.pop_front();
        ++d.delivered;
        // What each press lands on, as the frame before it laid things out:
        // the node there, and the nearest around it the semantic tree states.
        for (const InputEvent& ev : batch) {
            const auto* p = std::get_if<PointerEvent>(&ev);
            if (!p || p->kind != PointerKind::down) continue;
            Value hit;
            hit.set("at", Value(Value::List{Value(static_cast<double>(p->position.x)), Value(static_cast<double>(p->position.y))}));
            const NodeId n = runtime_.hit_test(p->position);
            if (runtime_.valid(n)) {
                std::string path = runtime_.path(n);
                hit.set("node", path);
                for (std::string id = path; !id.empty();) {
                    if (auto sn = tree_.node(id)) {
                        hit.set("semantic", sn->id).set("role", spec::name(sn->role));
                        if (!sn->name.empty()) hit.set("name", sn->name);
                        break;
                    }
                    const auto slash = id.rfind('/');
                    id = slash == std::string::npos ? std::string() : id.substr(0, slash);
                }
            }
            d.pressed.push_back(std::move(hit));
        }
        runtime_.request_frame();
        return AgentInput{std::move(batch), d.actor, d.call.session, d.from};
    }
    return std::nullopt;
}

std::optional<std::chrono::steady_clock::time_point> Protocol::next_deadline() const noexcept {
    if (waits_.empty()) return std::nullopt;
    return std::ranges::min_element(waits_, {}, &Wait::deadline)->deadline;
}

void Protocol::poll() {
    // What was refused or taken over ends the request: its later events were meant for where the pointer and focus
    // are not. What it still presses is let go.
    for (Delivery& d : deliveries_) {
        if (d.delivered == 0 || !d.told.empty()) continue;
        d.told = runtime_.take_input_notices(d.actor);
        if (d.told.empty() || d.frames.empty()) continue;
        d.frames.clear();
        d.frames.push_back({PointerEvent{.kind = PointerKind::cancel}});
    }
    // Input whose last frame has run: what it did.
    for (auto it = deliveries_.begin(); it != deliveries_.end();) {
        Delivery& d = *it;
        if (!d.frames.empty() || d.delivered == 0) {
            ++it;
            continue;
        }
        const auto journal = runtime_.action_journal();
        const std::string who = d.actor.kind + ":" + d.actor.name;
        Value::List actions;
        for (std::size_t i = std::min(d.journal, journal.size()); i < journal.size(); ++i) {
            const std::string& by = journal[i].actor;
            if (!by.starts_with(who) || (by.size() > who.size() && by[who.size()] != ';')) continue;  // another's meanwhile
            Value a;
            a.set("node", journal[i].path).set("action", journal[i].action).set("actor", journal[i].actor);
            a.set("exitCode", static_cast<std::int64_t>(journal[i].exit_code));
            actions.push_back(std::move(a));
        }
        Value data;
        data.set("frames", static_cast<std::int64_t>(d.delivered)).set("pressed", Value(std::move(d.pressed)));
        data.set("actions", Value(std::move(actions)));
        // Whose devices, and where that pointer and focus are now.
        const bool system = d.from == InputFrom::system_devices;
        data.set("device", system ? "system" : "virtual");
        data.set("focused", Value{});
        data.set("pointer", Value{});
        for (const PointerFocus& here : runtime_.pointers_and_focuses()) {
            if (system ? !here.system : here.system || here.actor.kind != d.actor.kind || here.actor.name != d.actor.name) continue;
            if (runtime_.valid(here.focus)) data.set("focused", Value(runtime_.path(here.focus)));
            if (here.pointer) data.set("pointer", Value(Value::List{Value(static_cast<double>(here.pointer->x)), Value(static_cast<double>(here.pointer->y))}));
        }
        Envelope e;
        e.data(std::move(data));
        if (d.told.empty()) e.result(spec::exit_code::success);
        else {
            const InputNotice& said = d.told.front();
            const std::string why = said.taken_over ? std::format("{} took over '{}' while you were {} it: what your gesture changed is put back", said.holder, said.node, said.doing)
                                                    : std::format("{} is {} '{}' now (one control, one participant)", said.holder, said.doing, said.node);
            Value extra = Value{}.set("holder", said.holder).set("node", said.node).set("doing", said.doing).set("taken_over", said.taken_over);
            if (!said.taken_over) extra.set("retry_after", said.retry_after);
            e.error(spec::error_code::conflict, why, std::move(extra)).result(spec::exit_code::failure);
        }
        send(d.reply, e, d.re, d.actor.text());
        it = deliveries_.erase(it);
    }
    if (!deliveries_.empty()) runtime_.request_frame();
    poll_reloads();
    if (waits_.empty()) return;
    const auto now = std::chrono::steady_clock::now();
    std::vector<Wait> still;
    for (Wait& w : waits_) {
        const std::string who = w.call.actor.text();
        if (auto stopped = denied(w.call, Effect::read)) {
            send(w.reply, *stopped, w.re, who);
            continue;
        }
        Envelope e;
        if (w.person && !may_read_person()) {
            e.error(spec::error_code::refused, "the person turned off what agents see of what they do in this window (`agents.watch`)").result(spec::exit_code::failure);
            send(w.reply, e, w.re, who);
            continue;
        }
        const semantic::WaitState s = w.condition ? tree_.check(*w.condition) : semantic::WaitState{};
        const bool holds = w.condition && s.satisfied;
        const auto books = runtime_.kernel_books();
        const bool marked = w.review && books.annotations && books.annotations->awaits(who);
        if (holds || marked || (w.person && runtime_.person_has_done(meng::agent::participant_of(who)))) {
            e.data(waited(w.person || w.review, holds, marked, who)).result(spec::exit_code::success);
        } else if (now >= w.deadline) {
            e.error(spec::error_code::timeout, w.condition ? std::format("the condition did not hold in time: {}", s.why)
                                               : w.review  ? std::string("no review was handed over in time")
                                                           : std::string("the person did nothing in time"))
                .result(spec::exit_code::not_ready);
        } else {
            still.push_back(std::move(w));
            continue;
        }
        send(w.reply, e, w.re, who);
    }
    waits_ = std::move(still);
    if (!waits_.empty()) runtime_.request_frame();
}

namespace {

// Where two pictures of a size differ, in their pixels: [x, y, width, height]; none when they do not.
std::optional<std::array<int, 4>> differing(const mlibs::image::Image& one, const mlibs::image::Image& other) {
    if (one.width != other.width || one.height != other.height) return std::array<int, 4>{0, 0, other.width, other.height};
    int left = one.width, top = one.height, right = -1, bottom = -1;
    for (int y = 0; y < one.height; ++y) {
        const auto a = one.row(y), b = other.row(y);
        if (std::ranges::equal(a, b)) continue;
        for (int x = 0; x < one.width; ++x)
            if (!std::ranges::equal(a.subspan(static_cast<std::size_t>(x) * 4, 4), b.subspan(static_cast<std::size_t>(x) * 4, 4))) {
                left = std::min(left, x), right = std::max(right, x);
            }
        top = std::min(top, y), bottom = std::max(bottom, y);
    }
    if (right < 0) return std::nullopt;
    return std::array<int, 4>{left, top, right - left + 1, bottom - top + 1};
}

// A region of a picture as PNG, base64 (what a capture answers), by the program's captures.
Value region_png(const CaptureService& coder, const mlibs::image::Image& picture, const std::array<int, 4>& region) {
    const auto [x, y, width, height] = region;
    const mlibs::image::View view{.rgba = picture.rgba.data() + (static_cast<std::size_t>(y) * picture.width + x) * 4,
                                  .width = width, .height = height, .stride = picture.width * 4};
    auto png = coder.png(view);
    if (!png) return Value{}.set("error", png.error());
    return Value{}.set("format", "png").set("base64", mlibs::base64::encode(*png));
}

}  // namespace

std::string tree_hash(semantic::Tree& tree) {
    return std::format("{:016x}", mlibs::hash::Fnv1a{}.text(tree.snapshot().to_value().json()).value());
}

std::expected<std::string, AgentFailure> pixels_hash(std::span<const std::uint8_t> png) {
    auto picture = mlibs::image::decode_png(png);
    if (!picture) return std::unexpected(AgentFailure{AgentError::bad_picture, picture.error()});
    mlibs::hash::Fnv1a hash;
    hash.bytes(std::span<const std::uint8_t>(picture->rgba)).byte(0).text(std::format("{}x{}", picture->width, picture->height));
    return std::format("{:016x}", hash.value());
}

void Protocol::poll_reloads() {
    if (reloads_.empty()) return;
    const Rect window{0, 0, runtime_.size().width, runtime_.size().height};
    // Pixels to logical pixels: what a capture is drawn at.
    const auto logical = [&](const mlibs::image::Image& picture, const std::array<int, 4>& region) {
        const double scale = picture.width > 0 ? window.width / picture.width : 1.0;
        Value::List out;
        for (const int value : region) out.emplace_back(std::round(value * scale * 100) / 100);
        return Value(std::move(out));
    };
    // A reload samples pictures only where the program has captures (Reload's `pictures`).
    const CaptureService* coder = captures();
    if (!coder) return;
    std::vector<Reload> still;
    for (Reload& r : reloads_) {
        mlibs::image::Image now;
        if (auto png = options_.capture(window))
            if (auto decoded = coder->decode(*png)) now = std::move(*decoded);
        const auto moved = now.empty() ? std::nullopt : differing(r.previous, now);
        r.samples.push_back(Value{}.set("at", std::round(r.at * 1000) / 1000).set("changed", moved ? logical(now, *moved) : Value{}));
        r.still = moved ? 0 : r.still + 1;
        if (!now.empty()) r.previous = std::move(now);
        if (r.still < 2 && --r.left > 0 && !r.previous.empty()) {
            runtime_.step_time(seconds(r.every));
            r.at += r.every;
            still.push_back(std::move(r));
            continue;
        }
        if (r.held) runtime_.release_time();
        Value pixels;
        const auto changed = differing(r.before, r.previous);
        pixels.set("changed", changed ? logical(r.previous, *changed) : Value{});
        if (changed && changed->at(0) + changed->at(2) <= r.before.width && changed->at(1) + changed->at(3) <= r.before.height) {
            pixels.set("before", region_png(*coder, r.before, *changed));
            pixels.set("after", region_png(*coder, r.previous, *changed));
        }
        Value data = r.answer;
        data.set("pixels", std::move(pixels));
        data.set("motion", Value{}.set("every", r.every).set("seconds", std::round(r.at * 1000) / 1000).set("settled", r.still >= 2)
                                   .set("samples", Value(std::move(r.samples))));
        Envelope e;
        e.data(std::move(data)).result(spec::exit_code::success);
        send(r.reply, e, r.re, r.who);
    }
    reloads_ = std::move(still);
    if (!reloads_.empty()) runtime_.request_frame();
}

std::expected<VectorCapture, ViewFailure> vector_capture(const Runtime& runtime, const mrender::Resources& resources, Rect region, float scale,
                                                        std::optional<Color> background) {
    mrender::svg::Options options;
    options.view = region;
    options.island_scale = scale;
    options.background = background;
    options.node_name = [&runtime](std::uint32_t index) {
        const NodeId node = runtime.node_at_index(index);
        return runtime.valid(node) ? runtime.path(node) : std::string{};
    };
    options.encode_png = [](std::span<const std::uint8_t> rgba, int width, int height) {
        return mlibs::image::encode_png({rgba.data(), width, height, width * 4, mlibs::image::Alpha::premultiplied});
    };
    auto picture = mrender::svg::write(runtime.complete_list(), resources, options);  // never half shown
    if (!picture) return std::unexpected(ViewFailure{ViewError::capture_failed, std::format("{}", picture.error())});
    VectorCapture out{std::move(picture->text), {}};
    for (const auto& island : picture->report.islands) out.islands.push_back({std::string(mrender::svg::describe(island.why)), island.bounds});
    return out;
}

}  // namespace omui::agent
