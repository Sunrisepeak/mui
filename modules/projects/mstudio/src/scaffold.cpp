// mstudio:scaffold (scaffold.cppm): a plugin's first files, and its cases read.
module mstudio;

import std;
import openas;
import mlibs.json.reader;
import mlibs.xdef;
import mcpplibs.os;
import mlibs.quote;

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

// A place left without a value in what was filled: a template's own mistake, said rather than written into a file.
std::optional<std::string> left_open(std::string_view text) {
    for (auto at = text.find("{{"); at != std::string_view::npos; at = text.find("{{", at + 2)) {
        const auto end = text.find_first_not_of("abcdefghijklmnopqrstuvwxyz_", at + 2);
        if (end != std::string_view::npos && end > at + 2 && text.substr(end, 2) == "}}") return std::string(text.substr(at, end + 2 - at));
    }
    return std::nullopt;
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

// Its editor, and what its views say in each language, a key below its name (`tr: "notes.title"`).
constexpr std::string_view contributes_text = R"ts(
  contributes: {
    editors: [{ id: "{{id}}", opens: ["{{name}}"], view: "{{view}}" }],
    messages: {
      en: { editor: { "{{id}}": "{{title}}" }, title: "{{title}}", shown: "{$count} shown", more: "Show more", add: "Add a note" },
      "zh-Hans": { editor: { "{{id}}": "{{title}}" }, title: "{{title}}", shown: "已显示 {$count} 条", more: "再显示一条", add: "加一条便笺" },
    },
  },)ts";

// A bar for the window: its manifest, and the view it is.
constexpr std::string_view bar_manifest_text = R"ts(// {{name}}: a bar for Meng Studio's window, as `mstudio plugin new --face bar` wrote it — what it shows it is given, what its
// items do are the window's verbs, so it has no code of its own. A press on "Use its bar" in Plugins (or on Mui) puts it
// over the window; Mui herself, at its start, is the program's. `mstudio plugin check` runs it through the suite.
import { definePlugin } from "mstudio/define";

export default definePlugin({
  name: "{{name}}",
  summary: "A bar for the window",
  version: "0.1.0",
  role: "view",
  tier: "script",
  base: "workbench@1",
  contributes: {
    bar: "{{view}}",
    messages: {
      en: { find: "Find a command", more: "What was left out", undo: "Undo {$what}", undo_none: "Nothing of yours to undo" },
      "zh-Hans": { find: "查找命令", more: "收起的各项", undo: "撤销 {$what}", undo_none: "没有可以撤销的更改" },
    },
  },
  effects: ["read"],{{author}}
});
)ts";

constexpr std::string_view bar_view_text = R"ts(// The bar over the window: a view document (openmui's), forty points tall. It is given what there is to show (signals the
// window provides) and has the window's own items to place (slots); the room at its ends is the window's buttons' and Mui's.
// A row that folds shows what has room for it, whole: the lowest `priority` leaves first, 0 never; `more` lists what left.
// What it looks like while it is designed: fixtures/{{id}}.default.fixture.xdef.ts.
import { defineView } from "openmui/define";

const at = (name: string) => `{{id}}.${name}`; // each element by a name of its own
const icon = (id: string, name: string, props = {}) => ({ type: "icon", id: at(id), props: { name, color: "text_muted", ...props } });
const words = (id: string, text: unknown, props = {}) => ({ type: "text", id: at(id), props: { text, style: "caption", wrap: false, max_lines: 1, ...props } });
const place = (slot: string, priority = 0) => ({ type: "row", id: at(slot), props: { align: "center", shrink: 0, overflow: "fold", priority }, children: [{ slot }] });
const room = (end: "start" | "end") => ({ type: "box", id: at(`room_${end}`), props: { width: { expr: `room.${end}` }, shrink: 0 } });
const more = (id: string) => ({ type: "more", id: at(id), props: { label: { tr: "{{name}}.more" } } });
const side = { height: "100%", grow: 1, basis: 0, min_width: 0, align: "center", gap: 2, overflow: "fold" };

export default defineView({
  omui: "0.1",
  view: {
    name: "{{name}}",
    signals: {
      room: { type: "map", provided: true },
      project: { type: "map", provided: true },
      now: { type: "map", provided: true },
      steps: { type: "map", provided: true },
      keys: { type: "map", provided: true },
    },
    root: {
      type: "row",
      id: "{{id}}",
      props: { height: 40, grow: 1, align: "center" },
      children: [
        // What this is: the project, and the person's last step.
        {
          type: "row",
          id: at("start"),
          props: side,
          children: [
            room("start"),
            {
              type: "tool_button",
              id: at("project"),
              props: { label: { expr: "project.kept == '' ? project.title : project.title + ' · ' + project.kept" }, shrink: 1, min_width: 48 },
              on: { activated: [{ verb: "studio.save" }] },
              children: [words("title", { expr: "project.title" }, { style: "label", min_width: 0 })],
            },
            {
              type: "tool_button",
              id: at("undo"),
              props: { priority: 5, label: { expr: "steps.back == '' ? tr('{{name}}.undo_none') : tr('{{name}}.undo', {'what': steps.back})" }, disabled: { expr: "steps.back == ''" } },
              on: { activated: [{ verb: "studio.undo" }] },
              children: [icon("undo.icon", "undo", { color: { expr: "steps.back == '' ? 'text_disabled' : 'text_muted'" } })],
            },
            more("start.more"),
          ],
        },
        // What goes on, and the way to everything.
        {
          type: "tool_button",
          id: at("now"),
          props: { width: "28%", min_width: 160, max_width: 420, shrink: 0, label: { tr: "{{name}}.find" } },
          on: { activated: [{ verb: "studio.find" }] },
          children: [
            icon("find", "search", { size: 14 }),
            words("doing", { expr: "now.who == '' ? tr('{{name}}.find') : now.words" }, { grow: 1, min_width: 0 }),
            words("find.keys", { expr: "keys.find" }, { color: "text_disabled", priority: 1 }),
          ],
        },
        // Who is here and what they may: the window's own items.
        {
          type: "row",
          id: at("end"),
          props: { ...side, justify: "end" },
          children: [place("people"), place("waiting"), place("level", 21), place("review", 20), place("stop"), more("end.more"), room("end")],
        },
      ],
    },
  },
});
)ts";

constexpr std::string_view bar_fixture_text = R"ts(// The bar as it is looked at while it is designed: a project open, an agent at work, a step to take back. Another file
// beside this one (`{{id}}.<state>.fixture.xdef.ts`) is another state; all stand side by side in the preview of `{{id}}@*`.
import { defineFixture } from "omui/viewdoc";

export default defineFixture({
  width: 1280,
  height: 40,
  theme: ["neutral_bar", "compact"],
  signals: {
    room: { start: 38, end: 0 },
    project: { title: "One Dot", kept: "", tone: "", shared: "" },
    now: { who: "agent:ada", name: "ada", number: 1, words: "Light the ridge from the left", mine: false, seconds: 4 },
    busy: true,
    steps: { back: "Move the camera", again: "" },
    keys: { find: "Ctrl+K", save: "Ctrl+S", undo: "Ctrl+Z", redo: "Ctrl+Shift+Z" },
    status: {
      branch: "main",
      plugins: { active: 12, failed: 0, all: [] },
      jobs: [],
      window: { frames: { moving: true, rate: 120, low: 118, work_ms: 1.4, missed: 0, line: "M0 20L10 18L20 22L30 20L40 19L50 21L60 20L70 23L80 20L90 19L100 20" }, nodes: { all: 183, painted: 41 }, drawn_by: "GPU" },
    },
  },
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
        { type: "text", id: "{{id}}.title", props: { text: { tr: "{{name}}.title" }, style: "label" } },
        { type: "text", id: "{{id}}.shown", props: { text: { tr: "{{name}}.shown", args: { count: "shown" } }, style: "caption" } },
        {
          type: "row",
          id: "{{id}}.actions",
          props: { gap: 8 },
          children: [
            { type: "button", id: "{{id}}.more", props: { text: { tr: "{{name}}.more" } }, on: { activated: [{ set: "shown", expr: "shown + 1" }] } },
            // The plugin's own operation, sent as the person's request through the workbench's session.
            { type: "button", id: "{{id}}.add", props: { text: { tr: "{{name}}.add" } }, on: { activated: [{ verb: "{{name}}.set", args: { key: "'from-view'", text: "'Added'" } }] } },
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
    const std::string view = std::format("ui/{}.view.xdef.ts", id), title = std::format("{} notes", ask.name);
    const std::vector<std::pair<std::string_view, std::string>> values{
        {"name", ask.name},
        {"namespace", space},
        {"id", id},
        {"view", view},
        {"title", title},
        {"role", std::string(role_name(ask.role))},
        {"about", domain ? std::string(", a domain whose design the generic editors read") : face ? std::string(", with an editor of its own") : std::string()},
        {"design", domain ? std::string("\n  design: \"meng.agent.design@1\",") : std::string()},
        {"contributes", face ? filled(contributes_text, {{"id", id}, {"name", ask.name}, {"view", view}, {"title", title}}) : std::string()},
        {"author", ask.author.empty() ? std::string() : std::format("\n  author: {},", mlibs::quote::json(ask.author))},
        {"designs", domain ? std::string(" and its design") : std::string()},
        {"import", domain ? std::string(", design") : std::string()},
        {"first", domain ? std::string("{ welcome: \"Welcome\" }") : std::string("{}")},
        {"design_code", domain ? filled(design_code, {{"name", ask.name}}) : std::string()},
        {"design_probe", domain ? std::string("\n  design: { address: \"welcome\", property: \"text\", value: \"Changed\" },") : std::string()},
        {"listed", domain ? std::string("{ key: \"first\", text: \"Hello\" }, { key: \"welcome\", text: \"Welcome\" }") : std::string("{ key: \"first\", text: \"Hello\" }")},
        {"first_listed", domain ? std::string("{ key: \"welcome\", text: \"Welcome\" }") : std::string()},
    };
    std::vector<TemplateFile> out;
    const auto put = [&](std::string_view path, std::string_view text) { out.push_back({.path = mcpplibs::os::fs::from_utf8(path), .text = filled(text, values)}); };
    if (ask.face == Face::bar) {
        if (ask.role != Role::view) return std::unexpected(std::format("a bar is a view, not a {}: --role view", role_name(ask.role)));
        put(std::format("{}.plugin.xdef.ts", ask.name), bar_manifest_text);
        put(view, bar_view_text);
        put(std::format("ui/fixtures/{}.default.fixture.xdef.ts", id), bar_fixture_text);
    } else {
        put(std::format("{}.plugin.xdef.ts", ask.name), manifest_text);
        put(std::format("{}.ops.xdef.ts", ask.name), catalog_text);
        put("main.ts", main_text);
        put(std::format("{}.cases.xdef.ts", ask.name), cases_text);
        if (face) put(view, view_text);
    }
    for (const TemplateFile& file : out)
        if (const auto open = left_open(file.text)) return std::unexpected(std::format("the template of {} names `{}`, which has no value", mcpplibs::os::fs::generic_utf8(file.path), *open));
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

std::expected<PluginCases, std::vector<mlibs::json::Problem>> read_cases(std::string_view snapshot, std::string_view file) {
    auto document = mlibs::json::Document::parse(snapshot, std::string(file));
    if (!document) return std::unexpected(std::vector<mlibs::json::Problem>{document.error()});
    mlibs::json::Reader read(*document);
    const auto root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "cases", 1)) {
        read.say(root, *wrong, "export default defineCases({ cases: [ … ] }) from \"mstudio/define\"");
        return std::unexpected(std::move(read.problems));
    }
    const auto body = root["cases"];
    PluginCases out;
    read.object(body, {"design", "cases"}, "a plugin's cases");
    if (const auto design = body["design"]) {
        out.address = design["address"].text().value_or("");
        out.property = design["property"].text().value_or("");
        out.value = design["value"] ? design["value"].dump() : std::string();
        if (out.address.empty() || out.property.empty() || out.value.empty())
            read.say(design, "a design's probe names a node, one of its properties and a value", "design: { address: \"welcome\", property: \"text\", value: \"Changed\" }");
    }
    if (!body["cases"].is_array()) read.say(body["cases"], "its cases are a list", "cases: [{ name: \"…\", steps: [{ ask: { op: \"…\" } }] }]");
    for (const auto& each : body["cases"].items()) {
        PluginCase made{.name = each["name"].text().value_or(""), .steps = {}};
        if (made.name.empty()) read.say(each["name"], "a case has a name");
        if (!each["steps"].is_array() || each["steps"].size() == 0) read.say(each["steps"], "a case has steps");
        for (const auto& step : each["steps"].items()) {
            read.object(step, {"ask", "gives", "fails"}, "a step");
            if (!step["ask"].is_object() || !step["ask"]["op"].is_string()) read.say(step["ask"], "a step asks a request: an object with its `op`");
            made.steps.push_back({.ask = step["ask"].dump(), .gives = step["gives"] ? step["gives"].dump() : std::string(), .fails = step["fails"].text().value_or("")});
        }
        out.cases.push_back(std::move(made));
    }
    if (!read.problems.empty()) return std::unexpected(std::move(read.problems));
    return out;
}

std::expected<PluginCases, std::vector<mlibs::json::Problem>> load_cases(const std::filesystem::path& file) {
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
