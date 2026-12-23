// omui.ui.canvas.design: the subject `behavior` (see design.cppm). A designed change — a state, a transition, a name —
// is worked out here as changes at JSON pointers, which meng.agent.documents splices into the module's text.
module omui.ui.canvas.design;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import mlibs.log;
import mlibs.ts;
import meng.agent.documents;
import omui.ui.canvas.kit;

namespace omui::world::design {

namespace {

namespace os = mcpplibs::os;
namespace agent = meng::agent;
namespace documents = meng::agent::documents;
using agent::DesignNode;
using agent::DesignProperty;
using agent::json_text;
using agent::ValueType;
using mlibs::json::escape;
using mlibs::json::Node;

constexpr std::string_view suffix = ".behavior.xdef.ts";
constexpr std::array<std::string_view, 4> sections{"vars", "states", "transitions", "actions"};

// ── a file read ──

// The behaviours a module defines, or why it does not evaluate (the file named as it is asked for).
std::expected<mlibs::ts::Data, std::string> evaluated(const std::filesystem::path& directory, std::string_view text, std::string_view file) {
    constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"behavior", 1}};
    // Named by its whole path: what it imports beside itself is found from it.
    const std::string path = os::fs::generic_utf8(directory / os::fs::from_utf8(file));
    auto data = mlibs::ts::evaluate_source(text, path, {.modules = {{"omui/define", mlibs::ts::define_module(kinds)}}});
    if (!data) {
        std::string why = data.error().text();
        for (std::size_t at = why.find(path); at != std::string::npos; at = why.find(path, at + file.size())) why.replace(at, path.size(), file);
        return std::unexpected(std::move(why));
    }
    if (data->kind != "behavior") return std::unexpected(std::format("{} defines `{}`, not behaviours: export default defineBehavior({{ … }})", file, data->kind));
    return std::move(*data);
}

// Every problem the canvas's compiler finds in it, each where the module writes it.
std::optional<std::string> problems(const mlibs::ts::Data& data, std::string_view text, std::string_view file) {
    const auto compiled = world::check_behaviors(data.snapshot(), file);
    if (compiled) return std::nullopt;
    std::string out;
    for (const mlibs::json::Problem& problem : compiled.error()) {
        std::string_view pointer = problem.at;
        if (pointer.starts_with("/behavior")) pointer.remove_prefix(std::string_view("/behavior").size());
        const auto place = mlibs::ts::source::place(text, pointer);
        out += std::format("{}{}:{}{}{}{}{}", out.empty() ? "" : "\n", file, place ? std::format("{}:{}: ", place->line, place->column) : std::string(" "), pointer,
                           pointer.empty() ? "" : ": ", problem.message, problem.hint.empty() ? std::string() : std::format(" ({})", problem.hint));
    }
    return out;
}

// ── what is in a behaviour, and where ──

// A transition where it is written: its state's `on`, under its event, alone or in a list.
struct Transition {
    std::string pointer, state;  // its own, and its state's
    std::string from, event;
    std::size_t place = 0;   // in its event's list
    std::size_t length = 1;  // how many the event has
    std::size_t events = 1;  // how many events its state answers
    bool        listed = false;
    Node        value;
};
// Those of `states` (at `base`), in the file's order: a state's, then its children's. Their place among them is their
// index in an address.
void collect(const Node& states, const std::string& base, std::vector<Transition>& out) {
    for (const auto& [name, state] : states.members()) {
        const std::string at = std::format("{}/{}", base, escape(name));
        const Node on = state["on"];
        for (const auto& [event, value] : on.members()) {
            Transition one{.pointer = std::format("{}/on/{}", at, escape(event)), .state = at, .from = name, .event = event, .events = on.size(), .value = value};
            if (!value.is_array()) {
                out.push_back(std::move(one));
                continue;
            }
            const std::string list = one.pointer;
            one.listed = true;
            one.length = value.size();
            for (const Node& item : value.items()) {
                one.pointer = std::format("{}/{}", list, one.place);
                one.value = item;
                out.push_back(one);
                ++one.place;
            }
        }
        collect(state["states"], at + "/states", out);
    }
}
std::vector<Transition> transitions_of(const Node& behavior, const std::string& at) {
    std::vector<Transition> out;
    collect(behavior["states"], at + "/states", out);
    return out;
}

// The state `name` (each is named once in its behaviour): its pointer.
std::optional<std::string> find_state(const Node& states, const std::string& base, std::string_view name) {
    for (const auto& [key, state] : states.members()) {
        const std::string at = std::format("{}/{}", base, escape(key));
        if (key == name) return at;
        if (auto inside = find_state(state["states"], at + "/states", name)) return inside;
    }
    return std::nullopt;
}
std::string state_names(const Node& states, std::string_view between = " ") {
    std::string out;
    for (const auto& [name, state] : states.members()) {
        out += (out.empty() ? "" : std::string(between)) + name;
        if (const std::string inside = state_names(state["states"], between); !inside.empty()) out += std::string(between) + inside;
    }
    return out;
}

struct Located {
    std::string pointer;  // of `transitions`, a section the file has not: its behaviour's
    std::string kind;     // file, behavior, a section, or its item's: var, state, transition, action
};
std::expected<Located, std::string> locate(const Node& root, const std::string& stem, std::span<const std::string> inside) {
    if (inside.empty()) return Located{"", "file"};
    const std::string at = "/" + escape(inside[0]);
    const Node behavior = root.at(at);
    if (!behavior.is_object()) return std::unexpected(std::format("`{}` has no behaviour `{}`", stem, inside[0]));
    if (inside.size() == 1) return Located{at, "behavior"};
    const std::string& section = inside[1];
    if (!std::ranges::contains(sections, section)) return std::unexpected(std::format("`{}` is no part of a behaviour (vars, states, transitions, actions)", section));
    if (section == "transitions") {
        if (inside.size() == 2) return Located{at, section};
        const auto all = transitions_of(behavior, at);
        const auto index = documents::index_of(inside[2]);
        if (inside.size() > 3 || !index || *index >= all.size()) return std::unexpected(std::format("`{}` has no transition `{}` (by its index, of {})", inside[0], inside[2], all.size()));
        return Located{all[*index].pointer, "transition"};
    }
    std::string pointer = std::format("{}/{}", at, section);
    if (inside.size() == 2) return Located{pointer, section};
    if (section != "states" && inside.size() > 3) return std::unexpected(std::format("`{}` has no nodes inside it", inside[2]));
    for (std::size_t word = 2; word < inside.size(); ++word) {
        pointer += std::format("{}/{}", word > 2 ? "/states" : "", escape(inside[word]));
        if (!root.at(pointer)) return std::unexpected(std::format("`{}` has no {} `{}` there", inside[0], section == "states" ? "state" : section == "vars" ? "variable" : "action", inside[word]));
    }
    return Located{std::move(pointer), section == "states" ? "state" : section == "vars" ? "var" : "action"};
}

constexpr auto in_file = [](const Node& root, const documents::Address& at) { return locate(root, at.stem, at.inside); };

// ── names in expressions ──

// An expression's words: names, strings with their quotes, operators.
std::vector<std::string_view> words(std::string_view text) {
    const auto letter = [](char one) { return (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || one == '_' || (one >= '0' && one <= '9'); };
    std::vector<std::string_view> out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t begin = at;
        if (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r') {
            ++at;
            continue;
        }
        if (letter(text[at])) {
            while (at < text.size() && letter(text[at])) ++at;
        } else if (text[at] == '\'' || text[at] == '"') {
            for (++at; at < text.size() && text[at] != text[begin]; ++at)
                if (text[at] == '\\') ++at;
            at = std::min(at + 1, text.size());
        } else {
            const bool two = at + 1 < text.size() && std::ranges::contains(std::array<std::string_view, 6>{"==", "!=", "<=", ">=", "&&", "||"}, text.substr(at, 2));
            at += two ? 2 : 1;
        }
        out.push_back(text.substr(begin, at - begin));
    }
    return out;
}

enum class Name : std::uint8_t { variable, state };

// `text` with the variable or state `from` called `to` wherever it names it — `vars.step`, `set('step', …)`; what
// `state` is compared with —, the rest as it is written.
std::string renamed_in(std::string_view text, Name kind, std::string_view from, std::string_view to) {
    const std::vector<std::string_view> all = words(text);
    const auto word = [&](std::size_t index) { return index < all.size() ? all[index] : std::string_view(); };
    const auto before = [&](std::size_t index, std::size_t back) { return back <= index ? all[index - back] : std::string_view(); };
    const auto equality = [](std::string_view one) { return one == "==" || one == "!="; };
    std::string out;
    std::size_t copied = 0;
    bool        among = false;  // inside the list of `state in ['a', 'b']`
    for (std::size_t index = 0; index < all.size(); ++index) {
        const std::string_view one = all[index];
        const bool text_of_it = one.size() >= 2 && (one.front() == '\'' || one.front() == '"') && one.substr(1, one.size() - 2) == from;
        bool names_it = false;
        if (kind == Name::variable) {
            names_it = (one == from && before(index, 1) == "." && before(index, 2) == "vars" && before(index, 3) != ".") ||
                       (text_of_it && before(index, 1) == "(" && before(index, 2) == "set");
        } else {
            if (one == "[" && before(index, 1) == "in" && before(index, 2) == "state") among = true;
            if (one == "]") among = false;
            names_it = text_of_it && (among || (equality(before(index, 1)) && before(index, 2) == "state" && before(index, 3) != ".") ||
                                      (equality(word(index + 1)) && word(index + 2) == "state" && word(index + 3) != "."));
        }
        if (!names_it) continue;
        const std::size_t begin = static_cast<std::size_t>(one.data() - text.data()) + (text_of_it ? 1 : 0);
        out.append(text.substr(copied, begin - copied)).append(to);
        copied = begin + from.size();
    }
    return out.append(text.substr(copied));
}

// Every expression of a behaviour with its pointer: conditions, and what states, transitions and actions do.
void each_expression(const Node& behavior, const std::string& at, const std::function<void(const std::string&, std::string_view)>& each) {
    const auto one_or_list = [&](const Node& value, const std::string& pointer) {
        if (const auto text = value.text()) each(pointer, *text);
        const auto items = value.items();
        for (std::size_t index = 0; index < items.size(); ++index)
            if (const auto text = items[index].text()) each(std::format("{}/{}", pointer, index), *text);
    };
    const auto states = [&](this const auto& self, const Node& inside, const std::string& base) -> void {
        for (const auto& [name, state] : inside.members()) {
            const std::string here = std::format("{}/{}", base, escape(name));
            one_or_list(state["entry"], here + "/entry");
            one_or_list(state["exit"], here + "/exit");
            self(state["states"], here + "/states");
        }
    };
    states(behavior["states"], at + "/states");
    for (const Transition& one : transitions_of(behavior, at)) {
        one_or_list(one.value["when"], one.pointer + "/when");
        one_or_list(one.value["do"], one.pointer + "/do");
    }
    for (const auto& [name, action] : behavior["actions"].members()) {
        const std::string here = std::format("{}/actions/{}", at, escape(name));
        one_or_list(action["when"], here + "/when");
        one_or_list(action["do"], here + "/do");
    }
}

// ── a designed change as changes at pointers ──

struct Steps {
    std::vector<std::string> made;

    void set(std::string_view pointer, std::string_view value) { made.push_back(std::format(R"({{"op":"behavior.set","pointer":{},"value":{}}})", json_text(pointer), value)); }
    void insert(std::string_view pointer, std::optional<std::size_t> index, std::string_view value) {
        made.push_back(std::format(R"({{"op":"behavior.insert","pointer":{},{}"value":{}}})", json_text(pointer), index ? std::format(R"("index":{},)", *index) : std::string(), value));
    }
    void remove(std::string_view pointer) { made.push_back(std::format(R"({{"op":"behavior.remove","pointer":{}}})", json_text(pointer))); }
    void move(std::string_view pointer, std::string_view list, std::size_t index) {
        made.push_back(std::format(R"({{"op":"behavior.move","pointer":{},"to":{},"index":{}}})", json_text(pointer), json_text(list), index));
    }
    void rename(std::string_view pointer, std::string_view to) { made.push_back(std::format(R"({{"op":"behavior.rename","pointer":{},"to":{}}})", json_text(pointer), json_text(to))); }
};
using Lowered = std::expected<std::vector<std::string>, std::string>;

std::string parent_of(std::string_view pointer) { return std::string(pointer.substr(0, pointer.rfind('/'))); }

// An object's text without some of its members.
std::string without(const Node& value, std::initializer_list<std::string_view> keys) {
    std::string out;
    for (const auto& [key, member] : value.members())
        if (!std::ranges::contains(keys, std::string_view(key))) out += std::format("{}{}:{}", out.empty() ? "" : ",", json_text(key), member.dump());
    return "{" + out + "}";
}

// The transition taken from where it is; what is left empty by it goes too (its state's `on` kept when `state_kept`:
// something is put there next).
void take(Steps& steps, const Transition& one, bool state_kept = false) {
    steps.remove(one.pointer);
    if (one.length > 1) return;
    if (one.listed) steps.remove(parent_of(one.pointer));
    if (one.events == 1 && !state_kept) steps.remove(one.state + "/on");
}
// One put under `event` of the state at `state`, before the state's `index`th on it (none: last).
void put(Steps& steps, const Node& root, const std::string& state, std::string_view event, std::string_view value, std::optional<std::size_t> index = std::nullopt) {
    if (!root.at(state + "/on")) steps.set(state + "/on", "{}");
    steps.insert(std::format("{}/on/{}", state, escape(event)), index, value);
}
// A named part taken out of its container; an emptied one goes too, with the `initial` that named a state of it.
void take_named(Steps& steps, const Node& root, const std::string& pointer) {
    steps.remove(pointer);
    const std::string container = parent_of(pointer);
    if (root.at(container).size() > 1) return;
    steps.remove(container);
    if (container.ends_with("/states") && root.at(parent_of(container))["initial"]) steps.remove(parent_of(container) + "/initial");
}
// A state put into `parent` (a behaviour or a state): the first in it is the one entered.
void put_state(Steps& steps, const Node& root, const std::string& parent, std::string_view name, std::string_view value) {
    const Node into = root.at(parent);
    if (into["states"].size() == 0 && !into["initial"] && !into["parallel"].boolean().value_or(false)) steps.set(parent + "/initial", json_text(name));
    if (!into["states"]) steps.set(parent + "/states", "{}");
    steps.set(std::format("{}/states/{}", parent, escape(name)), value);
}

struct Change {
    const Node&        asked;
    const Node&        root;
    std::string        node;      // the address asked
    Located            located;
    std::string        at;        // its behaviour's pointer
    Node               behavior;

    [[nodiscard]] std::unexpected<std::string> refuse(std::string text) const { return std::unexpected(std::move(text)); }
    [[nodiscard]] std::optional<Transition> transition() const {
        auto all = transitions_of(behavior, at);
        const auto found = std::ranges::find(all, located.pointer, &Transition::pointer);
        return found == all.end() ? std::nullopt : std::optional(std::move(*found));
    }
    [[nodiscard]] bool section() const { return std::ranges::contains(sections, located.kind) || located.kind == "file"; }

    Lowered rename(const std::optional<std::string>& to) const {
        if (!to || to->empty()) return refuse(std::format("a new name is a string, for `{}`", node));
        if (section()) return refuse(std::format("`{}` has no name of its own to change", node));
        if (located.kind == "transition") return refuse("a transition has no name: it is where it is from, its event and where it goes");
        Steps steps;
        const std::string from = documents::split(node).inside.back();
        if (*to == from) {
            steps.set(located.pointer, root.at(located.pointer).dump());  // named so already
            return steps.made;
        }
        const auto expressions = [&](Name kind) {
            each_expression(behavior, at, [&](const std::string& pointer, std::string_view text) {
                if (const std::string now = renamed_in(text, kind, from, *to); now != text) steps.set(pointer, json_text(now));
            });
        };
        if (located.kind == "var") expressions(Name::variable);
        if (located.kind == "state") {
            const auto initials = [&](this const auto& self, const Node& holder, const std::string& pointer) -> void {
                if (holder["initial"].text() == from) steps.set(pointer + "/initial", json_text(*to));
                for (const auto& [name, state] : holder["states"].members()) self(state, std::format("{}/states/{}", pointer, escape(name)));
            };
            initials(behavior, at);
            for (const Transition& one : transitions_of(behavior, at))
                if (one.value["to"].text() == from) steps.set(one.pointer + "/to", json_text(*to));
            expressions(Name::state);
        }
        steps.rename(located.pointer, *to);  // last: what is inside it is named by its old key until then
        return steps.made;
    }

    Lowered set() const {
        const auto property = asked["property"].text();
        const Node value = asked["value"];
        if (!property || !value) return {};  // said where it is made
        if (section()) return refuse(std::format("`{}` holds others and has no properties: set one of theirs", node));
        if (property == "name") return rename(value.text());
        Steps steps;
        if (located.kind == "var") {
            if (property != "type") return refuse(std::format("a variable has a `name` and a `type`, not `{}`", *property));
            steps.set(located.pointer, value.dump());
            return steps.made;
        }
        if (located.kind != "transition" || (property != "from" && property != "on")) return {};
        const auto to = value.text();
        if (!to) return refuse(property == "from" ? "`from` is a state's name" : "`on` is an event's name");
        const auto one = transition();
        if (*to == (property == "from" ? one->from : one->event)) {
            steps.set(one->pointer, one->value.dump());  // there already
            return steps.made;
        }
        const auto state = property == "from" ? find_state(behavior["states"], at + "/states", *to) : std::optional(one->state);
        if (!state) return refuse(std::format("the behaviour has no state `{}`: {}", *to, state_names(behavior["states"], ", ")));
        take(steps, *one, *state == one->state);
        put(steps, root, *state, property == "on" ? *to : one->event, one->value.dump());
        return steps.made;
    }

    // A copy (`from`): what that node holds, as a new one of its name (with a number where the name is taken) — or, of
    // a transition, from the same state on the same event.
    [[nodiscard]] std::expected<mlibs::json::Document, std::string> copy_of(std::string_view from) const {
        const documents::Address source = documents::split(from);
        if (source.stem != documents::split(node).stem) return refuse(std::format("`{}` is in another file: a copy stays in its own", from));
        const auto there = locate(root, source.stem, source.inside);
        if (!there) return refuse(there.error());
        const Node item = root.at(there->pointer);
        std::string members;
        if (there->kind == "var") members = std::format("{}:{}", json_text("type"), item.dump());
        else
            for (const auto& [key, member] : item.members()) members += std::format("{}{}:{}", members.empty() ? "" : ",", json_text(key), member.dump());
        std::string first;
        if (there->kind == "transition") {
            const std::string behavior_at = "/" + escape(source.inside.front());
            const auto all = transitions_of(root.at(behavior_at), behavior_at);
            const auto found = std::ranges::find(all, there->pointer, &Transition::pointer);
            if (found == all.end()) return refuse(std::format("no transition is at `{}`", from));
            first = std::format(R"("from":{},"on":{})", json_text(found->from), json_text(found->event));
        } else if (there->kind == "behavior" || there->kind == "state" || there->kind == "var" || there->kind == "action") {
            const std::string container = located.kind == "state" ? located.pointer + "/states" : located.pointer;
            std::string name = source.inside.back();
            for (int counter = 2; root.at(std::format("{}/{}", container, escape(name))); ++counter) name = std::format("{}-{}", source.inside.back(), counter);
            first = std::format(R"("name":{})", json_text(name));
        } else {
            return refuse(std::format("`{}` is where others are: copy one of them", from));
        }
        auto made = mlibs::json::Document::parse(std::format("{{{}{}{}}}", first, members.empty() ? "" : ",", members), "copy");
        if (!made) return refuse(made.error().text());
        return std::move(*made);
    }

    Lowered insert() const {
        std::optional<mlibs::json::Document> copied;
        if (const auto from = asked["from"].text()) {
            auto made = copy_of(*from);
            if (!made) return refuse(made.error());
            copied = std::move(*made);
        }
        const Node value = copied ? copied->root() : asked["value"];
        if (!value || (!section() && located.kind != "state")) return {};  // said where it is made
        if (!value.is_object()) return refuse(std::format("what goes into `{}` is an object with its {}", node, located.kind == "transitions" ? "`from` and `on`" : "`name`"));
        Steps steps;
        if (located.kind == "transitions") {
            const auto from = value["from"].text(), on = value["on"].text();
            if (!from || !on) return refuse(R"(a transition is inserted with the state it is `from` and the event it is `on`: {"from":"idle","on":"tap","to":"held"})");
            const auto state = find_state(behavior["states"], at + "/states", *from);
            if (!state) return refuse(std::format("the behaviour has no state `{}`: {}", *from, state_names(behavior["states"], ", ")));
            std::optional<std::size_t> place;
            if (const auto index = asked["index"].integer()) place = place_before(*state, *on, *index);
            put(steps, root, *state, *on, without(value, {"from", "on"}), place);
            return steps.made;
        }
        const auto name = value["name"].text();
        if (!name || name->empty()) return refuse(std::format("what goes into `{}` has a `name`", node));
        const std::string parent = located.kind == "states" ? at : located.pointer;
        const std::string container = located.kind == "state" ? parent + "/states" : located.pointer;
        if (root.at(std::format("{}/{}", container, escape(*name)))) return refuse(std::format("there is a `{}` in `{}` already", *name, node));
        if (located.kind == "state" || located.kind == "states") {
            put_state(steps, root, parent, *name, without(value, {"name"}));
            return steps.made;
        }
        if (!root.at(container)) steps.set(container, "{}");
        if (located.kind == "vars" && !value["type"].text()) return refuse(R"text(a variable has a `type`: "number", "boolean" or "choice(a, b)")text");
        steps.set(std::format("{}/{}", container, escape(*name)), located.kind == "vars" ? value["type"].dump() : without(value, {"name"}));
        return steps.made;
    }

    Lowered remove() const {
        if (section()) return refuse(std::format("`{}` is where others are: take out one of them", node));
        Steps steps;
        if (located.kind == "transition") take(steps, *transition());
        else if (located.kind == "behavior") steps.remove(located.pointer);
        else take_named(steps, root, located.pointer);
        return steps.made;
    }

    Lowered move() const {
        const auto into = asked["into"].text();
        if (!into) return {};  // said where it is made
        const documents::Address target = documents::split(*into);
        if (target.stem != documents::split(node).stem) return refuse(std::format("`{}` is in another file: a move stays in its own", *into));
        const auto there = locate(root, target.stem, target.inside);
        if (!there) return refuse(there.error());
        Steps steps;
        if (located.kind == "transition") {
            if (there->kind != "transitions" || there->pointer != at) return refuse(std::format("a transition moves among its behaviour's transitions; to another state, set its `from`: `{}` is none of these", *into));
            const auto one = transition();
            const std::size_t before = place_before(one->state, one->event, asked["index"].integer().value_or(std::numeric_limits<std::int64_t>::max()));
            if (before == one->place || before == one->place + 1)
                return refuse(std::format("`{}` is there already: a transition's order is among those of its state on the same event (`{}` on {} has {})", node, one->from, one->event, one->length));
            steps.move(one->pointer, parent_of(one->pointer), before);
            return steps.made;
        }
        if (located.kind != "state") return refuse(std::format("`{}` has no order and no other place", node));
        if (there->kind != "states" && there->kind != "state") return refuse(std::format("a state goes into a state, or a behaviour's `states`: `{}` is neither", *into));
        const std::string parent = there->kind == "states" ? parent_of(there->pointer) : there->pointer;
        if (parent == parent_of(parent_of(located.pointer))) return refuse(std::format("`{}` is there already: states have no order", node));
        if (parent == located.pointer || parent.starts_with(located.pointer + "/")) return refuse(std::format("`{}` cannot go inside itself", node));
        const std::string name = documents::split(node).inside.back();
        if (root.at(std::format("{}/states/{}", parent, escape(name)))) return refuse(std::format("there is a `{}` in `{}` already", name, *into));
        take_named(steps, root, located.pointer);
        put_state(steps, root, parent, name, root.at(located.pointer).dump());
        return steps.made;
    }

private:
    // How many of a state's transitions on `event` are before the behaviour's `index`th.
    [[nodiscard]] std::size_t place_before(const std::string& state, std::string_view event, std::int64_t index) const {
        std::size_t count = 0;
        const auto all = transitions_of(behavior, at);
        for (std::size_t one = 0; one < all.size() && static_cast<std::int64_t>(one) < index; ++one)
            if (all[one].state == state && all[one].event == event) ++count;
        return count;
    }
};

// What a designed node's change is made of (none: as it is asked — by pointer, or a property where it is written).
Lowered lower(std::string_view verb, const Node& asked, const Node& root) {
    const auto node = asked["node"].text();
    if (!node) return {};
    const documents::Address address = documents::split(*node);
    auto located = locate(root, address.stem, address.inside);
    if (!located) return {};  // said where it is made: not found
    const std::string at = address.inside.empty() ? std::string() : "/" + escape(address.inside.front());
    const Change change{.asked = asked, .root = root, .node = *node, .located = std::move(*located), .at = at, .behavior = root.at(at)};
    if (verb == "set") return change.set();
    if (verb == "insert") return change.insert();
    if (verb == "remove") return change.remove();
    if (verb == "move") return change.move();
    return change.rename(asked["to"].text());
}

// Whether what is at a pointer may be one or a list of them: a transition under its event, operations.
bool one_or_list(std::string_view pointer) {
    const std::string_view last = pointer.substr(pointer.rfind('/') + 1);
    if (last == "do" || last == "entry" || last == "exit") return true;
    return parent_of(pointer).ends_with("/on") && std::ranges::contains(world::behavior_events(), last);
}

// ── what is said of it ──

// What takes a transition: "on pointer_down when hit != null".
std::string taken_label(const Transition& one) {
    const auto when = one.value["when"].text();
    return std::format("on {}{}", one.event, when ? " when " + *when : std::string());
}
std::string transition_label(const Transition& one) {
    const auto to = one.value["to"].text();
    return std::format("{}{} {}", one.from, to ? " → " + *to : std::string(), taken_label(one));
}

// An object as it is made: members in the order given, an absent one left out.
struct Object {
    std::string text;
    Object& put(std::string_view key, std::string_view json) {
        text += std::format("{}{}:{}", text.empty() ? "" : ",", json_text(key), json);
        return *this;
    }
    Object& given(std::string_view key, const Node& value) { return value ? put(key, value.dump()) : *this; }
    [[nodiscard]] std::string done() const { return "{" + text + "}"; }
};

std::string states_said(const Node& states, const std::string& base) {
    std::string out;
    for (const auto& [name, state] : states.members()) {
        const std::string address = base + "/" + name;
        Object one;
        one.put("name", json_text(name)).put("node", json_text(address));
        for (const std::string_view key : {"initial", "parallel", "at", "entry", "exit", "doc"}) one.given(key, state[key]);
        if (state["states"]) one.put("states", states_said(state["states"], address));
        out += (out.empty() ? "" : ",") + one.done();
    }
    return "[" + out + "]";
}

std::string behavior_said(const std::string& name, const Node& behavior, const std::string& address) {
    Object out;
    out.put("name", json_text(name)).put("node", json_text(address));
    for (const std::string_view key : {"doc", "priority", "initial"}) out.given(key, behavior[key]);
    out.put("states", states_said(behavior["states"], address + "/states"));
    std::string transitions, vars, actions;
    std::size_t index = 0;
    for (const Transition& one : transitions_of(behavior, "/" + escape(name))) {
        Object said;
        said.put("node", json_text(std::format("{}/transitions/{}", address, index++))).put("from", json_text(one.from)).put("on", json_text(one.event));
        for (const std::string_view key : {"to", "when", "do"}) said.given(key, one.value[key]);
        said.put("label", json_text(transition_label(one))).put("taken", json_text(taken_label(one)));
        transitions += (transitions.empty() ? "" : ",") + said.done();
    }
    for (const auto& [variable, type] : behavior["vars"].members())
        vars += (vars.empty() ? "" : ",") + Object{}.put("name", json_text(variable)).put("node", json_text(std::format("{}/vars/{}", address, variable))).given("type", type).done();
    for (const auto& [action, value] : behavior["actions"].members()) {
        Object said;
        said.put("name", json_text(action)).put("node", json_text(std::format("{}/actions/{}", address, action)));
        for (const auto& [key, member] : value.members()) said.put(key, member.dump());
        actions += (actions.empty() ? "" : ",") + said.done();
    }
    return out.put("transitions", "[" + transitions + "]").put("vars", "[" + vars + "]").put("actions", "[" + actions + "]").done();
}

}  // namespace

// ── the subject ──

Behaviors::Behaviors(std::filesystem::path directory)
    : Designed({.name = "behavior", .interface_name = "omui.behavior@1", .capabilities = {.observation = true, .control = true}, .operations = catalog,
                .listing = design::listing, .guide = design::guide},
               {.name = "behavior",
             .suffix = suffix,
             .directory = std::filesystem::absolute(directory),
             .locate = [](const Node& root, const std::string& stem, std::span<const std::string> inside) -> std::expected<documents::Located, std::string> {
                 auto located = locate(root, stem, inside);
                 if (!located) return std::unexpected(located.error());
                 return documents::Located{.pointer = std::move(located->pointer), .inside = std::nullopt};  // what goes inside is `lower`'s
             },
             .refused = [at = std::filesystem::absolute(directory)](std::string_view text, std::string_view file) -> std::optional<std::string> {
                 const auto data = evaluated(at, text, file);
                 return data ? problems(*data, text, file) : std::optional(data.error());
             },
             .value = [at = std::filesystem::absolute(directory)](std::string_view text, std::string_view file) -> std::expected<std::string, std::string> {
                 auto data = evaluated(at, text, file);
                 if (!data) return std::unexpected(std::move(data.error()));
                 return std::move(data->json);
             },
             .one_or_list = one_or_list,
             .steps = lower}) {}

std::vector<std::string> Behaviors::load() {
    if (!loaded_) loaded_.emplace();
    std::vector<std::string> names;
    for (const auto& [file, text] : texts()) {
        if (loaded_->find(file, text)) continue;
        loaded_->keep(file, text, {});
        const auto data = evaluated(files_.directory, text, file);
        const auto why = data ? problems(*data, text, file) : std::optional(data.error());
        if (why) mlibs::log::warn("behaviours not loaded: {}", *why);
        else if (auto loaded = world::load_behaviors(data->snapshot(), file)) names.append_range(std::move(*loaded));
    }
    return names;
}

void Behaviors::operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    if (operation == "behavior.check") return check(request, answer);
    change(operation, request, answer);
    if (loaded_) (void)load();
}

std::expected<std::string, std::string> Behaviors::apply(const std::map<std::string, std::string>& texts, Reason) {
    auto applied = files_.apply(texts);
    if (loaded_) (void)load();
    return applied;
}

void Behaviors::check(const agent::Request& request, agent::Answer& answer) const {
    const auto file = request["file"].text();
    if (!file) return answer.fail(openas::error_code::invalid_argument, std::format("`behavior.check` names its `file`: a <name>{}", suffix));
    auto text = os::fs::read(files_.path(*file));
    if (!text) return answer.fail(openas::error_code::not_found, std::format("cannot read {}: {}", *file, text.error().message()));
    const auto data = evaluated(files_.directory, *text, *file);
    if (!data) return answer.fail(openas::error_code::invalid_argument, data.error());
    if (const auto why = problems(*data, *text, *file)) return answer.fail(openas::error_code::invalid_argument, *why);
    const auto document = mlibs::json::Document::parse(data->json, *file);
    const std::string stem = file->substr(0, file->size() - (file->ends_with(suffix) ? suffix.size() : 0));
    const auto        one = request["behavior"].text();
    std::string       said, names;
    for (const auto& [name, behavior] : document->root().members()) {
        names += (names.empty() ? "" : ", ") + name;
        if (!one || *one == name) said += (said.empty() ? "" : ",") + behavior_said(name, behavior, std::format("{}/{}", stem, name));
    }
    if (one && said.empty()) return answer.fail(openas::error_code::not_found, std::format("{} has no behaviour `{}`: {}", *file, *one, names));
    answer.data(std::format(R"({{"ok":true,"file":{},"behaviors":[{}]}})", json_text(*file), said));
    answer.result();
}

std::expected<std::vector<DesignNode>, std::string> Behaviors::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const auto& [file, text] : texts()) {
            const auto document = files_.read(text, file);
            const std::string stem = file.substr(0, file.size() - suffix.size());
            out.push_back({.address = stem, .kind = "file", .label = document ? stem : stem + " (does not read)", .children = document ? document->root().size() : 0});
        }
        return out;
    }
    const auto opened = files_.node(address, in_file);
    if (!opened) return std::unexpected(opened.error());
    const auto& [place, document, located] = *opened;
    const Node root = document.root();
    const Node node = root.at(located.pointer);
    const auto add = [&](std::string_view name, std::string_view kind, std::string label, std::size_t children = 0) {
        out.push_back({.address = std::format("{}/{}", address, name), .kind = std::string(kind), .label = std::move(label), .children = children});
    };
    if (located.kind == "file") {
        for (const auto& [name, behavior] : root.members()) add(name, "behavior", std::format("{} ({} transitions)", name, transitions_of(behavior, "").size()), sections.size());
    } else if (located.kind == "behavior") {
        for (const std::string_view section : sections) add(section, section, std::string(section), section == "transitions" ? transitions_of(node, located.pointer).size() : node[section].size());
    } else if (located.kind == "states" || located.kind == "state") {
        const Node inside = located.kind == "states" ? node : node["states"];
        for (const auto& [name, state] : inside.members()) add(name, "state", state["parallel"].boolean().value_or(false) ? name + " (parallel)" : name, state["states"].size());
    } else if (located.kind == "transitions") {
        std::size_t index = 0;
        for (const Transition& one : transitions_of(node, located.pointer)) add(std::to_string(index++), "transition", transition_label(one));
    } else if (located.kind == "vars") {
        for (const auto& [name, type] : node.members()) add(name, "var", std::format("{}: {}", name, type.text().value_or("?")));
    } else if (located.kind == "actions") {
        for (const auto& [name, action] : node.members()) add(name, "action", name);
    }
    return out;  // a transition, a variable, an action: nothing inside
}

std::vector<agent::NodeKind> Behaviors::kinds() const {
    const auto insert = [](std::string_view value) {
        return std::format(R"({{"op":"behavior.insert","node":{{"$parent":{{}}}},"index":{{"$index":{{}}}},"value":{}}})", value);
    };
    constexpr std::string_view remove = R"({"op":"behavior.remove","node":{"$address":{}}})";
    constexpr std::string_view move = R"({"op":"behavior.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})";
    // Named members are put at the end of theirs; a transition beside the one it is a copy of.
    constexpr std::string_view copy = R"({"op":"behavior.insert","node":{"$parent":{}},"from":{"$address":{}}})";
    constexpr std::string_view copy_beside = R"({"op":"behavior.insert","node":{"$parent":{}},"index":{"$index":{}},"from":{"$address":{}}})";
    return {
        {.kind = "file", .summary = "a module of canvas behaviours", .insert = insert(R"({"name":"behaviour","on":"canvas","initial":"idle","states":{"idle":{}}})")},
        {.kind = "behavior", .summary = "a behaviour a canvas names: its variables, states, transitions, the actions it adds to nodes, the priority presses are offered in", .remove = std::string(remove), .duplicate = std::string(copy)},
        {.kind = "vars", .summary = "the variables its conditions read", .insert = insert(R"({"name":"variable","type":"boolean"})")},
        {.kind = "var", .summary = "a variable: its name and type; written by `set('<name>', value)`, read as `vars.<name>`", .remove = std::string(remove), .duplicate = std::string(copy)},
        {.kind = "states", .summary = "its top states", .insert = insert(R"({"name":"state"})")},
        {.kind = "state", .summary = "a state: what entering and leaving it do, its child states and the one entered first, or all of them at once (parallel)",
         .insert = insert(R"({"name":"state"})"), .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy)},
        {.kind = "transitions", .summary = "its transitions in the file's order; earlier ones first from the same state on the same event", .insert = insert(R"({"from":"idle","on":"tap"})")},
        {.kind = "transition", .summary = "a transition: from a state, on an event, when a condition of the event holds; to a state (none: it stays), doing operations",
         .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy_beside)},
        {.kind = "actions", .summary = "the actions it adds to a canvas's nodes", .insert = insert(R"json({"name":"action","do":["select(node.key)"]})json")},
        {.kind = "action", .summary = "an action of a node: when it is offered, its arguments' types, its effect, what it does", .remove = std::string(remove), .duplicate = std::string(copy)},
    };
}

std::expected<std::vector<DesignProperty>, std::string> Behaviors::properties(std::string_view address) {
    const auto opened = files_.node(address, in_file);
    if (!opened) return std::unexpected(opened.error());
    const auto& [place, document, located] = *opened;
    const Node root = document.root();
    const Node node = root.at(located.pointer);
    std::vector<DesignProperty> out;
    const auto add = [&](std::string_view property, ValueType type, const Node& value, bool optional = true, std::string values = {}) {
        out.push_back(files_.property(address, property, type, value, optional, std::move(values)));
    };
    // A value the file holds elsewhere than at `<node>/<property>`: a key's name, a transition's state and event.
    const auto add_said = [&](std::string_view property, ValueType type, std::string_view value, std::string values = {}) {
        add(property, type, Node{}, false, std::move(values));
        out.back().value = json_text(value);
    };
    const auto child_names = [&] {
        std::string names;
        for (const auto& [name, state] : node["states"].members()) names += (names.empty() ? "" : " ") + name;
        return names;
    };
    if (located.kind == "behavior" || located.kind == "state" || located.kind == "var" || located.kind == "action") add_said("name", ValueType::text, place.inside.back());
    if (located.kind == "behavior") {
        add("doc", ValueType::text, node["doc"]);
        add("initial", ValueType::choice, node["initial"], true, child_names());
        add("priority", ValueType::integer, node["priority"]);
    } else if (located.kind == "state") {
        add("doc", ValueType::text, node["doc"]);
        add("initial", ValueType::choice, node["initial"], true, child_names());
        add("parallel", ValueType::boolean, node["parallel"]);
        add("entry", ValueType::json, node["entry"]);
        add("exit", ValueType::json, node["exit"]);
        add("at", ValueType::vector, node["at"]);
    } else if (located.kind == "transition") {
        const std::string at = "/" + escape(place.inside.front());
        const auto all = transitions_of(root.at(at), at);
        const auto one = std::ranges::find(all, located.pointer, &Transition::pointer);
        add_said("from", ValueType::reference, one->from, "state");
        std::string events;
        for (const std::string_view event : world::behavior_events()) events += (events.empty() ? "" : " ") + std::string(event);
        add_said("on", ValueType::choice, one->event, std::move(events));
        add("to", ValueType::reference, node["to"], true, "state");
        add("when", ValueType::text, node["when"]);
        add("do", ValueType::json, node["do"]);
    } else if (located.kind == "var") {
        add("type", ValueType::text, node, false);
    } else if (located.kind == "action") {
        add("doc", ValueType::text, node["doc"]);
        add("when", ValueType::text, node["when"]);
        add("args", ValueType::json, node["args"]);
        add("effect", ValueType::choice, node["effect"], true, "read reversible irreversible external");
        add("answer", ValueType::text, node["answer"]);
        add("do", ValueType::json, node["do"], false);
    }
    return out;
}

}  // namespace omui::world::design
