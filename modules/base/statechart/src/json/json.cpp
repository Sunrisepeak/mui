// A chart's structure as JSON (mlibs.statechart.json).
module mlibs.statechart.json;

import std;
import mlibs.json;
import mlibs.time;

namespace mlibs::statechart {

namespace {

using mlibs::json::Document;
using mlibs::json::Node;

// A chart's condition is data (`{"input": "speed", "is": ">=", "value": 2}`), each comparison named by its operator's
// symbol; no expression text is read here (an expression is mlibs.expr's, lowered by its reader).
constexpr std::array<std::pair<std::string_view, Compare>, 6> comparisons{{
    {"==", Compare::equal},
    {"!=", Compare::not_equal},
    {"<", Compare::less},
    {"<=", Compare::less_equal},
    {">", Compare::greater},
    {">=", Compare::greater_equal},  // OWNER-OK: a comparison named in data, not an expression's text
}};

struct Reader {
    const Document&                      document;
    Also                                 also;
    Builder                              builder;
    std::map<std::string, StateId, std::less<>> states;
    std::map<std::string, InputId, std::less<>> inputs;
    std::map<std::string, EventId, std::less<>> events;
    std::map<std::uint16_t, StateId>             parents;  // each state's, as the builder was given it

    [[nodiscard]] Error problem(const Node& at, std::string message, std::string hint = {}) const {
        return Error{Errc::format, document.problem(at, std::move(message), std::move(hint)).text(), at.pointer()};
    }

    // Only the keys a value may have.
    [[nodiscard]] std::optional<Error> keys(const Node& object, std::initializer_list<std::string_view> allowed, std::string_view what,
                                            std::span<const std::string_view> domain = {}) const {
        for (const auto& [key, value] : object.members())
            if (!std::ranges::contains(allowed, key) && !std::ranges::contains(domain, key)) {
                std::string listed;
                for (const auto name : allowed) listed += std::format("{}`{}`", listed.empty() ? "" : ", ", name);
                for (const auto name : domain) listed += std::format(", `{}`", name);
                return problem(value, std::format("`{}` is not a key of {}", key, what), std::format("its keys are {}", listed));
            }
        return std::nullopt;
    }

    [[nodiscard]] std::expected<std::string, Error> name(const Node& object, std::string_view what) const {
        const Node found = object["name"];
        if (!found || !found.is_string() || found.text()->empty()) return std::unexpected(problem(found ? found : object, std::format("{} without a name", what), "give it `name`, a text"));
        return *found.text();
    }

    std::optional<Error> read_states(const Node& list, StateId parent) {
        if (!list.is_array()) return problem(list, "`states` is not an array", "a list of states, each `{ \"name\": … }`");
        for (const Node& item : list.items()) {
            if (!item.is_object()) return problem(item, "a state is an object", "`{ \"name\": \"idle\" }`");
            if (auto wrong = keys(item, {"name", "parallel", "initial", "states", "doc"}, "a state", also.state)) return wrong;
            auto named = name(item, "a state");
            if (!named) return named.error();
            const bool parallel = item["parallel"] && item["parallel"].boolean().value_or(false);
            const StateId state = parallel ? builder.parallel(*named, parent) : builder.state(*named, parent);
            if (states.contains(*named)) return problem(item["name"], std::format("the state `{}` is named twice", *named), "name each state once");
            states.emplace(*named, state);
            parents.emplace(state.index, parent);
            if (const Node children = item["states"]) {
                if (auto wrong = read_states(children, state)) return wrong;
            }
            if (const Node initial = item["initial"]) {
                const auto child = initial.text() ? states.find(*initial.text()) : states.end();
                if (child == states.end()) return problem(initial, "the initial state is not one of its children", "name one of `states`");
                builder.initial(state, child->second);
            }
        }
        return std::nullopt;
    }

    std::expected<Condition, Error> read_condition(const Node& node) const {
        // `true` always holds, `false` never does.
        if (const auto truth = node.boolean()) return *truth ? Condition{} : !Condition{};
        if (!node.is_object()) return std::unexpected(problem(node, "a condition is an object", "`{ \"input\": \"speed\", \">\": 3 }`, or `all`, `any`, `not`"));
        for (const std::string_view combine : {"all", "any"})
            if (const Node list = node[combine]) {
                if (node.size() != 1 || !list.is_array() || list.size() == 0)
                    return std::unexpected(problem(list, std::format("`{}` is a non-empty list of conditions, alone in its object", combine)));
                std::optional<Condition> out;
                for (const Node& item : list.items()) {
                    auto one = read_condition(item);
                    if (!one) return std::unexpected(one.error());
                    out = !out ? std::move(*one) : (combine == "all" ? std::move(*out) && std::move(*one) : std::move(*out) || std::move(*one));
                }
                return std::move(*out);
            }
        if (const Node inner = node["not"]) {
            if (node.size() != 1) return std::unexpected(problem(inner, "`not` is alone in its object"));
            auto one = read_condition(inner);
            if (!one) return std::unexpected(one.error());
            return !std::move(*one);
        }
        if (auto wrong = keys(node, {"input", "is", "fired", "==", "!=", "<", "<=", ">", ">="}, "a comparison")) return std::unexpected(std::move(*wrong));
        const Node input = node["input"];
        const auto found = input && input.text() ? inputs.find(*input.text()) : inputs.end();
        if (found == inputs.end()) return std::unexpected(problem(input ? input : node, "a comparison of an input the chart does not have", "name one of `inputs`"));
        if (node.size() != 2) return std::unexpected(problem(node, "a comparison is an input and one of `is`, `fired`, `==`, `!=`, `<`, `<=`, `>`, `>=`"));
        if (const Node is = node["is"]) {
            if (!is.boolean()) return std::unexpected(problem(is, "`is` takes true or false"));
            return Condition::is(found->second, *is.boolean());
        }
        if (const Node fired = node["fired"]) {
            if (fired.boolean() != true) return std::unexpected(problem(fired, "`fired` is written `true`"));
            return Condition::fired(found->second);
        }
        for (const auto& [key, how] : comparisons)
            if (const Node value = node[key]) {
                if (!value.number()) return std::unexpected(problem(value, std::format("`{}` takes a number", key)));
                return Condition::compare(found->second, how, *value.number());
            }
        return std::unexpected(problem(node, "a comparison without its operator"));
    }

    std::expected<Chart, Error> read(const Node& section) {
        if (!section.is_object()) return std::unexpected(problem(section, "a chart is an object", "`{ \"states\": [ … ], \"transitions\": [ … ] }`"));
        if (auto wrong = keys(section, {"inputs", "events", "states", "initial", "transitions", "doc"}, "a chart", also.chart)) return std::unexpected(std::move(*wrong));
        if (const Node list = section["inputs"]) {
            if (!list.is_array()) return std::unexpected(problem(list, "`inputs` is not an array"));
            for (const Node& item : list.items()) {
                if (!item.is_object()) return std::unexpected(problem(item, "an input is an object", "`{ \"name\": \"speed\", \"type\": \"number\" }`"));
                if (auto wrong = keys(item, {"name", "type", "initial", "doc"}, "an input")) return std::unexpected(std::move(*wrong));
                auto named = name(item, "an input");
                if (!named) return std::unexpected(named.error());
                const std::string type = item["type"].text().value_or("");
                const Node initial = item["initial"];
                InputId input{};
                if (type == "boolean") {
                    if (initial && !initial.boolean()) return std::unexpected(problem(initial, "a boolean's initial value is true or false"));
                    input = builder.boolean(*named, initial ? *initial.boolean() : false);
                } else if (type == "number") {
                    if (initial && !initial.number()) return std::unexpected(problem(initial, "a number's initial value is a number"));
                    input = builder.number(*named, initial ? *initial.number() : 0);
                } else if (type == "trigger") {
                    if (initial) return std::unexpected(problem(initial, "a trigger has no initial value"));
                    input = builder.trigger(*named);
                } else {
                    return std::unexpected(problem(item["type"] ? item["type"] : item, "an input's type is `boolean`, `number` or `trigger`"));
                }
                if (!inputs.emplace(*named, input).second) return std::unexpected(problem(item["name"], std::format("the input `{}` is named twice", *named)));
            }
        }
        if (const Node list = section["events"]) {
            if (!list.is_array()) return std::unexpected(problem(list, "`events` is not an array"));
            for (const Node& item : list.items()) {
                if (!item.text() || item.text()->empty()) return std::unexpected(problem(item, "an event is its name, a text"));
                if (!events.emplace(*item.text(), builder.event(*item.text())).second)
                    return std::unexpected(problem(item, std::format("the event `{}` is named twice", *item.text())));
            }
        }
        const Node list = section["states"];
        if (!list) return std::unexpected(problem(section, "a chart without `states`", "list its states: `\"states\": [{ \"name\": \"idle\" }]`"));
        if (auto wrong = read_states(list, root)) return std::unexpected(std::move(*wrong));
        if (const Node initial = section["initial"]) {
            const auto found = initial.text() ? states.find(*initial.text()) : states.end();
            if (found == states.end() || parents.at(found->second.index) != root)
                return std::unexpected(problem(initial, "the chart's initial state is not one of its top states", "name one of `states`"));
            builder.initial(root, found->second);
        }
        if (const Node transitions = section["transitions"]) {
            if (!transitions.is_array()) return std::unexpected(problem(transitions, "`transitions` is not an array"));
            for (const Node& item : transitions.items()) {
                if (!item.is_object()) return std::unexpected(problem(item, "a transition is an object", "`{ \"from\": \"idle\", \"to\": \"on\" }`"));
                if (auto wrong = keys(item, {"from", "to", "on", "when", "after", "doc"}, "a transition", also.transition)) return std::unexpected(std::move(*wrong));
                Transition transition;
                const Node from = item["from"], to = item["to"];
                if (from.text() == "*") transition.from = root;
                else if (const auto found = from.text() ? states.find(*from.text()) : states.end(); found != states.end()) transition.from = found->second;
                else return std::unexpected(problem(from ? from : item, "`from` is not a state of the chart", "name a state, or `*` for every state"));
                if (const auto found = to.text() ? states.find(*to.text()) : states.end(); found != states.end()) transition.to = found->second;
                else return std::unexpected(problem(to ? to : item, "`to` is not a state of the chart", "name a state"));
                if (const Node on = item["on"]) {
                    const auto found = on.text() ? events.find(*on.text()) : events.end();
                    if (found == events.end()) return std::unexpected(problem(on, "`on` is not an event of the chart", "name one of `events`"));
                    transition.on = found->second;
                }
                if (const Node when = item["when"]) {
                    auto condition = read_condition(when);
                    if (!condition) return std::unexpected(condition.error());
                    transition.when = std::move(*condition);
                }
                if (const Node after = item["after"]) {
                    if (!after.number() || *after.number() < 0) return std::unexpected(problem(after, "`after` is seconds, zero or more"));
                    transition.after = mlibs::time::from_seconds(*after.number());
                }
                builder.transition(std::move(transition));
            }
        }
        auto chart = builder.build();
        if (!chart) return std::unexpected(problem(section, chart.error().text()));
        return chart;
    }
};

// ── writing ─────────────────────────────────────────────────────────────────────────────────────────────────────

std::string number_text(double value) {
    if (value == std::floor(value) && std::abs(value) < 1e15) return std::format("{}", static_cast<std::int64_t>(value));
    return std::format("{}", value);
}

std::string condition_text(const Chart& chart, const Condition& condition) {
    std::vector<std::string> stack;
    for (const auto& term : condition.terms()) {
        switch (term.op) {
            case Condition::Term::Op::compare: {
                const std::string input = mlibs::json::quote(chart.name(term.input));
                switch (chart.kind(term.input)) {
                    case InputKind::trigger: stack.push_back(std::format(R"({{"input":{},"fired":true}})", input)); break;
                    case InputKind::boolean:
                        stack.push_back(std::format(R"({{"input":{},"is":{}}})", input, (term.value == 1) == (term.how == Compare::equal) ? "true" : "false"));
                        break;
                    case InputKind::number: {
                        const auto found = std::ranges::find(comparisons, term.how, [](const auto& pair) { return pair.second; });
                        stack.push_back(std::format(R"({{"input":{},"{}":{}}})", input, found->first, number_text(term.value)));
                        break;
                    }
                }
                break;
            }
            case Condition::Term::Op::all:
            case Condition::Term::Op::any: {
                const std::string right = std::move(stack.back());
                stack.pop_back();
                const std::string left = std::move(stack.back());
                stack.pop_back();
                stack.push_back(std::format(R"({{"{}":[{},{}]}})", term.op == Condition::Term::Op::all ? "all" : "any", left, right));
                break;
            }
            case Condition::Term::Op::negate:
                if (stack.empty()) stack.push_back("false");  // the negation of always
                else stack.back() = std::format(R"({{"not":{}}})", stack.back());
                break;
        }
    }
    return stack.empty() ? std::string() : stack.back();
}

void states_text(const Chart& chart, StateId parent, std::string& out) {
    out += "[";
    bool first = true;
    for (const StateId state : chart.children(parent)) {
        out += std::format("{}{{\"name\":{}", first ? "" : ",", mlibs::json::quote(chart.name(state)));
        first = false;
        if (chart.kind(state) == StateKind::parallel) out += ",\"parallel\":true";
        if (chart.kind(state) == StateKind::compound && chart.initial(state) != chart.children(state).front())
            out += std::format(",\"initial\":{}", mlibs::json::quote(chart.name(chart.initial(state))));
        if (chart.kind(state) != StateKind::atomic) {
            out += ",\"states\":";
            states_text(chart, state, out);
        }
        out += "}";
    }
    out += "]";
}

}  // namespace

std::expected<Chart, Error> read(const mlibs::json::Document& document, const mlibs::json::Node& section, const Also& also) {
    Reader reader{.document = document, .also = also};
    return reader.read(section);
}

std::expected<Chart, Error> read(std::string_view text, std::string file) {
    auto document = mlibs::json::Document::parse(text, file);
    if (!document) return std::unexpected(Error{Errc::format, document.error().text(), document.error().at});
    return read(*document, document->root());
}

std::string write(const Chart& chart) {
    std::string out = "{";
    if (chart.inputs() > 0) {
        out += "\"inputs\":[";
        for (std::size_t index = 0; index < chart.inputs(); ++index) {
            const InputId input{static_cast<std::uint16_t>(index)};
            const InputKind kind = chart.kind(input);
            out += std::format("{}{{\"name\":{},\"type\":\"{}\"", index ? "," : "", mlibs::json::quote(chart.name(input)),
                               kind == InputKind::boolean ? "boolean" : kind == InputKind::number ? "number" : "trigger");
            if (kind == InputKind::boolean && chart.initial(input) != 0) out += ",\"initial\":true";
            if (kind == InputKind::number && chart.initial(input) != 0) out += std::format(",\"initial\":{}", number_text(chart.initial(input)));
            out += "}";
        }
        out += "],";
    }
    if (chart.events() > 0) {
        out += "\"events\":[";
        for (std::size_t index = 0; index < chart.events(); ++index)
            out += std::format("{}{}", index ? "," : "", mlibs::json::quote(chart.name(EventId{static_cast<std::uint16_t>(index)})));
        out += "],";
    }
    out += "\"states\":";
    states_text(chart, root, out);
    if (chart.kind(root) == StateKind::compound && chart.initial(root) != chart.children(root).front())
        out += std::format(",\"initial\":{}", mlibs::json::quote(chart.name(chart.initial(root))));
    if (!chart.transitions().empty()) {
        out += ",\"transitions\":[";
        bool first = true;
        for (const Transition& transition : chart.transitions()) {
            out += std::format("{}{{\"from\":{},\"to\":{}", first ? "" : ",", transition.from == root ? std::string("\"*\"") : mlibs::json::quote(chart.name(transition.from)),
                               mlibs::json::quote(chart.name(transition.to)));
            first = false;
            if (transition.on) out += std::format(",\"on\":{}", mlibs::json::quote(chart.name(*transition.on)));
            if (!transition.when.always()) out += std::format(",\"when\":{}", condition_text(chart, transition.when));
            if (transition.after) out += std::format(",\"after\":{}", number_text(mlibs::time::to_seconds(*transition.after)));
            out += "}";
        }
        out += "]";
    }
    return out + "}";
}

}  // namespace mlibs::statechart
