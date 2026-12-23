// mlibs.ops: an operation catalog read and its table, listing and reference written.
module mlibs.ops;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.xdef.tool;
import mlibs.ts;
import mlibs.apart;
import mlibs.quote;

namespace mlibs::ops {
namespace {
// openas's four: what leaves the machine (a network, a publication, another process) is `external`.
constexpr std::array effects{std::string_view("read"), std::string_view("reversible"),
                             std::string_view("irreversible"), std::string_view("external")};
constexpr std::array costs{std::string_view("instant"), std::string_view("frame"),
                           std::string_view("bounded"), std::string_view("heavy")};
constexpr std::array scalar_types{std::string_view("bool"),   std::string_view("integer"),
                                  std::string_view("number"), std::string_view("seconds"),
                                  std::string_view("string"), std::string_view("json")};

bool dotted_name(std::string_view name) {
    if (name.empty() || name.find('.') == std::string_view::npos || name.front() == '.' ||
        name.back() == '.')
        return false;
    return std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
    });
}
bool type_name(std::string_view type) {
    if (type.empty())
        return false;
    if (std::ranges::find(scalar_types, type) != scalar_types.end())
        return true;
    // A named kind (a handle or a structured value): lowercase words joined by '-'.
    return std::ranges::all_of(type, [](char c) { return (c >= 'a' && c <= 'z') || c == '-'; });
}
std::string cpp_string(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        if (c == '\n') {
            out += "\\n";
            continue;
        }
        out += c;
    }
    return out + "\"";
}
std::string joined(const std::vector<std::string>& words) {
    std::string out;
    for (const std::string& word : words) out += (out.empty() ? "" : " ") + word;
    return out;
}
std::string identifier(std::string_view name) {
    std::string out;
    for (const char c : name)
        out += (c == '.' || c == '-') ? '_' : c;
    return out;
}
std::string effect_enum(std::string_view effect) {
    return "openas::Effect::" + std::string(effect);
}
std::string schema_type(std::string_view type, std::string_view doc, const std::vector<std::string>& values = {}) {
    std::string kind = "\"string\"", description(doc);
    if (type == "bool")
        kind = "\"boolean\"";
    else if (type == "integer")
        kind = "\"integer\"";
    else if (type == "number" || type == "seconds")
        kind = "\"number\"";
    else if (type == "json")
        kind.clear();
    else if (type == "path")
        description = std::format("a file or directory path{}{}", doc.empty() ? "" : ": ", doc);
    else if (type != "string")
        description = std::format("a {} (its id){}{}", type, doc.empty() ? "" : ": ", doc);
    if (type == "seconds")
        description = std::format("seconds{}{}", doc.empty() ? "" : ": ", doc);
    std::string schema = "{";
    if (!values.empty())
        kind = "\"string\"";
    if (!kind.empty())
        schema += "\"type\": " + kind;
    if (!values.empty()) {
        schema += ", \"enum\": [";
        for (std::size_t index = 0; index < values.size(); ++index) schema += std::format("{}{}", index ? ", " : "", mlibs::quote::json(values[index]));
        schema += "]";
    }
    if (!description.empty())
        schema += std::format("{}\"description\": {}", kind.empty() ? "" : ", ",
                              mlibs::quote::json(description));
    return schema + "}";
}
}  // namespace

namespace {

using mlibs::json::Node;

// A value's text, or `fallback` when it is not text (absent).
std::string text_or(const Node& n, std::string fallback = {}) { return n.text().value_or(std::move(fallback)); }
bool flag_or(const Node& n, bool fallback = false) { return n.boolean().value_or(fallback); }

std::expected<Catalog, std::vector<std::string>> read_root(const mlibs::json::Document& doc, std::string_view file) {
    std::vector<std::string> problems;
    const auto at = [&](const Node& node) { return static_cast<int>(doc.problem(node, {}).line); };
    const auto problem = [&](int line, std::string message) {
        problems.push_back(std::format("{}:{}: {}", file, line, std::move(message)));
    };
    Catalog catalog;
    if (const auto wrong = mlibs::xdef::format_problem(doc.root()["$format"].text(), "ops", catalog_version)) problem(1, *wrong);  // a reader's first check (D-209)
    const Node head = doc.root()["ops"];
    if (!head.is_object())
        problem(1, "no `ops` object: { \"ops\": { product, module, namespace, doc, operations, tiers } }, as defineOps evaluates");
    else {
        catalog.product = text_or(head["product"]);
        catalog.module = text_or(head["module"]);
        catalog.ns = text_or(head["namespace"]);
        catalog.doc = text_or(head["doc"]);
        catalog.generated = text_or(head["generated"], "src/control");
        catalog.partition = text_or(head["partition"], "catalog");
        if (catalog.product.empty() || catalog.module.empty() != catalog.ns.empty())
            problem(at(head), "the catalog names its product, and the module holding its table "
                              "with that table's namespace (or neither)");
    }
    std::set<std::string> names;
    if (const Node list = head["operations"]; list.is_array()) {
        for (const Node& entry : list.items()) {
            const int line = at(entry);
            if (!entry.is_object()) {
                problem(line, "an operation is an object");
                continue;
            }
            Operation operation;
            operation.line = line;
            operation.name = text_or(entry["name"]);
            operation.effect = text_or(entry["effect"]);
            operation.summary = text_or(entry["summary"]);
            operation.result = text_or(entry["result"]);
            operation.cost = text_or(entry["cost"], "instant");
            operation.undo = text_or(entry["undo"]);
            operation.person = flag_or(entry["person"]);
            operation.cancellable = flag_or(entry["cancellable"]);
            operation.delegated = flag_or(entry["delegated"]);
            operation.undoable = flag_or(entry["undoable"]);
            operation.terminal = flag_or(entry["terminal"]);
            operation.places = flag_or(entry["places"]);
            if (!dotted_name(operation.name))
                problem(line, std::format("`{}` is not a dotted lowercase name (domain.verb)",
                                          operation.name));
            else if (!names.insert(operation.name).second)
                problem(line, std::format("`{}` is in the catalog twice", operation.name));
            if (std::ranges::find(effects, std::string_view(operation.effect)) == effects.end())
                problem(line, std::format("`{}`: effect `{}` is not read, reversible, "
                                          "irreversible or external (openas)",
                                          operation.name, operation.effect));
            if (std::ranges::find(costs, std::string_view(operation.cost)) == costs.end())
                problem(line, std::format("`{}`: cost `{}` is not instant, frame, bounded or heavy",
                                          operation.name, operation.cost));
            if (operation.summary.empty())
                problem(line, std::format("`{}` says what it does (summary)", operation.name));
            if (operation.delegated && operation.effect == "read")
                problem(line, std::format("`{}` runs what it names: its effect is the most that "
                                          "can be (not read)",
                                          operation.name));
            if (operation.places && operation.effect == "read")
                problem(line, std::format("`{}` reads: it writes no places", operation.name));
            if (operation.undoable && operation.effect != "reversible")
                problem(line, std::format("`{}`: only a reversible operation is in the history "
                                          "(undoable)",
                                          operation.name));
            if (operation.effect == "read" && !operation.undo.empty())
                problem(line, std::format("`{}` reads: nothing to undo", operation.name));
            if (operation.effect != "read" && operation.undo.empty())
                problem(line, std::format("`{}` changes something: say how it is undone (undo; "
                                          "`none: why` when it cannot be)",
                                          operation.name));
            if (!operation.result.empty() && !type_name(operation.result))
                problem(line,
                        std::format("`{}`: result type `{}`", operation.name, operation.result));
            for (const Node& parameter : entry["params"].items()) {
                    if (!parameter.is_object()) {
                        problem(at(parameter), "a parameter is { name, type, doc }");
                        continue;
                    }
                    OpParameter value{text_or(parameter["name"]), text_or(parameter["type"]), text_or(parameter["doc"]), flag_or(parameter["optional"]), text_or(parameter["space"]), {}};
                    for (const Node& word : parameter["values"].items()) {
                        const std::string one = text_or(word);
                        if (one.empty() || !std::ranges::all_of(one, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; }))
                            problem(at(word), std::format("`{}`: parameter `{}`: a value of its set is one lowercase word (`{}`)", operation.name, value.name, one));
                        else if (std::ranges::contains(value.values, one))
                            problem(at(word), std::format("`{}`: parameter `{}` lists `{}` twice", operation.name, value.name, one));
                        value.values.push_back(one);
                    }
                    if (!value.values.empty() && value.values.size() < 2)
                        problem(at(parameter), std::format("`{}`: parameter `{}`: a set has two values at least", operation.name, value.name));
                    if (!value.values.empty() && (value.type == "bool" || value.type == "integer" || value.type == "number" || value.type == "seconds" || value.type == "json"))
                        problem(at(parameter), std::format("`{}`: parameter `{}`: a set is of words (a string or a kind), not {}", operation.name, value.name, value.type));
                    if (!value.space.empty() && value.space != "plane" && value.space != "lattice-2d")
                        problem(at(parameter), std::format("`{}`: parameter `{}` has space `{}` (plane, lattice-2d)", operation.name, value.name, value.space));
                    if (value.name.empty() || !type_name(value.type))
                        problem(at(parameter),
                                std::format("`{}`: parameter `{}` needs a name and a type (bool, "
                                            "integer, number, seconds, string, json or a kind)",
                                            operation.name, value.name));
                    operation.parameters.push_back(std::move(value));
                }
            catalog.operations.push_back(std::move(operation));
        }
    }
    if (catalog.operations.empty())
        problem(1, "a catalog lists at least one operation");
    // A request as it is sent: the operation, then the arguments as written. Each argument is one of the
    // operation's parameters, and none it needs is left out — so what the catalog shows is accepted as shown.
    const auto request_of = [&](const Operation& operation, const Node& arguments, std::string_view where) {
        std::string line = std::format("{{\"op\":{}", mlibs::quote::json(operation.name));
        for (const auto& [key, value] : arguments.members()) {
            if (key == "op") continue;
            const auto named = std::ranges::find(operation.parameters, key, &OpParameter::name);
            if (named == operation.parameters.end())
                problem(at(value), std::format("{}: `{}` has no parameter `{}`", where, operation.name, key));
            else if (!named->values.empty() && !std::ranges::contains(named->values, text_or(value)))
                problem(at(value), std::format("{}: `{}`: `{}` is {}, none of its set", where, operation.name, key, value.dump()));
            line += std::format(",{}:{}", mlibs::quote::json(key), value.dump());
        }
        for (const OpParameter& parameter : operation.parameters)
            if (!parameter.optional && !arguments[parameter.name])
                problem(at(arguments), std::format("{}: `{}` needs `{}`", where, operation.name, parameter.name));
        return line + "}";
    };
    {
        std::size_t index = 0;
        for (const Node& entry : head["operations"].items()) {
            if (!entry.is_object()) continue;
            Operation& operation = catalog.operations[index++];
            for (const Node& keyword : entry["keywords"].items()) {
                const std::string word = text_or(keyword);
                if (word.empty() || !std::ranges::all_of(word, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }))
                    problem(at(keyword), std::format("`{}`: a keyword is one lowercase word (`{}`)", operation.name, word));
                operation.keywords.push_back(word);
            }
            for (const Node& example : entry["examples"].items()) {
                if (!example.is_object()) {
                    problem(at(example), std::format("`{}`: an example is its arguments, an object ({{}} for none)", operation.name));
                    continue;
                }
                operation.examples.push_back(request_of(operation, example, "an example"));
            }
        }
    }
    // What to send next after an operation: requests of the catalog, checked as a task's steps are.
    // Another catalog's operation, by its whole name (`omui/ui.capture`): sent as the operation's name, its
    // arguments as written; what it is and takes are its own catalog's, which the workspace's lint reads.
    const auto elsewhere = [&](std::string_view name) { return name.find('/') != std::string_view::npos; };
    const auto request_elsewhere = [&](std::string_view name, const Node& arguments) {
        const std::string whole(name);
        if (!std::ranges::contains(catalog.refers, whole)) catalog.refers.push_back(whole);
        std::string line = std::format("{{\"op\":{}", mlibs::quote::json(name.substr(name.find('/') + 1)));
        for (const auto& [key, value] : arguments.members())
            if (key != "op") line += std::format(",{}:{}", mlibs::quote::json(key), value.dump());
        return line + "}";
    };
    {
        std::size_t index = 0;
        for (const Node& entry : head["operations"].items()) {
            if (!entry.is_object()) continue;
            const std::size_t mine = index++;
            for (const Node& follow : entry["next"].items()) {
                const std::string why = text_or(follow["why"]), name = text_or(follow["request"]["op"]);
                if (!why.empty() && elsewhere(name)) {
                    catalog.operations[mine].next.emplace_back(why, request_elsewhere(name, follow["request"]));
                    continue;
                }
                const auto operation = std::ranges::find_if(catalog.operations, [&](const Operation& listed) { return listed.name == name; });
                if (why.empty() || operation == catalog.operations.end()) {
                    problem(at(follow), std::format("`{}`: what is sent next is {{ why, request: {{ op, … }} }}, a request of the catalog (`{}` is not one of its operations)",
                                                    catalog.operations[mine].name, name));
                    continue;
                }
                catalog.operations[mine].next.emplace_back(why, request_of(*operation, follow["request"], std::format("`{}` next", catalog.operations[mine].name)));
            }
        }
    }
    std::set<std::string> task_names;
    for (const Node& entry : head["tasks"].items()) {
        const int line = at(entry);
        if (!entry.is_object()) {
            problem(line, "a task is { name, summary, steps, doc? }");
            continue;
        }
        Task task{text_or(entry["name"]), text_or(entry["summary"]), text_or(entry["doc"]), {}, line};
        if (task.name.empty() || !std::ranges::all_of(task.name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }))
            problem(line, std::format("a task's name is lowercase words joined by `-` (`{}`)", task.name));
        else if (!task_names.insert(task.name).second)
            problem(line, std::format("task `{}` is in the catalog twice", task.name));
        if (task.summary.empty())
            problem(line, std::format("task `{}` says what it gets done (summary)", task.name));
        for (const Node& step : entry["steps"].items()) {
            const std::string name = text_or(step["op"]);
            if (step.is_object() && elsewhere(name)) {
                task.steps.push_back(request_elsewhere(name, step));
                continue;
            }
            const auto operation = std::ranges::find_if(catalog.operations, [&](const Operation& listed) { return listed.name == name; });
            if (!step.is_object() || operation == catalog.operations.end()) {
                problem(at(step), std::format("task `{}`: a step is a request of the catalog, {{ op, … }} (`{}` is not one of its operations)", task.name, name));
                continue;
            }
            task.steps.push_back(request_of(*operation, step, std::format("task `{}`", task.name)));
        }
        if (task.steps.empty())
            problem(line, std::format("task `{}` has the requests that do it (steps)", task.name));
        catalog.tasks.push_back(std::move(task));
    }
    std::set<std::string> rule_names;
    for (const Node& entry : head["rules"].items()) {
        const int line = at(entry);
        if (!entry.is_object()) {
            problem(line, "a rule is { name, summary, why, applies, check, bad?, good? }");
            continue;
        }
        Rule rule{text_or(entry["name"]), text_or(entry["summary"]), text_or(entry["why"]), text_or(entry["check"]), {}, {}, {}, line};
        if (rule.name.empty() || !std::ranges::all_of(rule.name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }))
            problem(line, std::format("a rule's name is lowercase words joined by `-` (`{}`)", rule.name));
        else if (!rule_names.insert(rule.name).second || std::ranges::any_of(catalog.tasks, [&](const Task& task) { return task.name == rule.name; }))
            problem(line, std::format("`{}` names another task or rule of the catalog", rule.name));
        if (rule.summary.empty() || rule.why.empty())
            problem(line, std::format("rule `{}` says what must hold (summary) and why (why)", rule.name));
        // A practice no checker holds is not a rule: it is a task's doc or an operation's summary.
        if (rule.check.empty())
            problem(line, std::format("rule `{}` names what holds it (check): `lint <rule>`, or an operation that refuses what breaks it", rule.name));
        for (const Node& applied : entry["applies"].items()) {
            const std::string name = text_or(applied);
            if (elsewhere(name)) {
                if (!std::ranges::contains(catalog.refers, name)) catalog.refers.push_back(name);
            } else if (!names.contains(name))
                problem(at(applied), std::format("rule `{}` applies to `{}`, not an operation of the catalog", rule.name, name));
            rule.applies.push_back(name);
        }
        if (rule.applies.empty())
            problem(line, std::format("rule `{}` names the operations it applies to (applies)", rule.name));
        // A rule an operation holds shows a request it refuses and one it takes, each as it is sent.
        for (const auto& [field, kept] : {std::pair{"bad", &rule.bad}, std::pair{"good", &rule.good}}) {
            const Node example = entry[field];
            if (!example) continue;
            const std::string name = text_or(example["op"]);
            if (!example.is_object() || name.empty()) {
                problem(at(example), std::format("rule `{}`: `{}` is a request, {{ op, … }}", rule.name, field));
                continue;
            }
            if (elsewhere(name)) *kept = request_elsewhere(name, example);
            else if (std::string_view(field) == "bad" && names.contains(name)) {
                std::string sent = std::format("{{\"op\":{}", mlibs::quote::json(name));
                for (const auto& [key, value] : example.members())
                    if (key != "op") sent += std::format(",{}:{}", mlibs::quote::json(key), value.dump());
                *kept = sent + "}";
            } else if (const auto operation = std::ranges::find_if(catalog.operations, [&](const Operation& listed) { return listed.name == name; }); operation != catalog.operations.end())
                *kept = request_of(*operation, example, std::format("rule `{}`", rule.name));
            else
                problem(at(example), std::format("rule `{}`: `{}` is not one of its operations", rule.name, name));
        }
        if (rule.check.starts_with("lint ") && (!rule.bad.empty() || !rule.good.empty()))
            problem(line, std::format("rule `{}` is held by the lint: its cases are the lint's own (lint --self-test), not requests", rule.name));
        catalog.rules.push_back(std::move(rule));
    }
    // An operation that shows no request of its own shows the first step of a task that is one: written once.
    for (Operation& operation : catalog.operations) {
        if (!operation.examples.empty()) continue;
        const std::string begins = std::format("{{\"op\":{}", mlibs::quote::json(operation.name));
        for (const Task& task : catalog.tasks) {
            const auto step = std::ranges::find_if(task.steps, [&](const std::string& line) { return line.starts_with(begins + ",") || line == begins + "}"; });
            if (step == task.steps.end()) continue;
            operation.examples.push_back(*step);
            break;
        }
    }
    for (const Node& entry : head["tiers"].items()) {
            const int line = at(entry);
            if (!entry.is_object()) {
                problem(line, "a tier is an object");
                continue;
            }
            Tier tier;
            tier.line = line;
            tier.name = text_or(entry["name"]);
            tier.view = text_or(entry["view"], "drawn");
            tier.doc = text_or(entry["doc"]);
            tier.reaction_ms = static_cast<int>(entry["reaction_ms"].integer().value_or(0));
            tier.actions_per_second = static_cast<int>(entry["actions_per_second"].integer().value_or(0));
            if (tier.name.empty())
                problem(line, "a tier has a name");
            if (tier.view != "drawn" && tier.view != "full")
                problem(line,
                        std::format("tier `{}`: view `{}` is drawn or full", tier.name, tier.view));
            if (tier.reaction_ms < 0 || tier.actions_per_second < 0)
                problem(line,
                        std::format("tier `{}`: reaction and rate are not negative", tier.name));
            for (const Node& item : entry["operations"].items()) {
                    const std::string name = text_or(item);
                    if (!names.contains(name))
                        problem(at(item),
                                std::format("tier `{}` uses `{}`, not an operation of the catalog",
                                            tier.name, name));
                    tier.operations.push_back(name);
                }
            if (tier.operations.empty())
                problem(line, std::format("tier `{}` names the operations it uses", tier.name));
            catalog.tiers.push_back(std::move(tier));
        }
    if (!problems.empty())
        return std::unexpected(std::move(problems));
    return catalog;
}

}  // namespace

std::expected<Catalog, std::vector<std::string>> read_catalog(std::string_view text,
                                                              std::string_view file) {
    auto doc = mlibs::json::Document::parse(text, std::string(file));
    if (!doc) return std::unexpected(std::vector<std::string>{doc.error().text()});
    return read_root(*doc, file);
}

std::expected<Catalog, std::vector<std::string>> read_catalog_file(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::utf8(file.filename());  // never through the code page
    if (const auto parsed = mlibs::xdef::parse_name(name); parsed && parsed->extension == "ts") {
        const auto workspace = mlibs::xdef::workspace_of(file);
        if (!workspace) {
            // In no workspace: the one define function a catalog takes, from "mlibs/define".
            constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"ops", catalog_version}};
            const auto data = mlibs::ts::evaluate(file, {.modules = {{"mlibs/define", mlibs::ts::define_module(kinds)}}});
            if (!data) return std::unexpected(std::vector<std::string>{std::format("{}: {}", name, data.error().message)});
            if (data->kind != "ops")
                return std::unexpected(std::vector<std::string>{std::format("{}: its default export is a `{}`, not defineOps(…) from \"mlibs/define\"", name, data->kind)});
            return read_catalog(data->snapshot(), name);
        }
        auto registry = mlibs::xdef::Registry::read(*workspace);
        if (!registry) return std::unexpected(std::vector<std::string>{registry.error()});
        auto text = mlibs::xdef::snapshot(file, *registry);
        if (!text) return std::unexpected(std::vector<std::string>{text.error().text()});
        auto doc = mlibs::json::Document::parse(*text, name.substr(0, name.size() - 3) + ".json");
        if (!doc) return std::unexpected(std::vector<std::string>{doc.error().text()});
        return read_root(*doc, name);
    }
    const auto text = mcpplibs::os::fs::read(file);
    if (!text) return std::unexpected(std::vector<std::string>{std::format("{}: cannot be read", name)});
    return read_catalog(*text, name);  // its JSON snapshot
}

// The mark before `length` bytes of data carried apart (mlibs.apart), as C++ literals, and how long it is.
std::string mark_literal(std::size_t length) {
    std::string out = "\"";
    for (const char character : mlibs::apart::mark(mlibs::apart::data_kind, length))
        out += character == '\0' ? std::string("\\0\" \"") : std::string(1, character);
    return out + "\"";
}
std::size_t marked(std::size_t length) { return mlibs::apart::mark(mlibs::apart::data_kind, length).size(); }

std::string emit_catalog_cpp(const Catalog& catalog, std::string_view source) {
    // The prose a program reads only when an agent asks for it (what a parameter or a task is, a rule's reasons): one
    // block of `words` the catalog's views point into, carried apart from a page's program (mlibs.apart's `data`); its
    // readers bring it back first (mlibs::apart::bring_data).
    std::string words;
    const auto word = [&](std::string_view text) -> std::string {
        if (text.empty()) return "\"\"";
        const std::size_t at = words.size();
        words += text;
        return std::format("std::string_view{{carried::words + {}, {}}}", at, text.size());
    };
    std::string out;  // the catalog's namespace, after the header and its words
    for (const auto& operation : catalog.operations) {
        if (operation.parameters.empty())
            continue;
        out += std::
            format("inline constexpr std::array<meng::agent::control::Parameter, {}> parameters_{}{{{{\n",
                   operation.parameters.size(), identifier(operation.name));
        for (const auto& parameter : operation.parameters)
            out += std::format("    {{{}, {}, {}, {}{}}},\n", cpp_string(parameter.name),
                               cpp_string(parameter.type), word(parameter.doc),
                               parameter.optional ? "true" : "false",
                               parameter.values.empty() ? std::string() : ", " + cpp_string(joined(parameter.values)));
        out += "}};\n";
    }
    for (const auto& operation : catalog.operations) {
        if (operation.examples.empty())
            continue;
        out += std::format("inline constexpr std::array<std::string_view, {}> examples_{}{{{{\n", operation.examples.size(), identifier(operation.name));
        for (const auto& example : operation.examples)
            out += std::format("    {},\n", cpp_string(example));
        out += "}};\n";
    }
    for (const auto& operation : catalog.operations) {
        if (operation.next.empty())
            continue;
        out += std::format("inline constexpr std::array<meng::agent::control::Way, {}> next_{}{{{{\n", operation.next.size(), identifier(operation.name));
        for (const auto& [why, request] : operation.next)
            out += std::format("    {{{}, {}}},\n", cpp_string(why), cpp_string(request));
        out += "}};\n";
    }
    out += std::format("\n// {}\ninline constexpr std::array<meng::agent::control::CatalogEntry, {}> "
                       "catalog{{{{\n",
                       catalog.doc, catalog.operations.size());
    for (const auto& operation : catalog.operations)
        out +=
            std::format("    {{{{{}, {}, {}}}, {}, {}, {}, meng::agent::control::Cost::{}, {}, {}, {}, {}, {}{}}},\n",
                        cpp_string(operation.name), effect_enum(operation.effect),
                        operation.person ? "true" : "false", cpp_string(operation.summary),
                        operation.parameters.empty() ? std::string("{}")
                                                     : "parameters_" + identifier(operation.name),
                        cpp_string(operation.result), operation.cost, cpp_string(operation.undo),
                        operation.cancellable ? "true" : "false",
                        operation.undoable ? "true" : "false",
                        operation.delegated ? "true" : "false",
                        operation.examples.empty() ? std::string("{}") : "examples_" + identifier(operation.name),
                        // The trailing members only as far as one is given: keywords, next, terminal, places.
                        operation.places ? std::format(", {}, {}, {}, true", cpp_string(joined(operation.keywords)), operation.next.empty() ? std::string("{}") : "next_" + identifier(operation.name),
                                                       operation.terminal ? "true" : "false")
                        : operation.terminal ? std::format(", {}, {}, true", cpp_string(joined(operation.keywords)), operation.next.empty() ? std::string("{}") : "next_" + identifier(operation.name))
                        : operation.next.empty() ? (operation.keywords.empty() ? std::string() : ", " + cpp_string(joined(operation.keywords)))
                                                 : std::format(", {}, next_{}", cpp_string(joined(operation.keywords)), identifier(operation.name)));
    out += "}};\n";
    // What an agent that knows nothing of it begins with (D-186): what it is, and its tasks.
    for (const auto& task : catalog.tasks) {
        out += std::format("\ninline constexpr std::array<std::string_view, {}> steps_{}{{{{\n", task.steps.size(), identifier(task.name));
        for (const auto& step : task.steps)
            out += std::format("    {},\n", cpp_string(step));
        out += "}};";
    }
    if (!catalog.tasks.empty()) {
        out += std::format("\ninline constexpr std::array<meng::agent::control::Task, {}> guide_tasks{{{{\n", catalog.tasks.size());
        for (const auto& task : catalog.tasks)
            out += std::format("    {{{}, {}, steps_{}{}}},\n", cpp_string(task.name), cpp_string(task.summary), identifier(task.name),
                               task.doc.empty() ? std::string() : ", " + word(task.doc));
        out += "}};";
    }
    // The rules that hold, each with what it applies to.
    for (const auto& rule : catalog.rules) {
        out += std::format("\ninline constexpr std::array<std::string_view, {}> applies_{}{{{{", rule.applies.size(), identifier(rule.name));
        for (const auto& name : rule.applies) out += std::format("{}, ", cpp_string(name));
        out += "}};";
    }
    if (!catalog.rules.empty()) {
        out += std::format("\ninline constexpr std::array<meng::agent::control::Rule, {}> guide_rules{{{{\n", catalog.rules.size());
        for (const auto& rule : catalog.rules) {
            // In turn: the order of a call's arguments is the compiler's, and the words' order is the file's.
            const std::string why = word(rule.why), check = word(rule.check), bad = word(rule.bad), good = word(rule.good);
            out += std::format("    {{{}, {}, {}, applies_{}, {}, {}, {}}},\n", cpp_string(rule.name), cpp_string(rule.summary), why, identifier(rule.name), check, bad, good);
        }
        out += "}};";
    }
    out += std::format("\ninline constexpr meng::agent::control::Guide guide{{{}, {}{}}};\n", cpp_string(catalog.doc), catalog.tasks.empty() ? "{}" : "guide_tasks",
                       catalog.rules.empty() ? "" : ", guide_rules");
    // The listing itself, for a program that serves the catalog (MCP, an agent's `describe … detail: full`) without its
    // file — after its mark (mlibs.apart's kind `data`): data a program reads, which a page's packer carries apart and
    // the page gives back when it is first read; every reader asks for it through mlibs::apart::present().
    const std::string listing = emit_catalog_json(catalog);
    out += std::format("}}  // namespace {0}\n\n// The listing ({1}.ops.json), as written beside this file, after its mark (mlibs.apart: data a page\n"
                       "// carries apart until it is first read — a reader asks for it through mlibs::apart::present).\n"
                       "namespace {0}::carried {{\ninline constexpr char listing[] = {2} R\"listing({3})listing\";\n}}  // namespace {0}::carried\n\n"
                       "export namespace {0} {{\ninline constexpr std::string_view listing{{carried::listing + {4}, {5}}};\n}}  // namespace {0}\n",
                       catalog.ns, catalog.product, mark_literal(listing.size()), listing, marked(listing.size()), listing.size());
    std::string head = std::format("// Generated by ops-gen from {} — do not edit.\n"
                                   "// {}'s operation catalog (convergence plan §10.3).\n"
                                   "export module {}:{};\n\nimport std;\nimport meng.agent.control;\n\n",
                                   source, catalog.product, catalog.module, catalog.partition);
    if (!words.empty())
        head += std::format("// The catalog's prose, after its mark (mlibs.apart): what an agent asks for, not read as the program starts.\n"
                            "namespace {0}::carried {{\ninline constexpr char words_block[] = {1} R\"words({2})words\";\n"
                            "inline constexpr const char* words = words_block + {3};\n}}  // namespace {0}::carried\n\n",
                            catalog.ns, mark_literal(words.size()), words, marked(words.size()));
    return head + std::format("export namespace {} {{\n\n", catalog.ns) + out;
}

std::string emit_catalog_json(const Catalog& catalog) {
    std::string out = std::format("{{\n  \"kind\": \"omui.ops\",\n  \"version\": 2,\n  "
                                  "\"product\": {},\n  \"doc\": {},\n  \"tools\": [\n",
                                  mlibs::quote::json(catalog.product), mlibs::quote::json(catalog.doc));
    for (std::size_t index = 0; index < catalog.operations.size(); ++index) {
        const auto& operation = catalog.operations[index];
        std::string properties, required;
        for (const auto& parameter : operation.parameters) {
            std::string schema = schema_type(parameter.type, parameter.doc, parameter.values);
            // A position says the form it is written in (`x-space`): an agent reads it from the listing.
            if (!parameter.space.empty() && schema.ends_with('}'))
                schema.insert(schema.size() - 1, std::format("{}\"x-space\": {}", schema.size() > 2 ? ", " : "", mlibs::quote::json(parameter.space)));
            properties += std::format("{}{}: {}", properties.empty() ? "" : ", ",
                                      mlibs::quote::json(parameter.name), schema);
            if (!parameter.optional)
                required +=
                    std::format("{}{}", required.empty() ? "" : ", ", mlibs::quote::json(parameter.name));
        }
        // Requests of it, as they are sent.
        std::string examples;
        if (!operation.next.empty()) {
            std::string follows;
            for (const auto& [why, request] : operation.next)
                follows += std::format("{}{{\"why\": {}, \"request\": {}}}", follows.empty() ? "" : ", ", mlibs::quote::json(why), request);
            examples += std::format("\n     \"next\": [{}],", follows);
        }
        std::string shown;
        for (const auto& example : operation.examples)
            shown += std::format("{}{}", shown.empty() ? "\n     \"examples\": [" : ", ", example);
        if (!shown.empty())
            examples += shown + "],";
        if (!operation.keywords.empty()) {
            std::string words;
            for (const auto& word : operation.keywords)
                words += std::format("{}{}", words.empty() ? "" : ", ", mlibs::quote::json(word));
            examples += std::format("\n     \"keywords\": [{}],", words);
        }
        out += std::format("    {{\"name\": {}, \"description\": {}, \"effect\": {}, \"person\": "
                           "{}, \"delegated\": {}, \"cost\": {}, \"undo\": {}, "
                           "\"undoable\": {}, \"cancellable\": {}, \"result\": {},{}{}\n     \"inputSchema\": {{\"type\": \"object\", "
                           "\"properties\": {{{}}}, \"required\": [{}]}}}}{}\n",
                           mlibs::quote::json(operation.name), mlibs::quote::json(operation.summary),
                           mlibs::quote::json(operation.effect), operation.person ? "true" : "false",
                           operation.delegated ? "true" : "false", mlibs::quote::json(operation.cost), mlibs::quote::json(operation.undo),
                           operation.undoable ? "true" : "false", operation.cancellable ? "true" : "false", mlibs::quote::json(operation.result),
                           std::string(operation.terminal ? " \"terminal\": true," : "") + (operation.places ? " \"places\": true," : ""), examples, properties, required, index + 1 < catalog.operations.size() ? "," : "");
    }
    out += "  ],\n  \"tiers\": [";
    for (std::size_t index = 0; index < catalog.tiers.size(); ++index) {
        const auto& tier = catalog.tiers[index];
        std::string operations;
        for (const auto& name : tier.operations)
            operations += std::format("{}{}", operations.empty() ? "" : ", ", mlibs::quote::json(name));
        out += std::format("{}\n    {{\"name\": {}, \"view\": {}, \"reaction_ms\": {}, "
                           "\"actions_per_second\": {}, \"doc\": {}, \"operations\": [{}]}}",
                           index ? "," : "", mlibs::quote::json(tier.name), mlibs::quote::json(tier.view),
                           tier.reaction_ms, tier.actions_per_second, mlibs::quote::json(tier.doc),
                           operations);
    }
    out += catalog.tiers.empty() ? "]" : "\n  ]";
    // The tasks to begin with: each step a request as it is sent.
    if (!catalog.tasks.empty()) {
        out += ",\n  \"tasks\": [";
        for (std::size_t index = 0; index < catalog.tasks.size(); ++index) {
            const auto& task = catalog.tasks[index];
            std::string steps;
            for (const auto& step : task.steps)
                steps += std::format("{}\n      {}", steps.empty() ? "" : ",", step);
            out += std::format("{}\n    {{\"name\": {}, \"summary\": {},{} \"steps\": [{}\n    ]}}", index ? "," : "", mlibs::quote::json(task.name),
                               mlibs::quote::json(task.summary), task.doc.empty() ? std::string() : std::format(" \"doc\": {},", mlibs::quote::json(task.doc)), steps);
        }
        out += "\n  ]";
    }
    // The rules that hold: what, why, what they apply to, what holds them, a request refused and one taken.
    if (!catalog.rules.empty()) {
        out += ",\n  \"rules\": [";
        for (std::size_t index = 0; index < catalog.rules.size(); ++index) {
            const auto& rule = catalog.rules[index];
            std::string applies;
            for (const auto& name : rule.applies) applies += std::format("{}{}", applies.empty() ? "" : ", ", mlibs::quote::json(name));
            out += std::format("{}\n    {{\"name\": {}, \"summary\": {}, \"why\": {}, \"applies\": [{}], \"check\": {}{}{}}}", index ? "," : "", mlibs::quote::json(rule.name),
                               mlibs::quote::json(rule.summary), mlibs::quote::json(rule.why), applies, mlibs::quote::json(rule.check),
                               rule.bad.empty() ? std::string() : ", \"bad\": " + rule.bad, rule.good.empty() ? std::string() : ", \"good\": " + rule.good);
        }
        out += "\n  ]";
    }
    // What it names of other catalogs, by whole name.
    if (!catalog.refers.empty()) {
        out += ",\n  \"refers\": [";
        for (std::size_t index = 0; index < catalog.refers.size(); ++index) out += std::format("{}{}", index ? ", " : "", mlibs::quote::json(catalog.refers[index]));
        out += "]";
    }
    return out + "\n}\n";
}

std::string emit_catalog_markdown(const Catalog& catalog) {
    std::string out = std::format("# {} operations\n\n{}\n\nGenerated by `ops-gen` from the "
                                  "catalog; the effect is openas's.\n\n"
                                  "| Operation | Effect | Parameters | Result | Cost | Undo | "
                                  "Cancel |\n|---|---|---|---|---|---|---|\n",
                                  catalog.product, catalog.doc);
    for (const auto& operation : catalog.operations) {
        std::string parameters;
        for (const auto& parameter : operation.parameters)
            parameters +=
                std::format("{}`{}`: {}{}{}{}", parameters.empty() ? "" : ", ", parameter.name,
                            parameter.type, parameter.values.empty() ? std::string() : " (" + joined(parameter.values) + ")",
                            parameter.space.empty() ? std::string() : std::format(" in {}", parameter.space), parameter.optional ? " (optional)" : "");
        out +=
            std::format("| `{}` — {} | {}{} | {} | {} | {} | {} | {} |\n", operation.name,
                        operation.summary,
                        operation.delegated ? "at most " + operation.effect + ", as what it runs"
                                            : operation.effect,
                        operation.person ? " (a person)" : "",
                        parameters.empty() ? "—" : parameters,
                        operation.result.empty() ? "—" : operation.result, operation.cost,
                        operation.undo.empty() ? "—" : operation.undo,
                        operation.cancellable ? "yes" : "no");
    }
    if (!catalog.tasks.empty()) {
        out += "\n## Tasks to begin with\n\nEach step is a request as it is sent; `describe` gives the same to an agent.\n";
        for (const auto& task : catalog.tasks) {
            out += std::format("\n**{}** — {}\n\n{}```json\n", task.name, task.summary, task.doc.empty() ? std::string() : task.doc + "\n\n");
            for (const auto& step : task.steps)
                out += step + "\n";
            out += "```\n";
        }
    }
    if (!catalog.rules.empty()) {
        out += "\n## Rules\n\nWhat must hold of these requests, why, and what holds it; a request that breaks one is refused with the rule's name.\n";
        for (const auto& rule : catalog.rules) {
            std::string applies;
            for (const auto& name : rule.applies) applies += std::format("{}`{}`", applies.empty() ? "" : ", ", name);
            out += std::format("\n**{}** — {} {} Applies to {}; held by {}.\n", rule.name, rule.summary, rule.why, applies,
                               rule.check.starts_with("lint ") ? std::format("the lint (`{}`)", rule.check) : std::format("`{}`", rule.check));
            if (!rule.bad.empty()) out += std::format("\n```json\n{}\n```\n", rule.bad);
        }
    }
    if (!catalog.tiers.empty()) {
        out += "\n## Agent player tiers\n\n| Tier | Shown | Reaction | Actions a second | "
               "Operations |\n|---|---|---|---|---|\n";
        for (const auto& tier : catalog.tiers) {
            std::string operations;
            for (const auto& name : tier.operations)
                operations += std::format("{}`{}`", operations.empty() ? "" : ", ", name);
            out +=
                std::format("| `{}` — {} | {} | {} ms | {} | {} |\n", tier.name, tier.doc,
                            tier.view == "full" ? "everything" : "what is drawn", tier.reaction_ms,
                            tier.actions_per_second ? std::to_string(tier.actions_per_second)
                                                    : std::string("no limit"),
                            operations);
        }
    }
    return out;
}

namespace {

// The path of an operation's method: its name after the product's (`hanim.player.seek` → player, seek), each part a
// JavaScript name (`-` and other marks to `_`, a leading digit behind `_`).
std::vector<std::string> method_path(const Catalog& catalog, std::string_view name) {
    std::string_view rest = name;
    if (rest.starts_with(catalog.product) && rest.size() > catalog.product.size() && rest[catalog.product.size()] == '.')
        rest.remove_prefix(catalog.product.size() + 1);
    std::vector<std::string> parts;
    for (const auto part : std::views::split(rest, '.')) {
        std::string word;
        for (const char c : std::string_view(part.begin(), part.end()))
            word += (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$') ? c : '_';
        if (word.empty() || std::isdigit(static_cast<unsigned char>(word.front()))) word.insert(word.begin(), '_');
        parts.push_back(std::move(word));
    }
    return parts;
}

// A tree of methods: a node is a method (an operation's index) or a namespace of further nodes, in the catalog's order.
struct method_tree {
    std::vector<std::pair<std::string, method_tree>> children;
    std::optional<std::size_t> operation;
    method_tree& at(const std::string& key) {
        for (auto& [name, child] : children)
            if (name == key) return child;
        children.emplace_back(key, method_tree{});
        return children.back().second;
    }
};

method_tree tree_of(const Catalog& catalog) {
    method_tree root;
    for (std::size_t index = 0; index < catalog.operations.size(); ++index) {
        method_tree* node = &root;
        for (const auto& part : method_path(catalog, catalog.operations[index].name)) node = &node->at(part);
        node->operation = index;
    }
    return root;
}

std::string ts_type(const OpParameter& parameter) {
    if (!parameter.values.empty()) {
        std::string words;
        for (const auto& word : parameter.values) words += std::format("{}{}", words.empty() ? "" : " | ", mlibs::quote::json(word));
        return words;
    }
    if (parameter.type == "bool") return "boolean";
    if (parameter.type == "integer" || parameter.type == "number" || parameter.type == "seconds") return "number";
    if (parameter.type == "json") return "unknown";
    return "string";
}

// A comment's text, kept from closing the comment it is in.
std::string comment(std::string_view text) {
    std::string out(text);
    for (std::size_t at = out.find("*/"); at != std::string::npos; at = out.find("*/", at + 2)) out.replace(at, 2, "*\\/");
    return out;
}

void emit_js_node(const Catalog& catalog, const method_tree& node, std::string& out, int depth) {
    const std::string pad(static_cast<std::size_t>(depth) * 2, ' ');
    for (std::size_t index = 0; index < node.children.size(); ++index) {
        const auto& [name, child] = node.children[index];
        const char* comma = index + 1 < node.children.size() ? "," : "";
        if (child.operation && child.children.empty()) {
            const auto& operation = catalog.operations[*child.operation];
            out += std::format("{}/** {} */\n{}{}: (args = {{}}) => call({}, args){}\n", pad, comment(operation.summary), pad, mlibs::quote::json(name),
                               mlibs::quote::json(operation.name), comma);
        } else {
            out += std::format("{}{}: {{\n", pad, mlibs::quote::json(name));
            if (child.operation) {
                // An operation whose name is also a namespace's: the namespace's own call (`ui` beside `ui.capture`).
                const auto& operation = catalog.operations[*child.operation];
                out += std::format("{}  /** {} */\n{}  \"$\": (args = {{}}) => call({}, args){}\n", pad, comment(operation.summary), pad,
                                   mlibs::quote::json(operation.name), child.children.empty() ? "" : ",");
            }
            emit_js_node(catalog, child, out, depth + 1);
            out += std::format("{}}}{}\n", pad, comma);
        }
    }
}

std::string args_type(const Operation& operation) {
    if (operation.parameters.empty()) return "Record<string, never>";
    std::string fields;
    for (const auto& parameter : operation.parameters)
        fields += std::format("{}{}: {}; ", mlibs::quote::json(parameter.name), parameter.optional ? "?" : "", ts_type(parameter));
    return std::format("{{ {}}}", fields);
}

bool all_optional(const Operation& operation) {
    return std::ranges::all_of(operation.parameters, [](const OpParameter& parameter) { return parameter.optional; });
}

std::string doc_of(const Operation& operation, const std::string& pad) {
    std::string out = std::format("{}/**\n{} * {}\n{} *\n{} * Effect: {}{}.{}\n", pad, pad, comment(operation.summary), pad, pad, comment(operation.effect),
                                  operation.undoable ? ", undoable" : "", operation.result.empty() ? "" : std::format(" Result: {}.", comment(operation.result)));
    for (const auto& parameter : operation.parameters)
        out += std::format("{} * @param args.{} {}{}\n", pad, parameter.name, parameter.optional ? "(optional) " : "",
                           comment(parameter.doc.empty() ? parameter.type : parameter.doc));
    return out + std::format("{} */\n", pad);
}

void emit_dts_node(const Catalog& catalog, const method_tree& node, std::string& out, int depth) {
    const std::string pad(static_cast<std::size_t>(depth) * 2, ' ');
    for (const auto& [name, child] : node.children) {
        const auto method = [&](const std::string& key, const Operation& operation, const std::string& at) {
            out += doc_of(operation, at);
            out += std::format("{}{}(args{}: {}): Promise<unknown>;\n", at, key, all_optional(operation) ? "?" : "", args_type(operation));
        };
        if (child.operation && child.children.empty()) {
            method(mlibs::quote::json(name), catalog.operations[*child.operation], pad);
        } else {
            out += std::format("{}{}: {{\n", pad, mlibs::quote::json(name));
            if (child.operation) method("\"$\"", catalog.operations[*child.operation], pad + "  ");
            emit_dts_node(catalog, child, out, depth + 1);
            out += std::format("{}}};\n", pad);
        }
    }
}

std::string type_name(const Catalog& catalog) {
    std::string out;
    bool upper = true;
    for (const char c : catalog.product) {
        if (!std::isalnum(static_cast<unsigned char>(c))) { upper = true; continue; }
        out += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        upper = false;
    }
    return (out.empty() || std::isdigit(static_cast<unsigned char>(out.front())) ? "Ops" + out : out) + "Ops";
}

}  // namespace

std::string emit_catalog_js(const Catalog& catalog) {
    std::string out = std::format("// Generated by ops-gen from the operation catalog of {} (mlibs.ops). Do not edit.\n//\n"
                                  "// bind(call): a method per operation, each `call(name, args)` --- the page's transport to the program.\n\n",
                                  catalog.product);
    out += "export const operations = Object.freeze([\n";
    for (std::size_t index = 0; index < catalog.operations.size(); ++index)
        out += std::format("  {}{}\n", mlibs::quote::json(catalog.operations[index].name), index + 1 < catalog.operations.size() ? "," : "");
    out += "]);\n\nexport function bind(call) {\n  return {\n";
    emit_js_node(catalog, tree_of(catalog), out, 2);
    out += "  };\n}\n";
    return out;
}

std::string emit_catalog_dts(const Catalog& catalog) {
    const std::string name = type_name(catalog);
    std::string out = std::format("// Generated by ops-gen from the operation catalog of {} (mlibs.ops). Do not edit.\n\n", catalog.product);
    out += "export declare const operations: readonly [";
    for (std::size_t index = 0; index < catalog.operations.size(); ++index)
        out += std::format("{}{}", index ? ", " : "", mlibs::quote::json(catalog.operations[index].name));
    out += "];\n\n";
    out += std::format("/** {} */\nexport interface {} {{\n", comment(catalog.doc.empty() ? catalog.product : catalog.doc), name);
    emit_dts_node(catalog, tree_of(catalog), out, 1);
    out += "}\n\n";
    out += "/** The page's transport: sends the operation `name` with `args` to the program and resolves with its result. */\n";
    out += "export type Call = (name: string, args: Record<string, unknown>) => Promise<unknown>;\n\n";
    out += std::format("export declare function bind(call: Call): {};\n", name);
    return out;
}

}  // namespace mlibs::ops
