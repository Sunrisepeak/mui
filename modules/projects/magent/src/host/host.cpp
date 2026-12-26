module meng.agent;

import std;
import mlibs.json;
import mlibs.names;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;

namespace meng::agent {

namespace {

namespace json = mlibs::json;

// A value as JSON: as it is when it reads as JSON, else as text.
std::string value_of(std::string_view value) {
    if (const auto parsed = json::Document::parse(value, ""); parsed && !value.empty()) return std::string(value);
    return json_text(value);
}

std::optional<json::Document> parsed(std::string_view text) {
    auto document = json::Document::parse(text, "");
    if (!document) return std::nullopt;
    return std::move(*document);
}

// A request object with `op` first and the object `arguments`' members after it.
std::string request_of(std::string_view op, const json::Node& arguments) {
    std::string out = std::format("{{\"op\":{}", json_text(op));
    if (arguments.is_object())
        for (const auto& [key, value] : arguments.members())
            if (key != "op") out += std::format(",{}:{}", json_text(key), value.dump());
    return out + "}";
}

// The session's own requests as tools, and each subject's operations: its name, a line, its schema.
struct Tool {
    std::string operation, description, schema;
    bool        reads = false;
};

constexpr std::string_view session_tools[][3] = {
    {"subjects", "Who is here: each subject, what it can do, and how to begin", R"({"type":"object","properties":{}})"},
    {"describe", "What a subject is, the tasks to begin with and its operations briefly; or one task or one operation whole (its parameters, cost, undo, examples)",
     R"({"type":"object","properties":{"subject":{"type":"string"},"task":{"type":"string","description":"a task's name: how it is done"},"operation":{"type":"string","description":"an operation's whole name"},"detail":{"type":"string","enum":["full"]}}})"},
    {"find", "What answers an intent, in words, across the subjects: operations, tasks and content, each with requests to send",
     R"({"type":"object","properties":{"q":{"type":"string"},"limit":{"type":"integer"}},"required":["q"]})"},
    {"log", "What was asked here, as facts: every change, and every request that failed and why",
     R"({"type":"object","properties":{"since":{"type":"integer"},"subject":{"type":"string"},"of":{"type":"string","description":"whose record alone, as openas writes an actor"},"failed":{"type":"boolean"},"limit":{"type":"integer"}}})"},
    {"chain", "The book of facts as a hash chain: its head (signed where an authority signs it), its links from a place, or whether the book is as its chain says",
     R"({"type":"object","properties":{"verify":{"type":"boolean"},"from":{"type":"integer"},"limit":{"type":"integer"}}})"},
    {"changes", "What changed, by address, after a cursor: the same sequence for every reader, resumed from its cursor; with `duties`, a role's review duties alone",
     R"({"type":"object","properties":{"since":{"type":"integer"},"subject":{"type":"string"},"at":{"type":"string"},"limit":{"type":"integer"},"duties":{"type":"boolean"}}})"},
    {"role", "The role this participant has here (role@1): what it is for, the most it works at, the subjects it asks and those it reviews", R"({"type":"object","properties":{}})"},
    {"undo", "Take back your own last change, unless another changed the same place since", R"({"type":"object","properties":{}})"},
    {"claim", "Hold a place while you work on it (others' writes there wait), or list who holds what",
     R"({"type":"object","properties":{"subject":{"type":"string"},"at":{"type":"string"},"property":{"type":"string"},"intent":{"type":"string"},"seconds":{"type":"number"},"list":{"type":"boolean"}}})"},
    {"release", "Let go of a place you hold", R"({"type":"object","properties":{"subject":{"type":"string"},"at":{"type":"string"},"property":{"type":"string"}}})"},
    {"seats", "The seats a running subject offers (an entity, a player's slot), what each shows and who sits in it",
     R"({"type":"object","properties":{"subject":{"type":"string"}},"required":["subject"]})"},
    {"sit", "Sit in a seat of a running subject and play from it, held to its tier, renewed by sitting again",
     R"({"type":"object","properties":{"subject":{"type":"string"},"at":{"type":"string"},"intent":{"type":"string"},"seconds":{"type":"number"}},"required":["subject","at"]})"},
    {"leave", "Stand up from a seat you sit in", R"({"type":"object","properties":{"subject":{"type":"string"},"at":{"type":"string"}},"required":["subject","at"]})"},
    {"begin", "Begin a transaction: your changes apply as they come and are committed as one edit (or discarded, leaving nothing)", R"({"type":"object","properties":{}})"},
    {"commit", "Commit your transaction: one edit in the history", R"({"type":"object","properties":{}})"},
    {"discard", "Drop your transaction: its changes taken back", R"({"type":"object","properties":{}})"},
    {"approvals", "Requests waiting for a person's answer: yours, or all for a person", R"({"type":"object","properties":{"approval":{"type":"integer"},"waiting":{"type":"boolean"}}})"},
    {"review", "A person marks what agents changed as looked at: a batch, or everything under an address",
     R"({"type":"object","properties":{"batch":{"type":"integer"},"subject":{"type":"string"},"at":{"type":"string"}}})"},
    {"annotate", "A remark on a place (a subject, a node's address, a property), or a reply to a thread (`id`): content others read, not an instruction",
     R"({"type":"object","properties":{"subject":{"type":"string"},"at":{"type":"string"},"property":{"type":"string"},"id":{"type":"integer"},"text":{"type":"string"}},"required":["text"]})"},
    {"annotations", "The threads of remarks on places, each with who wrote what: of a subject, under an address, the open ones alone",
     R"({"type":"object","properties":{"subject":{"type":"string"},"at":{"type":"string"},"open":{"type":"boolean"}}})"},
    {"resolve", "A person's review closes a thread of remarks (or, `open`, opens it again)",
     R"({"type":"object","properties":{"id":{"type":"integer"},"open":{"type":"boolean"}},"required":["id"]})"},
    {"approve", "A person's answer to an approval: yes or no, once, for the session or always",
     R"({"type":"object","properties":{"approval":{"type":"integer"},"answer":{"type":"string","enum":["yes","no"]},"scope":{"type":"string","enum":["once","session","always"]}}})"},
};

// The first data record's `data` of an answer.
std::optional<json::Document> data_of(const Answered& answered) {
    for (const std::string& record : answered.records)
        if (auto document = parsed(record); document && document->root()["kind"].text() == "data") return parsed(document->root()["data"].dump());
    return std::nullopt;
}

std::vector<Tool> tools_of(Session& session) {
    std::vector<Tool> tools;
    for (const auto& own : session_tools) tools.push_back({std::string(own[0]), std::string(own[1]), std::string(own[2]), true});
    const auto here = data_of(answer_to(session, R"({"op":"subjects"})"));
    if (!here) return tools;
    for (const json::Node& subject : here->root()["subjects"].items()) {
        const auto name = subject["name"].text();
        if (!name) continue;
        const auto brief = data_of(answer_to(session, std::format(R"({{"op":"describe","subject":{}}})", json_text(*name))));
        const auto full = data_of(answer_to(session, std::format(R"({{"op":"describe","subject":{},"detail":"full"}})", json_text(*name))));
        if (!brief) continue;
        for (const json::Node& operation : brief->root()["operations"].items()) {
            Tool tool{operation["name"].text().value_or(""), operation["summary"].text().value_or(""), R"({"type":"object"})", operation["effect"].text() == "read"};
            if (tool.operation.empty() || operation["terminal"].boolean().value_or(false)) continue;  // a person's command line's
            if (full)
                for (const json::Node& listed : full->root()["tools"].items()) {
                    if (listed["name"].text() != tool.operation) continue;
                    if (listed["inputSchema"].is_object()) tool.schema = listed["inputSchema"].dump();
                    if (auto summary = listed["description"].text()) tool.description = std::move(*summary);  // whole: a client lists its tools once
                }
            tools.push_back(std::move(tool));
        }
    }
    return tools;
}

std::string rpc_result(const json::Node& id, std::string_view result) { return std::format(R"({{"jsonrpc":"2.0","id":{},"result":{}}})", id.dump(), result); }
std::string rpc_error(const json::Node& id, int code, std::string_view message) {
    return std::format(R"({{"jsonrpc":"2.0","id":{},"error":{{"code":{},"message":{}}}}})", id ? id.dump() : "null", code, json_text(message));
}

}  // namespace

std::expected<std::string, std::string> request_from(std::span<const std::string_view> arguments) {
    if (arguments.empty()) return std::unexpected("say what to ask: an operation's name and its --arguments, or `subjects` to see who is here");
    const std::string_view op = arguments.front();
    if (op == "--help" || op == "-h") return std::string(R"({"op":"help"})");
    if (op == "--request") {
        if (arguments.size() != 2) return std::unexpected("--request takes one request, whole: '{\"op\":\"subjects\"}'");
        const auto document = parsed(arguments[1]);
        if (!document || !document->root().is_object() || !document->root()["op"].is_string()) return std::unexpected("--request takes a JSON object with its `op`");
        return std::string(arguments[1]);
    }
    if (op.starts_with("-")) return std::unexpected(std::format("`{}` comes after what is asked: an operation's name first", op));
    std::string out = std::format("{{\"op\":{}", json_text(op));
    std::size_t at = 1;
    // The session's own, with what they take unnamed: `describe world.act`, `find set something on fire`.
    // The request's own word before it is taken too (`describe operation world.act`): it is what the answers print.
    if (op == "describe" && at < arguments.size() && !arguments[at].starts_with("--")) {
        const bool worded = (arguments[at] == "operation" || arguments[at] == "subject") && at + 1 < arguments.size() && !arguments[at + 1].starts_with("--");
        std::string_view what = arguments[worded ? at + 1 : at];
        std::string_view as = worded ? arguments[at] : what.contains('.') ? std::string_view("operation") : std::string_view("subject");
        // And as one word: `describe operation=world.act`.
        for (const std::string_view stated : {std::string_view("operation="), std::string_view("subject=")})
            if (!worded && what.starts_with(stated)) as = stated.substr(0, stated.size() - 1), what.remove_prefix(stated.size());
        out += std::format(",{}:{}", json_text(as), json_text(what));
        at += worded ? 2 : 1;
    } else if (op == "find" && at < arguments.size() && !arguments[at].starts_with("--")) {
        std::string words;
        for (; at < arguments.size() && !arguments[at].starts_with("--"); ++at) words += (words.empty() ? "" : " ") + std::string(arguments[at]);
        out += std::format(",\"q\":{}", json_text(words));
    }
    // Each name once, in the order first given; a name given again gathers its values into an array.
    std::vector<std::pair<std::string, std::vector<std::string>>> named;
    for (; at < arguments.size(); ++at) {
        const std::string_view argument = arguments[at];
        // After a bare `--`, the words are passed on as they are: `rest`, a list (a program's own switches, which cases).
        if (argument == "--") {
            std::string rest = "[";
            for (++at; at < arguments.size(); ++at) rest += (rest.size() > 1 ? "," : "") + json_text(arguments[at]);
            named.push_back({"rest", {rest + "]"}});
            break;
        }
        if (!argument.starts_with("--")) return std::unexpected(std::format("`{}`: each argument is --name value", argument));
        std::string_view name = argument.substr(2);
        std::string value;
        if (const auto equals = name.find('='); equals != std::string_view::npos) {
            value = value_of(name.substr(equals + 1));
            name = name.substr(0, equals);
        } else if (at + 1 < arguments.size() && !arguments[at + 1].starts_with("--")) {
            value = value_of(arguments[++at]);
        } else {
            value = "true";
        }
        const auto found = std::ranges::find(named, name, &std::pair<std::string, std::vector<std::string>>::first);
        if (found != named.end()) found->second.push_back(std::move(value));
        else named.push_back({std::string(name), {std::move(value)}});
    }
    for (const auto& [name, values] : named) {
        std::string value = values.front();
        if (values.size() > 1) {
            value = "[";
            for (std::size_t index = 0; index < values.size(); ++index) value += (index ? "," : "") + values[index];
            value += "]";
        }
        out += std::format(",{}:{}", json_text(name), value);
    }
    return out + "}";
}

Answered answer_to(Session& session, std::string_view request, std::chrono::milliseconds wait) {
    auto answered = std::make_shared<Answered>();
    session.request(request, [answered](std::string_view line) {
        answered->records.emplace_back(line);
        if (const auto document = parsed(line); document && document->root()["kind"].text() == "result") {
            answered->exit_code = static_cast<int>(document->root()["exitCode"].integer().value_or(1));
            answered->finished = true;
        }
    });
    const auto until = std::chrono::steady_clock::now() + wait;
    while (!answered->finished && std::chrono::steady_clock::now() < until) {
        session.poll();
        if (!answered->finished) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return std::move(*answered);
}

namespace {

// What any request may carry beside its operation's parameters (openas §6): who asks and why, a person's answer and
// what it answers, the review mark a change is made for. Each takes a value.
constexpr std::array<std::string_view, 6> request_words{"actor", "answer", "approval", "because", "intent", "mark"};

using Parameters = std::vector<std::pair<std::string, bool>>;  // name, a switch

// Why an option is none of an operation's: its name read as another, its value would become a parameter's.
std::string no_option(std::string_view operation, std::string_view name, const Parameters& parameters) {
    std::string takes, meant;
    std::size_t least = 3;
    for (const auto& [each, is_switch] : parameters) {
        takes += std::format("{}--{}", takes.empty() ? "" : ", ", each);
        const std::size_t apart = each.starts_with(name) ? 0 : mlibs::names::distance(each, name);
        if (apart < least) least = apart, meant = std::format(" (--{}?)", each);
    }
    // (A habit from other command lines: said what the answer is, so that nobody looks for another switch.)
    if (name == "json") return std::format("`{}` takes no --json: its answer is JSON already, a record a line", operation);
    return std::format("`{}` takes no --{}{}: it takes {}", operation, name, meant, takes.empty() ? std::string("none") : takes);
}

}  // namespace

// An operation's words as its catalog has them, the session describing it: a word without a name is its next
// parameter not named otherwise, in the catalog's order, the ones it needs first (`document.check rise.json` is
// --file rise.json; more words than parameters go to the last: `effect.check a.json b.json`); `--name` is a switch
// when the parameter is one (bool), else takes the next word as its value; `name=value` names a parameter as
// `--name value` does. An option the operation does not take is no request: why. An operation the session does not
// know keeps only its name, so that its answer is the session's: not found, and the nearest names.
std::expected<std::vector<std::string>, std::string> named_in_order(Session& session, std::span<const std::string_view> arguments) {
    std::vector<std::string> out(arguments.begin(), arguments.end());
    const std::string_view op = arguments.front();
    constexpr std::array own{"subjects", "help", "describe", "find", "log", "chain", "--request", "--help", "-h"};
    if (arguments.size() == 1 || std::ranges::contains(own, op)) return out;
    const auto described = data_of(answer_to(session, std::format(R"({{"op":"describe","operation":{}}})", json_text(op))));
    if (!described || !described->root()["parameters"].is_array()) return std::vector{std::string(op)};
    Parameters parameters;
    for (const bool optional : {false, true})
        for (const json::Node& parameter : described->root()["parameters"].items())
            if (parameter["optional"].boolean().value_or(false) == optional)
                parameters.emplace_back(parameter["name"].text().value_or(""), parameter["type"].text() == "bool");
    const auto parameter = [&](std::string_view name) { return std::ranges::find(parameters, name, &std::pair<std::string, bool>::first); };
    std::vector<std::string> named{std::string(op)}, words, given, rest;
    for (std::size_t at = 1; at < arguments.size(); ++at) {
        const std::string_view argument = arguments[at];
        if (argument == "--") {  // the rest as it is, last
            rest.assign(arguments.begin() + static_cast<std::ptrdiff_t>(at), arguments.end());
            break;
        }
        if (!argument.starts_with("--")) {
            // `name=value` with the name one of the operation's parameters is that parameter (what an agent types
            // after reading the parameters by name): read as the next unnamed word, a site's path would begin
            // with "site=" and the answer would be of a place that is not there.
            const std::size_t is = argument.find('=');
            if (is != std::string_view::npos && is > 0 && parameter(argument.substr(0, is)) != parameters.end()) {
                given.emplace_back(argument.substr(0, is));
                named.push_back("--" + std::string(argument));
                continue;
            }
            words.emplace_back(argument);
            continue;
        }
        const std::size_t equals = argument.find('=');
        std::string name(argument.substr(2, equals == std::string_view::npos ? std::string_view::npos : equals - 2));
        // As a person types it: `--dry-run` is the catalog's `dry_run`.
        if (parameter(name) == parameters.end()) {
            std::string underscored = name;
            std::ranges::replace(underscored, '-', '_');
            if (parameter(underscored) != parameters.end()) name = std::move(underscored);
        }
        const auto found = parameter(name);
        if (found == parameters.end() && !std::ranges::contains(request_words, name)) return std::unexpected(no_option(op, name, parameters));
        given.push_back(name);
        named.push_back("--" + name + (equals == std::string_view::npos ? std::string() : std::string(argument.substr(equals))));
        if (equals != std::string_view::npos) continue;
        // A switch is true alone, or the true or false written after it (`--bounds false`).
        const bool truth_follows = at + 1 < arguments.size() && (arguments[at + 1] == "true" || arguments[at + 1] == "false");
        const bool takes_value = found == parameters.end() || !found->second || truth_follows;
        if (takes_value && at + 1 < arguments.size() && !arguments[at + 1].starts_with("--")) named.emplace_back(arguments[++at]);
        else named.back() += "=true";
    }
    std::vector<std::string> open;  // the parameters the words fill, in order
    for (const auto& [name, is_switch] : parameters)
        if (!is_switch && !std::ranges::contains(given, name)) open.push_back(name);
    if (!words.empty() && open.empty()) open.push_back(parameters.empty() ? std::string("rest") : parameters.back().first);
    for (std::size_t index = 0; index < words.size(); ++index) named.insert(named.end(), {"--" + open[std::min(index, open.size() - 1)], words[index]});
    named.insert(named.end(), rest.begin(), rest.end());
    return named;
}

namespace {

namespace cmd = mcpplibs::cmdline;
constexpr std::array own_words{"subjects", "help", "describe", "find", "log", "chain"};

// What the command tree is made of, read from the session as an agent reads it (`subjects`, then `describe`).
struct Known {
    std::string about;
    // A parameter as the tree declares it: a switch for a `bool`, else an option that takes a value.
    struct Parameter {
        std::string              name, doc;
        bool                     flag = false;
        std::vector<std::string> values;  // a closed set's words
    };
    struct Operation {
        std::string name, summary;
        bool        terminal = false;
        std::string through;  // a carried subject's: the command that reaches it ("mstudio agent <operation> <app>")
        std::vector<Parameter> parameters;  // read only when the tree is checked
    };
    std::vector<Operation> operations;
    struct Brief {
        json::Document brief;  // a subject's brief: its tasks
        std::string    subject, through;
    };
    std::vector<Brief> briefs;
};
Known known_of(Session& session, bool with_parameters = false) {
    Known known;
    const auto here = data_of(answer_to(session, R"({"op":"subjects"})"));
    if (!here) return known;
    // The subjects held, then those carried (reached through a command).
    for (const std::string_view kind : {"subjects", "carried"})
        for (const json::Node& subject : here->root()[kind].items()) {
            const auto name = subject["name"].text();
            if (!name) continue;
            auto brief = data_of(answer_to(session, std::format(R"({{"op":"describe","subject":{}}})", json_text(*name))));
            if (!brief) continue;
            const std::string through = subject["through"].text().value_or("");
            if (known.about.empty() && through.empty()) known.about = brief->root()["about"].text().value_or("");
            for (const json::Node& operation : brief->root()["operations"].items()) {
                Known::Operation held{operation["name"].text().value_or(""), operation["summary"].text().value_or(""), operation["terminal"].boolean().value_or(false), through, {}};
                if (with_parameters && through.empty())
                    if (const auto whole = data_of(answer_to(session, std::format(R"({{"op":"describe","operation":{}}})", json_text(held.name)))))
                        for (const json::Node& parameter : whole->root()["parameters"].items()) {
                            Known::Parameter declared{parameter["name"].text().value_or(""), parameter["doc"].text().value_or(""), parameter["type"].text() == "bool", {}};
                            for (const json::Node& word : parameter["values"].items()) declared.values.push_back(word.text().value_or(""));
                            held.parameters.push_back(std::move(declared));
                        }
                known.operations.push_back(std::move(held));
            }
            known.briefs.push_back({std::move(*brief), std::string(*name), through});
        }
    return known;
}

// An operation's name as the program's command line writes it: a product's own without the product.
std::string short_of(std::string_view name, const CommandLine& how) {
    if (!how.product.empty() && name.starts_with(how.product + ".")) return std::string(name.substr(how.product.size() + 1));
    return std::string(name);
}
std::string program_of(const CommandLine& how) { return !how.program.empty() ? how.program : how.product.empty() ? std::string("tool") : how.product; }

// A carried subject's command with the operation in it: "mstudio agent <operation> <app>" for ui.capture.
std::string through_of(std::string_view pattern, std::string_view operation) {
    std::string out(pattern);
    if (const auto at = out.find("<operation>"); at != std::string::npos) out.replace(at, 11, operation);
    return out;
}

// A request as the words that send it: `oweb site build --site docs --out dist`; a carried subject's, through the
// command that reaches it (`through`: `mstudio agent ui.capture <app> --format png`).
std::string command_text(std::string_view request, const CommandLine& how, std::string_view through = {}) {
    const auto document = parsed(request);
    if (!document || !document->root().is_object()) return std::format("{} --request '{}'", program_of(how), request);
    std::string out = program_of(how);
    const std::string op = short_of(document->root()["op"].text().value_or(""), how);
    // The session's own words (`describe`) are this program's, whatever a carried subject's step names.
    if (const std::string whole_name = document->root()["op"].text().value_or(""); !through.empty() && !std::ranges::contains(own_words, whole_name)) out = through_of(through, whole_name);
    else
        for (const auto part : std::views::split(std::string_view(op), '.')) out += " " + std::string(std::string_view(part));
    for (const auto& [key, value] : document->root().members()) {
        if (key == "op") continue;
        std::string word = value.is_string() ? value.text().value_or("") : value.dump();
        if (word.empty() || word.find_first_of(" \"'$`\\[]{}*?;&|<>()") != std::string::npos) word = std::format("'{}'", word);
        out += value.boolean() == true ? std::format(" --{}", key) : std::format(" --{} {}", key, word);
    }
    return out;
}

// The tree: the session's own words, each operation at its dotted name's path, the mounts; its help is cmdline's.
// What a command takes: an operation its parameters by name and, in order, as words; a mount every word after it.
struct Branch {
    std::string name, summary;
    std::vector<Branch> under;
    std::vector<Known::Parameter> options;
    enum class Words { none, in_order, passed_on } words = Words::none;
    bool hidden = false;  // runs, and is not in the help's list
};
// The session's words a reader begins with: the first of `session_tools` (subjects, describe, find, log).
constexpr std::size_t begun_with = 4;
cmd::App app_of(Branch branch) {
    cmd::App app(branch.name);
    if (!branch.summary.empty()) (void)app.description(branch.summary);
    else {
        std::string names;
        for (const Branch& each : branch.under) names += (names.empty() ? "" : ", ") + each.name;
        (void)app.description(names);
    }
    for (Known::Parameter& parameter : branch.options) {
        cmd::Option option(parameter.name);
        (void)option.takes_value(!parameter.flag).help(parameter.doc);
        if (!parameter.values.empty()) (void)option.values(std::move(parameter.values));
        (void)app.option(std::move(option));
    }
    if (branch.words == Branch::Words::in_order) (void)app.arg(cmd::Arg("words").help("its parameters in order").repeatable());
    if (branch.words == Branch::Words::passed_on) (void)app.arg(cmd::Arg("words").help("passed on as they are").trailing().repeatable());
    for (Branch& each : branch.under) (void)app.subcommand(app_of(std::move(each)));
    if (branch.hidden) (void)app.hidden();
    return app;
}
cmd::App tree_of(const Known& known, const CommandLine& how) {
    // What the program does first, then its own commands, then the session's words.
    Branch root{program_of(how), how.about.empty() ? known.about : how.about, {}};
    for (const Known::Operation& operation : known.operations) {
        if (!operation.through.empty()) continue;  // a carried subject's: under the command that reaches it
        const std::string path = short_of(operation.name, how);
        Branch* at = &root;
        for (const auto part : std::views::split(std::string_view(path), '.')) {
            const std::string word(std::string_view(part.begin(), part.end()));
            auto next = std::ranges::find(at->under, word, &Branch::name);
            if (next == at->under.end()) {
                at->under.push_back({word, {}, {}});
                next = at->under.end() - 1;
            }
            at = &*next;
        }
        at->summary = operation.terminal ? operation.summary + " (holds the terminal: a person's command line runs it)" : operation.summary;
        for (const Known::Parameter& parameter : operation.parameters)
            if (!std::ranges::contains(request_words, parameter.name)) at->options.push_back(parameter);
        at->words = Branch::Words::in_order;
    }
    for (const Mount& mount : how.mounts) root.under.push_back({mount.name, mount.summary, {}, {}, Branch::Words::passed_on});
    // The session's own words, their parameters their MCP tools' (session_tools).
    std::string rarer;
    std::size_t index = 0;
    for (const auto& own : session_tools) {
        Branch word{std::string(own[0]), std::string(own[1]), {}, {}, Branch::Words::in_order};
        if (const auto schema = parsed(own[2]))
            for (const auto& [name, property] : schema->root()["properties"].members())
                word.options.push_back({name, property["description"].text().value_or(""), property["type"].text() == "boolean", {}});
        // Those a reader begins with are in the help; the rest are named under it.
        if (index++ >= begun_with) {
            word.hidden = true;
            rarer += std::format("{}{}", rarer.empty() ? "" : ", ", own[0]);
        }
        root.under.push_back(std::move(word));
    }
    cmd::App app = app_of(std::move(root));
    // What any request may carry beside its operation's parameters, at every command.
    for (const std::string_view carried : request_words) (void)app.option(cmd::Option(carried).takes_value().global());
    if (!how.version.empty()) (void)app.version(how.version);
    (void)app.help_epilogue(std::format("`{0} <command> --help` describes one whole, as records; `{0} find WORDS` finds one by intent; a command's "
                                  "words are its parameters in order, or --name value. Records out, a line each; exit 0 done, 1 failed, 2 no request.\n"
                                  "Also, of the session: {1}.",
                                  program_of(how), rarer));
    cmd::agent_skills::install(app, {.find = [](std::string_view) -> std::optional<std::string_view> { return std::nullopt; }});
    return app;
}

// An agent's sheet of a command (`--agent-skill-doc`), from the catalogs: at the root what the program is, how to
// begin, its tasks with their command lines and its commands; at an operation its parameters, examples, what
// follows; at a group of operations its commands. The root's is an index: the first task is whole, each subject's first
// has its lines, the other tasks are a line each and the commands their names, and it says where the rest is.
std::optional<std::string> sheet_of(Session& session, const Known& known, std::string_view path, const CommandLine& how) {
    const std::string program = program_of(how);
    if (path.empty()) {
        std::string out = std::format("# {}\n\n{}\n\nBegin with `{} subjects`, `{} describe <subject or operation>`, `{} find <words>`. Records out, a line each; "
                                      "an error carries `next`, requests to send as they are.\n",
                                      program, how.about.empty() ? known.about : how.about, program, program, program);
        bool whole_told = false;
        for (const auto& [brief, subject, through] : known.briefs) {
            if (!brief.root()["tasks"].is_array() || brief.root()["tasks"].size() == 0) continue;
            out += through.empty() ? std::format("\n## Tasks of `{}` (`{} describe --task <name>`: one told whole)\n", subject, program)
                                   : std::format("\n## Tasks of `{}`, through `{}`\n", subject, through);
            bool first = true;
            for (const json::Node& task : brief.root()["tasks"].items()) {
                const std::string name = task["name"].text().value_or(""), summary = task["summary"].text().value_or("");
                if (!std::exchange(first, false)) {
                    out += std::format("- `{}` — {}\n", name, summary);
                    continue;
                }
                out += std::format("\n**{}** — {}\n", name, summary);
                if (const auto doc = task["doc"].text(); doc && !std::exchange(whole_told, true)) out += std::format("\n{}\n", *doc);
                out += "\n```\n";
                for (const json::Node& step : task["steps"].items()) out += command_text(step.dump(), how, through) + "\n";
                out += "```\n\n";
            }
        }
        // The commands: a few are told, each with what it does; many are named, by the word they begin with.
        out += std::format("\n## Commands (`{} <command> --help`: one whole)\n\n", program);
        std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> groups;
        std::size_t commands = 0;
        for (const Known::Operation& operation : known.operations) {
            if (!operation.through.empty()) continue;
            ++commands;
            std::string words = short_of(operation.name, how);
            std::ranges::replace(words, '.', ' ');
            const auto space = words.find(' ');
            const std::string group = space == std::string::npos ? std::string() : words.substr(0, space);
            auto held = std::ranges::find(groups, group, [](const auto& each) { return each.first; });
            if (held == groups.end()) held = groups.insert(groups.end(), {group, {}});
            held->second.emplace_back(space == std::string::npos ? words : words.substr(space + 1), operation.summary);
        }
        for (const auto& [group, listed] : groups) {
            const std::string begun = group.empty() ? program : std::format("{} {}", program, group);
            if (commands <= 12) {
                for (const auto& [word, summary] : listed) out += std::format("- `{} {}` — {}\n", begun, word, summary);
                continue;
            }
            std::string names;
            for (const auto& [word, summary] : listed) names += std::format("{}{}", names.empty() ? "" : ", ", word);
            out += std::format("- `{} …` — {}\n", begun, names);
        }
        for (const Mount& mount : how.mounts) out += std::format("- `{} {}` — {}\n", program, mount.name, mount.summary);
        // A carried subject's operations: their names, each sent through its command.
        for (const auto& [brief, subject, through] : known.briefs) {
            if (through.empty()) continue;
            std::string names;
            for (const json::Node& operation : brief.root()["operations"].items()) names += std::format("{}{}", names.empty() ? "" : ", ", operation["name"].text().value_or(""));
            out += std::format("- `{}` — {}\n", through, names);
        }
        return out;
    }
    const auto operation = std::ranges::find_if(known.operations, [&](const Known::Operation& each) { return short_of(each.name, how) == path; });
    if (operation == known.operations.end()) {
        // A group: the operations under it.
        std::string out;
        for (const Known::Operation& each : known.operations)
            if (const std::string name = short_of(each.name, how); each.through.empty() && name.starts_with(std::string(path) + ".")) {
                std::string words = name;
                std::ranges::replace(words, '.', ' ');
                out += std::format("- `{} {}` — {}\n", program, words, each.summary);
            }
        if (out.empty()) return std::nullopt;
        std::string words(path);
        std::ranges::replace(words, '.', ' ');
        return std::format("# {} {}\n\n{}\nEach one's sheet: `{} <command> --agent-skill-doc`.\n", program, words, out, program);
    }
    const auto whole = data_of(answer_to(session, std::format(R"({{"op":"describe","operation":{}}})", json_text(operation->name))));
    if (!whole) return std::nullopt;
    const json::Node entry = whole->root();
    std::string words(path);
    std::ranges::replace(words, '.', ' ');
    const std::string_view through = operation->through;
    std::string out = std::format("# {}\n\n{}\n", through.empty() ? std::format("{} {}", program, words) : through_of(through, operation->name), entry["summary"].text().value_or(""));
    if (entry["parameters"].size() > 0) {
        out += "\n## Parameters (in order, or --name value)\n\n";
        for (const bool optional : {false, true})
            for (const json::Node& parameter : entry["parameters"].items()) {
                if (parameter["optional"].boolean().value_or(false) != optional) continue;
                std::string kind = parameter["type"].text().value_or("");
                if (parameter["values"].is_array()) {
                    kind += ": one of";
                    for (const json::Node& value : parameter["values"].items()) kind += " " + value.text().value_or("");
                }
                const std::string doc = parameter["doc"].text().value_or("");
                out += std::format("- `--{}` ({}{}){}{}\n", parameter["name"].text().value_or(""), kind, optional ? ", optional" : "", doc.empty() ? "" : " — ", doc);
            }
    }
    if (entry["examples"].size() > 0) {
        out += "\n## Examples\n\n```\n";
        for (const json::Node& example : entry["examples"].items()) out += command_text(example.dump(), how, through) + "\n";
        out += "```\n";
    }
    if (entry["next"].size() > 0) {
        out += "\n## Next\n\n";
        for (const json::Node& way : entry["next"].items())
            out += std::format("- {}: `{}`\n", way["why"].text().value_or(""), command_text(way["request"].dump(), how, through));
    }
    out += std::format("\nEffect {}; cost {}{}.\n", entry["effect"].text().value_or(""), entry["cost"].text().value_or(""),
                       entry["undo"].text().value_or("").empty() ? std::string() : std::format("; undone by {}", entry["undo"].text().value_or("")));
    return out;
}

// The tree and the sheets checked against each other by cmdline's own check (`agent_skills::check`): every
// top-level command has a sheet (a mount's and the session's own words are theirs), every sheet names a command,
// and every command line in a sheet's fenced lines parses by the tree. One line a disagreement.
std::vector<std::string> checked(Session& session, const CommandLine& how) {
    const Known known = known_of(session, true);
    const cmd::App app = tree_of(known, how);
    std::vector<std::pair<std::string, std::string>> sheets;
    sheets.emplace_back("root", sheet_of(session, known, "", how).value_or(""));
    std::vector<std::string> paths;
    for (const Known::Operation& operation : known.operations) {
        if (!operation.through.empty()) continue;
        const std::string path = short_of(operation.name, how);
        for (std::size_t dot = path.find('.'); dot != std::string::npos; dot = path.find('.', dot + 1))
            if (!std::ranges::contains(paths, path.substr(0, dot))) paths.push_back(path.substr(0, dot));
        if (!std::ranges::contains(paths, path)) paths.push_back(path);
    }
    for (const std::string& path : paths)
        if (auto text = sheet_of(session, known, path, how)) sheets.emplace_back(path, std::move(*text));
    // cmdline's check reads a table as a build renders it: rows of key, data and size, a fixed number.
    struct Row {
        const char* key = "";
        const char* data = "";
        std::size_t size = 0;
    };
    struct Rows {
        Row row[1024];
    };
    if (sheets.size() > std::size(Rows{}.row)) return {std::format("{} sheets, more than the check's table holds", sheets.size())};
    const auto rows = std::make_unique<Rows>();
    for (std::size_t index = 0; index < sheets.size(); ++index) rows->row[index] = {sheets[index].first.c_str(), sheets[index].second.data(), sheets[index].second.size()};
    cmd::agent_skills::check_options options;
    for (const Mount& mount : how.mounts) options.exempt.push_back(mount.name);
    for (const auto& own : session_tools) options.exempt.emplace_back(own[0]);
    return cmd::agent_skills::check(app, rows->row, std::move(options));
}

// The operation the first words name, as its whole name: `site build` and `site.build` are site.build; a product's
// own may leave the product out (`tools install` is omui.tools.install); of two, the program's own before a carried
// subject's (`design film` is mstudio.design.film, not the designer's design.film). How many words it took, or none.
std::optional<std::pair<std::string, std::size_t>> operation_named(const Known& known, std::span<const std::string_view> words, const CommandLine& how) {
    std::string path;
    std::optional<std::pair<std::string, std::size_t>> found;
    for (std::size_t taken = 0; taken < words.size() && !words[taken].starts_with("-"); ++taken) {
        path += (taken ? "." : "") + std::string(words[taken]);
        const Known::Operation* named = nullptr;
        for (const Known::Operation& operation : known.operations)
            if ((operation.name == path || short_of(operation.name, how) == path) && (!named || (!named->through.empty() && operation.through.empty()))) named = &operation;
        if (named) found = std::pair{named->name, taken + 1};
    }
    return found;
}

// Words that name a group of operations (`tools`, `site`): its path, else empty.
std::string group_named(const Known& known, std::span<const std::string_view> words, const CommandLine& how) {
    std::string path;
    for (const std::string_view word : words) {
        if (word.starts_with("-")) break;
        path += (path.empty() ? "" : ".") + std::string(word);
    }
    if (path.empty()) return {};
    return std::ranges::any_of(known.operations, [&](const Known::Operation& each) { return each.through.empty() && short_of(each.name, how).starts_with(path + "."); }) ? path
                                                                                                                                                                    : std::string();
}

}  // namespace

int command_line(Session& session, std::span<const std::string_view> arguments, std::ostream& out, std::ostream& errors, const CommandLine& how) {
    std::vector<std::string_view> given(arguments.begin(), arguments.end());
    // A request typed whole without its switch (`'{"op":"subjects"}'`) is that request.
    if (given.size() == 1 && given.front().starts_with('{')) given.insert(given.begin(), std::string_view("--request"));
    // The program's own commands beside its catalogs.
    if (!given.empty())
        for (const Mount& mount : how.mounts)
            if (given.front() == mount.name) return mount.run(std::span(given).subspan(1), out, errors);
    // The tree and its sheets checked against each other: the problems, a line each; exit 1 when there are any.
    if (given.size() == 1 && given.front() == "--agent-skill-check") {
        const std::vector<std::string> problems = checked(session, how);
        for (const std::string& problem : problems) std::println(out, "{}", problem);
        return problems.empty() ? 0 : 1;
    }
    const auto before_rest = std::ranges::find(given, std::string_view("--"));
    const bool sheet = std::ranges::find(given.begin(), before_rest, std::string_view("--agent-skill-doc")) != before_rest;
    if (sheet) given.erase(std::ranges::find(given, std::string_view("--agent-skill-doc")));
    // The tree's own answers: its help, its version, an agent's sheet.
    if (!given.empty() && (given.front() == "--version" || given.front() == "-V") && !how.version.empty()) {
        std::println(out, "{} {}", program_of(how), how.version);
        return 0;
    }
    // Nothing asked, or the help alone: the tree's help.
    const bool asks_help = !sheet && (given.empty() || (given.size() == 1 && (given.front() == "--help" || given.front() == "-h" || given.front() == "help")));
    if (asks_help || sheet) {
        const Known known = known_of(session);
        if (asks_help) {
            std::print(out, "{}", tree_of(known, how).help_text(program_of(how)));
            return 0;
        }
        std::string path;
        if (const auto named = operation_named(known, given, how)) path = short_of(named->first, how);
        else path = group_named(known, given, how);
        if (!given.empty() && path.empty() && !given.front().starts_with("-")) {
            std::println(errors, "{}: no command `{}` here; `{} --agent-skill-doc` lists them", program_of(how), given.front(), program_of(how));
            return 2;
        }
        const auto text = sheet_of(session, known, path, how);
        if (!text) return 2;
        std::print(out, "{}", *text);
        return 0;
    }
    // An operation named by its parts as words (`site build`, `tools install`), or a group's help (`site`; of a group that is
    // an operation too, `tools`, only where it is asked for).
    std::string joined;
    if (!given.empty() && !given.front().starts_with("-") && !given.front().contains('.') && !std::ranges::contains(own_words, given.front())) {
        const Known known = known_of(session);
        if (const auto named = given.size() > 1 ? operation_named(known, given, how) : std::nullopt; named && named->second > 1) {
            joined = named->first;
            given.erase(given.begin() + 1, given.begin() + static_cast<std::ptrdiff_t>(named->second));
            given.front() = joined;
        } else if (const bool asked = given.back() == "--help" || given.back() == "-h"; !asked && operation_named(known, given, how)) {
            // It is run, below.
        } else if (const std::string group = group_named(known, given, how);
                   !group.empty() && std::ranges::count(group, '.') + 1 == static_cast<std::ptrdiff_t>(given.size() - asked)) {
            if (const auto help = tree_of(known, how).help_text_at(group)) {
                std::print(out, "{}", *help);
                return 0;
            }
        }
    }
    // A name without a dot is the product's own, when the program has one.
    std::string prefixed;
    if (!how.product.empty() && !given.empty() && !given.front().starts_with("-") && !given.front().contains('.') && !std::ranges::contains(own_words, given.front())) {
        prefixed = how.product + "." + std::string(given.front());
        given.front() = prefixed;
    }
    // An operation's --help: the operation described whole (its parameters, cost, undo, examples); the session's
    // own words' (`describe --help`): how to ask here.
    const bool own_word = !given.empty() && std::ranges::contains(own_words, given.front());
    if (given.size() > 1 && !given.front().starts_with("-") && std::ranges::any_of(given | std::views::drop(1), [](std::string_view word) { return word == "--help" || word == "-h"; })) {
        const Answered described = answer_to(session, own_word ? std::string(R"({"op":"help"})") : std::format(R"({{"op":"describe","operation":{}}})", json_text(given.front())));
        for (const std::string& record : described.records) std::println(out, "{}", record);
        return described.finished ? described.exit_code : 1;
    }
    const auto words = given.empty() ? std::vector<std::string>{} : named_in_order(session, given);
    if (!words) {
        std::println(errors, "{}", words.error());
        return 2;
    }
    const std::vector<std::string_view> viewed(words->begin(), words->end());
    const auto request = request_from(viewed);
    if (!request) {
        std::println(errors, "{}", request.error());
        std::println(errors, "  e.g. subjects | describe <subject or operation> | find <words> | <operation> --name value | --request '{{…}}'; --help lists the commands");
        return 2;
    }
    const Answered answered = answer_to(session, *request);
    for (const std::string& record : answered.records) std::println(out, "{}", record);
    if (!answered.finished) {
        std::println(errors, "no answer in time to {}", *request);
        return 1;
    }
    return answered.exit_code;
}

namespace {
std::string text_of(const json::Node& node) { return node.is_string() ? node.text().value_or("") : node.dump(); }
}  // namespace

Arguments::Arguments(const Request& request, std::string_view row) : request_(request) {
    if (!row.empty()) positionals_ = values(row);
}
std::optional<std::string> Arguments::value(std::string_view name) const {
    const json::Node node = request_[name];
    if (!node || node.is_null()) return std::nullopt;
    return text_of(node);
}
std::vector<std::string> Arguments::values(std::string_view name) const {
    std::vector<std::string> out;
    const json::Node node = request_[name];
    for (const json::Node& each : node.is_array() ? node.items() : std::vector{node})
        if (each && !each.is_null()) out.push_back(text_of(each));
    return out;
}
bool Arguments::flag(std::string_view name) const { return request_[name].boolean().value_or(false); }

std::string tool_name(std::string_view operation) {
    std::string out;
    for (const char c : operation) out += std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' ? c : '_';
    return out.substr(0, 64);
}

std::string mcp_reply(Session& session, std::string_view message, const McpServer& server) {
    const auto document = parsed(message);
    if (!document || !document->root().is_object()) return rpc_error(json::Node(), -32700, "a JSON-RPC message, one a line");
    const json::Node root = document->root(), id = root["id"];
    const std::string method = root["method"].text().value_or("");
    if (!id) return {};  // a notification (initialized, cancelled): nothing to answer
    if (method == "initialize") {
        const std::string asked = root["params"]["protocolVersion"].text().value_or("2025-06-18");
        const std::string instructions = server.instructions.empty()
                                             ? "Begin with `subjects` (who is here), then `describe` a subject (its tasks and operations), or `find` what you want in words. "
                                               "Every error says its way out (`next`: requests to send as they are)."
                                             : server.instructions;
        return rpc_result(id, std::format(R"({{"protocolVersion":{},"capabilities":{{"tools":{{"listChanged":false}}}},"serverInfo":{{"name":{},"version":{}}},"instructions":{}}})",
                                          json_text(asked), json_text(server.name), json_text(server.version), json_text(instructions)));
    }
    if (method == "ping") return rpc_result(id, "{}");
    if (method == "tools/list") {
        std::string out = R"({"tools":[)";
        bool first = true;
        for (const Tool& tool : tools_of(session)) {
            out += std::format(R"({}{{"name":{},"title":{},"description":{},"inputSchema":{},"annotations":{{"readOnlyHint":{}}}}})", first ? "" : ",", json_text(tool_name(tool.operation)),
                               json_text(tool.operation), json_text(tool.description), tool.schema, tool.reads ? "true" : "false");
            first = false;
        }
        return rpc_result(id, out + "]}");
    }
    if (method == "tools/call") {
        const std::string name = root["params"]["name"].text().value_or("");
        std::string operation;
        for (const Tool& tool : tools_of(session))
            if (tool_name(tool.operation) == name) operation = tool.operation;
        if (operation.empty()) return rpc_error(id, -32602, std::format("no tool `{}` (tools/list names them)", name));
        const Answered answered = answer_to(session, request_of(operation, root["params"]["arguments"]));
        std::string content;
        std::optional<std::string> structured;
        std::size_t data = 0;
        for (const std::string& record : answered.records) {
            const auto each = parsed(record);
            if (!each) continue;
            const auto kind = each->root()["kind"].text();
            if (kind == "result") continue;
            const std::string text = kind == "data" ? each->root()["data"].dump() : record;
            if (kind == "data" && ++data == 1 && each->root()["data"].is_object()) structured = text;
            content += std::format(R"({}{{"type":"text","text":{}}})", content.empty() ? "" : ",", json_text(text));
        }
        if (!answered.finished) content += std::format(R"({}{{"type":"text","text":"no answer in time"}})", content.empty() ? "" : ",");
        const bool failed = !answered.finished || answered.exit_code != 0;
        return rpc_result(id, std::format(R"({{"content":[{}],{}"isError":{}}})", content, structured && data == 1 ? std::format("\"structuredContent\":{},", *structured) : std::string(),
                                          failed ? "true" : "false"));
    }
    return rpc_error(id, -32601, std::format("no method `{}` (initialize, ping, tools/list, tools/call)", method));
}

int serve_mcp(Session& session, std::istream& in, std::ostream& out, const McpServer& server) {
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line == "\r") continue;
        if (const std::string reply = mcp_reply(session, line, server); !reply.empty()) {
            out << reply << '\n';
            out.flush();
        }
    }
    return 0;
}

}  // namespace meng::agent
