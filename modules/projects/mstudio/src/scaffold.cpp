// mstudio:scaffold (scaffold.cppm): a plugin's first files, and its cases read.
module mstudio;

import std;
import openas;
import mlibs.json;
import mlibs.xdef;
import mlibs.names;
import mcpplibs.os;

namespace mstudio {

namespace {

bool plugin_name(std::string_view name) {
    if (name.empty() || name.front() == '.' || name.back() == '.' || name.contains("..")) return false;
    if (!(name.front() >= 'a' && name.front() <= 'z')) return false;
    // Its operations are verbs a view's button invokes: words of lowercase letters and digits.
    return std::ranges::all_of(name, [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '.'; });
}

// `{{name}}` and the like put in.
std::string filled(std::string_view text, const std::vector<std::pair<std::string_view, std::string>>& values) {
    std::string out(text);
    for (const auto& [key, value] : values) {
        const std::string place = std::format("{{{{{}}}}}", key);
        for (auto at = out.find(place); at != std::string::npos; at = out.find(place, at + value.size())) out.replace(at, place.size(), value);
    }
    return out;
}

constexpr std::string_view manifest_text = R"ts(// {{name}}: a script plugin, as `mstudio plugin new` wrote it — notes kept by key{{about}}. `mstudio plugin check`
// runs it through Meng Studio's suite (mstudio.plugin.cts); `mstudio plugin dev` serves it, its changes at once.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "{{name}}",
  version: "0.1.0",
  role: "{{role}}",
  tier: "script",
  base: "workbench@1",{{design}}
  catalogs: ["{{name}}.ops.xdef.ts"],
  entry: "main.ts",{{contributes}}
  activation: { operations: ["{{name}}.*"] },
  effects: ["read", "reversible"],
  budget: { time: "50ms", memory: "8MB" },{{author}}
});
)ts";

constexpr std::string_view catalog_text = R"ts(// {{name}}'s operations: what it serves, each with its effect, and how a change is taken back.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "{{name}}",
  module: "{{name}}",
  namespace: "{{namespace}}",
  doc: "Notes kept by key: `{{name}}.set` writes one (its answer's `undo` takes it back), `{{name}}.list` reads them.",
  operations: [
    {
      name: "{{name}}.set",
      effect: "reversible",
      summary: "Sets the note at a key; without a text, takes it out",
      params: [
        { name: "key", type: "string", doc: "the note's key" },
        { name: "text", type: "string", doc: "its text; absent or null takes the note out", optional: true },
      ],
      result: "json",
      undo: "the same operation with the text it had (its answer's `undo`)",
      examples: [{ op: "{{name}}.set", key: "first", text: "Hello" }],
    },
    {
      name: "{{name}}.list",
      effect: "read",
      summary: "The notes, in the order of their keys",
      params: [],
      result: "json",
      examples: [{ op: "{{name}}.list" }],
    },
  ],
  // What an agent that knows nothing of it begins with: requests that do a whole thing, in order.
  tasks: [
    {
      name: "keep-a-note",
      summary: "Write a note, then read them all",
      doc: "`{{name}}.set` answers `undo`: the request that takes the note back.",
      steps: [{ op: "{{name}}.set", key: "first", text: "Hello" }, { op: "{{name}}.list" }],
    },
  ],
});
)ts";

constexpr std::string_view main_text = R"ts(// {{name}}'s code: its operations (its catalog's, {{name}}.ops.xdef.ts), its state{{designs}}. A plugin has the language
// alone — no files, network, processes, clock or randomness — and reaches the workbench only by `request`.
import { operation, state{{import}} } from "mstudio/plugin";

type Notes = { [key: string]: string };
let notes: Notes = {{first}};

// The notes in the order of their keys: the same notes, the same text.
const sorted = (): Notes => {
  const out: Notes = {};
  for (const key of Object.keys(notes).sort()) out[key] = notes[key];
  return out;
};

// Its state: kept across a reload, and its sources (what an undo gives back byte for byte).
state(sorted, (kept: Notes) => {
  notes = kept;
});

operation("{{name}}.set", (asked: { key: string; text?: string | null }) => {
  if (typeof asked.key !== "string" || asked.key === "") throw new Error("`key` is a note's key: words, without '/'");
  const before = asked.key in notes ? notes[asked.key] : null;
  const text = typeof asked.text === "string" ? asked.text : null;
  if (text === null) delete notes[asked.key];
  else notes[asked.key] = text;
  return {
    key: asked.key,
    text,
    // What takes it back, and what it changed: the session's `undo` sends the one, its book of changes keeps the other.
    undo: { op: "{{name}}.set", key: asked.key, text: before },
    changed: [{ at: asked.key, property: "text", kind: text === null ? "remove" : before === null ? "insert" : "set", value: text }],
  };
});

operation("{{name}}.list", () => ({ notes: Object.keys(notes).sort().map((key) => ({ key, text: notes[key] })) }));
{{design_code}})ts";

constexpr std::string_view design_code = R"ts(
// Its design (meng.agent.design@1): each note a node, its text a property the generic editors show and write — the
// write is `{{name}}.set`, the request an agent sends.
design({
  kinds: () => [{ kind: "note", summary: "A note, by its key" }],
  children: (address: string) => {
    if (address === "") return Object.keys(notes).sort().map((key) => ({ address: key, kind: "note", label: notes[key], children: 0 }));
    if (address in notes) return [];
    throw new Error(`no note \`${address}\`: ask the tree`);
  },
  properties: (address: string) => {
    if (!(address in notes)) throw new Error(`no note \`${address}\`: ask the tree`);
    return [{ name: "text", type: "text", value: notes[address], write: { op: "{{name}}.set", key: address, text: { $value: {} } } }];
  },
});
)ts";

constexpr std::string_view view_text = R"ts(// {{name}}'s editor: a view document (openmui's), every node with an explicit id — what a person sees and an agent
// addresses by the same name.
import { defineView } from "openmui/define";

export default defineView({
  omui: "0.1",
  view: {
    name: "{{title}}",
    signals: { shown: { type: "int", value: 0 } },
    root: {
      type: "column",
      id: "{{id}}",
      props: { gap: 8, padding: 12 },
      children: [
        { type: "text", id: "{{id}}.title", props: { text: "{{title}}", style: "label" } },
        { type: "text", id: "{{id}}.shown", props: { text: { expr: "format('{} shown', shown)" }, style: "caption" } },
        {
          type: "row",
          id: "{{id}}.actions",
          props: { gap: 8 },
          children: [
            { type: "button", id: "{{id}}.more", props: { text: "Show more" }, on: { activated: [{ set: "shown", expr: "shown + 1" }] } },
            // The plugin's own operation, sent as the person's request through the workbench's session.
            { type: "button", id: "{{id}}.add", props: { text: "Add a note" }, on: { activated: [{ verb: "{{name}}.set", args: { key: "'from-view'", text: "'Added'" } }] } },
          ],
        },
      ],
    },
  },
});
)ts";

constexpr std::string_view cases_text = R"ts(// {{name}}'s cases: requests as an agent sends them, and what each answer gives — `mstudio plugin check` runs them
// through a session beside the suite.
import { defineCases } from "mstudio/define";

export default defineCases({{{design_probe}}
  cases: [
    {
      name: "set-then-undo",
      steps: [
        { ask: { op: "{{name}}.set", key: "first", text: "Hello" }, gives: { key: "first", text: "Hello" } },
        { ask: { op: "{{name}}.list" }, gives: { notes: [{{listed}}] } },
        { ask: { op: "undo" } },
        { ask: { op: "{{name}}.list" }, gives: { notes: [{{first_listed}}] } },
      ],
    },
    {
      name: "a-key-is-needed",
      steps: [{ ask: { op: "{{name}}.set", text: "Hello" }, fails: "invalid-argument" }],
    },
  ],
});
)ts";

// A string's JSON for TypeScript: the same quoting.
std::string ts_string(std::string_view text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') out += '\\';
        out += letter;
    }
    return out + "\"";
}

}  // namespace

std::expected<std::vector<TemplateFile>, std::string> plugin_template(const PluginTemplate& ask) {
    if (!plugin_name(ask.name))
        return std::unexpected(std::format("`{}` is no plugin's name: words of lowercase letters and digits, a '.' between (\"notes\", \"animation.keys\")", ask.name));
    if (ask.tier != Tier::script)
        return std::unexpected(std::format("the template writes a script plugin, not a {} one: a built-in plugin is C++ linked into a program (mstudio's own, as "
                                           "`mstudio open` adds hanim's documents); a service is a program of its own, in any language: examples/tables is one to begin from",
                                           tier_name(ask.tier)));
    if (!ask.author.empty() && !openas::parse(ask.author)) return std::unexpected(std::format("`{}` is no actor: openas writes one `agent:helper` or `person:ana`", ask.author));
    const bool domain = ask.role == Role::domain, face = ask.role != Role::service;
    std::string id = ask.name, space = ask.name;
    std::ranges::replace(id, '.', '-');
    std::ranges::replace(space, '.', '_');
    std::ranges::replace(space, '-', '_');
    const std::string view = std::format("ui/{}.view.xdef.ts", id);
    const std::vector<std::pair<std::string_view, std::string>> values{
        {"name", ask.name},
        {"namespace", space},
        {"id", id},
        {"title", std::format("{} notes", ask.name)},
        {"role", std::string(role_name(ask.role))},
        {"about", domain ? std::string(", a domain whose design the generic editors read") : face ? std::string(", with an editor of its own") : std::string()},
        {"design", domain ? std::string("\n  design: \"meng.agent.design@1\",") : std::string()},
        {"contributes", face ? std::format("\n  contributes: {{ editors: [{{ id: \"{}\", opens: [\"{}\"], view: \"{}\" }}] }},", id, ask.name, view) : std::string()},
        {"author", ask.author.empty() ? std::string() : std::format("\n  author: {},", ts_string(ask.author))},
        {"designs", domain ? std::string(" and its design") : std::string()},
        {"import", domain ? std::string(", design") : std::string()},
        {"first", domain ? std::string("{ welcome: \"Welcome\" }") : std::string("{}")},
        {"design_code", domain ? filled(design_code, {{"name", ask.name}}) : std::string()},
        {"design_probe", domain ? std::string("\n  design: { address: \"welcome\", property: \"text\", value: \"Changed\" },") : std::string()},
        {"listed", domain ? std::string("{ key: \"first\", text: \"Hello\" }, { key: \"welcome\", text: \"Welcome\" }") : std::string("{ key: \"first\", text: \"Hello\" }")},
        {"first_listed", domain ? std::string("{ key: \"welcome\", text: \"Welcome\" }") : std::string()},
    };
    std::vector<TemplateFile> out{
        {.path = std::format("{}.plugin.xdef.ts", ask.name), .text = filled(manifest_text, values)},
        {.path = std::format("{}.ops.xdef.ts", ask.name), .text = filled(catalog_text, values)},
        {.path = "main.ts", .text = filled(main_text, values)},
        {.path = std::format("{}.cases.xdef.ts", ask.name), .text = filled(cases_text, values)},
    };
    if (face) out.push_back({.path = mcpplibs::os::fs::from_utf8(view), .text = filled(view_text, values)});
    return out;
}

std::expected<std::vector<std::filesystem::path>, std::string> write_plugin(const std::filesystem::path& directory, const PluginTemplate& ask) {
    auto files = plugin_template(ask);
    if (!files) return std::unexpected(files.error());
    std::error_code error;
    for (const TemplateFile& file : *files)
        if (std::filesystem::exists(mcpplibs::os::fs::extended(directory / file.path), error))
            return std::unexpected(std::format("{} is there already: a new plugin goes into a directory of its own", mcpplibs::os::fs::generic_utf8(directory / file.path)));
    std::vector<std::filesystem::path> written;
    for (const TemplateFile& file : *files) {
        const auto path = directory / file.path;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(path.parent_path()), error);  // the long spelling: a deep project on Windows
        if (auto wrote = mcpplibs::os::fs::write_atomic(path, file.text); !wrote)
            return std::unexpected(std::format("{} could not be written: {}", mcpplibs::os::fs::generic_utf8(path), wrote.error().message()));
        written.push_back(path);
    }
    return written;
}

std::expected<PluginCases, std::vector<Problem>> read_cases(std::string_view snapshot, std::string_view file) {
    auto document = mlibs::json::Document::parse(snapshot, std::string(file));
    if (!document) {
        const auto& failure = document.error();
        return std::unexpected(std::vector<Problem>{{.pointer = failure.at, .text = failure.message, .hint = failure.hint, .line = failure.line, .column = failure.column}});
    }
    std::vector<Problem> problems;
    const auto add = [&](const mlibs::json::Node& at, std::string text, std::string hint = {}) {
        const auto said = document->problem(at, std::move(text), std::move(hint));
        problems.push_back({.pointer = said.at, .text = said.message, .hint = said.hint, .line = said.line, .column = said.column});
    };
    const auto root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "cases", 1)) {
        add(root, *wrong, "export default defineCases({ cases: [ … ] }) from \"mstudio/define\"");
        return std::unexpected(std::move(problems));
    }
    const auto body = root["cases"];
    PluginCases out;
    for (const auto& [key, value] : body.members())
        if (key != "design" && key != "cases") add(value, "no field of a plugin's cases", mlibs::names::nearest(key, std::to_array<std::string_view>({"design", "cases"})));
    if (const auto design = body["design"]) {
        out.address = design["address"].text().value_or("");
        out.property = design["property"].text().value_or("");
        out.value = design["value"] ? design["value"].dump() : std::string();
        if (out.address.empty() || out.property.empty() || out.value.empty())
            add(design, "a design's probe names a node, one of its properties and a value", "design: { address: \"welcome\", property: \"text\", value: \"Changed\" }");
    }
    if (!body["cases"].is_array()) add(body["cases"], "its cases are a list", "cases: [{ name: \"…\", steps: [{ ask: { op: \"…\" } }] }]");
    for (const auto& each : body["cases"].items()) {
        PluginCase made{.name = each["name"].text().value_or(""), .steps = {}};
        if (made.name.empty()) add(each["name"], "a case has a name");
        if (!each["steps"].is_array() || each["steps"].size() == 0) add(each["steps"], "a case has steps");
        for (const auto& step : each["steps"].items()) {
            for (const auto& [key, value] : step.members())
                if (key != "ask" && key != "gives" && key != "fails") add(value, "no field of a step", mlibs::names::nearest(key, std::to_array<std::string_view>({"ask", "gives", "fails"})));
            if (!step["ask"].is_object() || !step["ask"]["op"].is_string()) add(step["ask"], "a step asks a request: an object with its `op`");
            made.steps.push_back({.ask = step["ask"].dump(), .gives = step["gives"] ? step["gives"].dump() : std::string(), .fails = step["fails"].text().value_or("")});
        }
        out.cases.push_back(std::move(made));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    return out;
}

std::expected<PluginCases, std::vector<Problem>> load_cases(const std::filesystem::path& file) {
    auto snapshot = declared_snapshot(file, "cases");
    if (!snapshot) return std::unexpected(std::move(snapshot.error()));
    return read_cases(*snapshot, mcpplibs::os::fs::generic_utf8(file));
}

namespace {

bool holds_node(const mlibs::json::Node& data, const mlibs::json::Node& wanted) {
    if (wanted.is_object()) {
        if (!data.is_object()) return false;
        for (const auto& [key, value] : wanted.members())
            if (!data[key] && !value.is_null()) return false;
            else if (data[key] && !holds_node(data[key], value)) return false;
        return true;
    }
    if (wanted.is_array()) {
        if (!data.is_array() || data.size() != wanted.size()) return false;
        const auto have = data.items(), want = wanted.items();
        for (std::size_t index = 0; index < want.size(); ++index)
            if (!holds_node(have[index], want[index])) return false;
        return true;
    }
    // A number is its value, however it is written: a case is TypeScript, which has no 0.0.
    if (const auto have = data.number(), want = wanted.number(); have && want) return *have == *want;
    return data.dump() == wanted.dump();
}

}  // namespace

bool holds(std::string_view data, std::string_view wanted) {
    auto have = mlibs::json::Document::parse(data, "data");
    auto want = mlibs::json::Document::parse(wanted, "wanted");
    return have && want && holds_node(have->root(), want->root());
}

}  // namespace mstudio
