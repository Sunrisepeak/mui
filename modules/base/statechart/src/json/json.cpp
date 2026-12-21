// A chart's structure as JSON (mlibs.statechart.json).
module mlibs.statechart.json;

import std;
import mlibs.json;
import mlibs.time;
import mlibs.expr;
import mlibs.names;

namespace mlibs::statechart {

namespace {

using mlibs::json::Document;
using mlibs::json::Node;

// A chart's condition is data (`{"input": "speed", ">=": 2}`), each comparison named by its operator's symbol, or
// text (D-398): mlibs.expr's, lowered to comparisons when it is only those, else compiled to a predicate.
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
    std::map<std::string, std::vector<std::string>, std::less<>> choice_names;  // a choice input's names, by the input
    std::map<std::string, InputKind, std::less<>> kinds;                         // each input's kind, by its name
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

    // The input a name or a dotted member chain reads (`hit.kind`); none for anything else.
    static std::optional<std::string> name_of(const mlibs::expr::Node& node) {
        if (node.op == mlibs::expr::Op::ref) return node.name;
        if (node.op == mlibs::expr::Op::member)
            if (auto base = name_of(*node.args[0])) return *base + "." + node.name;
        return std::nullopt;
    }

    // The tree with each name checked to be an input, and a choice compared with one of its names compared by place.
    std::expected<mlibs::expr::Expr, std::string> checked(const mlibs::expr::Expr& expr) const {
        using mlibs::expr::Op;
        const mlibs::expr::Node& node = expr.node();
        if (const auto name = name_of(node)) {
            if (!kinds.contains(*name)) {
                std::vector<std::string_view> known;
                for (const auto& [input, kind] : kinds) known.push_back(input);
                return std::unexpected(std::format("`{}` is no input of the chart{}", *name, mlibs::names::nearest(*name, known)));
            }
            return expr;
        }
        if (node.op == Op::literal) return expr;
        std::vector<mlibs::expr::Expr> args;
        for (const auto& argument : node.args) {
            auto one = checked(mlibs::expr::Expr(argument));
            if (!one) return one;
            args.push_back(std::move(*one));
        }
        if ((node.op == Op::eq || node.op == Op::ne) && args.size() == 2)
            for (std::size_t side = 0; side < 2; ++side) {
                const auto name = name_of(args[side].node());
                const mlibs::expr::Node& other = args[1 - side].node();
                if (!name || other.op != Op::literal || other.value.type() != mlibs::expr::Scalar::Type::text) continue;
                const auto names = choice_names.find(*name);
                if (names == choice_names.end()) return std::unexpected(std::format("`{}` is no choice: it is not compared with a name", *name));
                const auto at = std::ranges::find(names->second, other.value.as_string());
                if (at == names->second.end()) {
                    std::vector<std::string_view> known(names->second.begin(), names->second.end());
                    return std::unexpected(std::format("`{}` is none of `{}`'s names{}", other.value.as_string(), *name, mlibs::names::nearest(other.value.as_string(), known)));
                }
                args[1 - side] = mlibs::expr::Expr(static_cast<std::int64_t>(at - names->second.begin() + 1));
            }
        return mlibs::expr::make(node.op, std::move(args), node.name);
    }

    // The tree as comparisons combined with and, or and not, when it is only that; none otherwise.
    std::optional<Condition> lowered(const mlibs::expr::Node& node) const {
        using mlibs::expr::Op;
        using Type = mlibs::expr::Scalar::Type;
        switch (node.op) {
            case Op::and_:
            case Op::or_: {
                auto left = lowered(*node.args[0]), right = lowered(*node.args[1]);
                if (!left || !right) return std::nullopt;
                return node.op == Op::and_ ? std::move(*left) && std::move(*right) : std::move(*left) || std::move(*right);
            }
            case Op::not_: {
                auto inner = lowered(*node.args[0]);
                if (!inner) return std::nullopt;
                return !std::move(*inner);
            }
            case Op::literal:
                if (node.value.type() == Type::boolean) return node.value.as_bool() ? Condition{} : !Condition{};
                return std::nullopt;
            case Op::ref:
            case Op::member: {
                const auto name = name_of(node);
                if (!name) return std::nullopt;
                if (kinds.at(*name) == InputKind::boolean) return Condition::is(inputs.at(*name));
                if (kinds.at(*name) == InputKind::trigger) return Condition::fired(inputs.at(*name));
                return std::nullopt;
            }
            case Op::eq:
            case Op::ne:
            case Op::lt:
            case Op::le:
            case Op::gt:
            case Op::ge: {
                // An input on one side, a literal on the other (the comparison turned around when the literal is first).
                bool turned = false;
                auto name = name_of(*node.args[0]);
                const mlibs::expr::Node* literal = node.args[1].get();
                if (!name) {
                    name = name_of(*node.args[1]);
                    literal = node.args[0].get();
                    turned = true;
                }
                if (!name || literal->op != Op::literal) return std::nullopt;
                Compare how = node.op == Op::eq ? Compare::equal
                            : node.op == Op::ne ? Compare::not_equal
                            : node.op == Op::lt ? Compare::less
                            : node.op == Op::le ? Compare::less_equal
                            : node.op == Op::gt ? Compare::greater
                                                : Compare::greater_equal;
                if (turned)
                    how = how == Compare::less ? Compare::greater
                        : how == Compare::greater ? Compare::less
                        : how == Compare::less_equal ? Compare::greater_equal
                        : how == Compare::greater_equal ? Compare::less_equal
                                                        : how;
                const InputKind kind = kinds.at(*name);
                const bool equality = how == Compare::equal || how == Compare::not_equal;
                if (kind == InputKind::boolean && literal->value.type() == Type::boolean && equality)
                    return Condition::compare(inputs.at(*name), how, literal->value.as_bool() ? 1 : 0);
                if ((kind == InputKind::number || (kind == InputKind::choice && equality)) && literal->value.is_number())
                    return Condition::compare(inputs.at(*name), how,
                                              literal->value.type() == Type::integer ? static_cast<double>(literal->value.as_int()) : literal->value.as_double());
                return std::nullopt;
            }
            default: return std::nullopt;
        }
    }

    std::expected<Condition, Error> read_text(const Node& node, std::string_view text) const {
        auto parsed = mlibs::expr::parse(text);
        if (!parsed) return std::unexpected(problem(node, std::format("`when`: {}", parsed.error().text()), parsed.error().hint));
        auto tree = checked(*parsed);
        if (!tree) return std::unexpected(problem(node, std::format("`when`: {}", tree.error())));
        if (auto simple = lowered(tree->node())) return std::move(simple->from_text(std::string(text)));
        const std::array writes{mlibs::expr::Assignment{std::string(truth_field), std::move(*tree)}};
        auto program = mlibs::expr::Program::compile(builder.fields(), writes, "$self");
        if (!program) return std::unexpected(problem(node, std::format("`when`: {}", program.error().text()), program.error().hint));
        return std::move(Condition::program(std::move(*program)).from_text(std::string(text)));
    }


    std::expected<Condition, Error> read_condition(const Node& node) const {

        // A condition written as text (D-398): mlibs.expr's, lowered to comparisons where it can be, else compiled.

        if (const auto text = node.text()) return read_text(node, *text);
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
                // A choice is compared with one of its names.
                if (const auto names = choice_names.find(*input.text()); names != choice_names.end()) {
                    const auto at = value.text() ? std::ranges::find(names->second, *value.text()) : names->second.end();
                    if (at == names->second.end() || (how != Compare::equal && how != Compare::not_equal))
                        return std::unexpected(problem(value, std::format("the choice `{}` is compared, `==` or `!=`, with one of its names", *input.text())));
                    return Condition::compare(found->second, how, static_cast<double>(at - names->second.begin() + 1));
                }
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
                if (auto wrong = keys(item, {"name", "type", "initial", "choices", "doc"}, "an input")) return std::unexpected(std::move(*wrong));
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
                } else if (type == "choice") {
                    const Node list = item["choices"];
                    if (!list.is_array() || list.size() == 0) return std::unexpected(problem(list ? list : item, "a choice lists its names", "`\"choices\": [\"walk\", \"run\"]`"));
                    std::vector<std::string> names;
                    for (const Node& one : list.items()) {
                        if (!one.text() || one.text()->empty()) return std::unexpected(problem(one, "a choice's name is a text"));
                        if (std::ranges::contains(names, *one.text())) return std::unexpected(problem(one, std::format("`{}` is named twice", *one.text())));
                        names.emplace_back(*one.text());
                    }
                    if (initial && (!initial.text() || !std::ranges::contains(names, *initial.text())))
                        return std::unexpected(problem(initial, "a choice's initial value is one of its names"));
                    choice_names[*named] = names;
                    input = builder.choice(*named, std::move(names), initial ? *initial.text() : std::string_view{});
                } else {
                    return std::unexpected(problem(item["type"] ? item["type"] : item, "an input's type is `boolean`, `number`, `trigger` or `choice`"));
                }
                if (!inputs.emplace(*named, input).second) return std::unexpected(problem(item["name"], std::format("the input `{}` is named twice", *named)));
                kinds[*named] = type == "boolean" ? InputKind::boolean : type == "number" ? InputKind::number : type == "trigger" ? InputKind::trigger : InputKind::choice;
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
                // Without `to`: internal, taken without leaving its source (it answers an event).
                if (!to) transition.internal = true;
                else if (const auto found = to.text() ? states.find(*to.text()) : states.end(); found != states.end()) transition.to = found->second;
                else return std::unexpected(problem(to, "`to` is not a state of the chart", "name a state, or leave `to` out for an internal transition"));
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
                    case InputKind::choice: {
                        const auto names = chart.choices(term.input);
                        const auto place = static_cast<std::size_t>(term.value);
                        stack.push_back(std::format(R"({{"input":{},"{}":{}}})", input, term.how == Compare::equal ? "==" : "!=",
                                                    mlibs::json::quote(place >= 1 && place <= names.size() ? names[place - 1] : std::string())));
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
                               kind == InputKind::boolean ? "boolean" : kind == InputKind::number ? "number" : kind == InputKind::trigger ? "trigger" : "choice");
            if (kind == InputKind::choice) {
                out += ",\"choices\":[";
                const auto names = chart.choices(input);
                for (std::size_t at = 0; at < names.size(); ++at) out += std::format("{}{}", at ? "," : "", mlibs::json::quote(names[at]));
                out += "]";
                if (const auto place = static_cast<std::size_t>(chart.initial(input)); place >= 1 && place <= names.size())
                    out += std::format(",\"initial\":{}", mlibs::json::quote(names[place - 1]));
            }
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
            out += std::format("{}{{\"from\":{}", first ? "" : ",", transition.from == root ? std::string("\"*\"") : mlibs::json::quote(chart.name(transition.from)));
            if (!transition.internal) out += std::format(",\"to\":{}", mlibs::json::quote(chart.name(transition.to)));
            first = false;
            if (transition.on) out += std::format(",\"on\":{}", mlibs::json::quote(chart.name(*transition.on)));
            if (!transition.when.source().empty()) out += std::format(",\"when\":{}", mlibs::json::quote(transition.when.source()));
            else if (!transition.when.always()) out += std::format(",\"when\":{}", condition_text(chart, transition.when));
            if (transition.after) out += std::format(",\"after\":{}", number_text(mlibs::time::to_seconds(*transition.after)));
            out += "}";
        }
        out += "]";
    }
    return out + "}";
}

}  // namespace mlibs::statechart
