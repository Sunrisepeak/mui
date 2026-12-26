// mstudio:script (script.cppm): a script plugin's context, a host of mlibs.ts with the language alone.
module mstudio;

import std;
import mlibs.ts;
import mcpplibs.os;

namespace mstudio {

namespace {

// The plugin's API, and what the host calls it through. No Math.random: what a plugin does is the same each time.
constexpr std::string_view setup = R"js(
Math.random = () => { throw new Error("Math.random is not here: a plugin does the same each time it is asked"); };
globalThis.__mstudioOperations = new Map();
globalThis.__mstudioCall = (name, asked) => {
  const handler = globalThis.__mstudioOperations.get(name);
  if (!handler) throw new Error(`no operation \`${name}\` is defined by this plugin`);
  const result = handler(JSON.parse(asked));
  if (result && typeof result.then === "function") throw new Error(`\`${name}\` answers at once: it returns its data, not a promise`);
  return JSON.stringify(result === undefined ? null : result);
};
globalThis.__mstudioKept = null;
globalThis.__mstudioDesign = null;
globalThis.__mstudioHook = (which, asked) => {
  const kept = globalThis.__mstudioKept, design = globalThis.__mstudioDesign;
  if (which === "save" || which === "restore") {
    if (!kept) throw new Error("this plugin keeps no state: state(save, restore) gives it");
    if (which === "restore") { kept.restore(JSON.parse(asked)); return "null"; }
    const saved = kept.save();
    return JSON.stringify(saved === undefined ? null : saved);
  }
  if (!design) throw new Error("this plugin has no design: design({ children, properties }) gives it");
  const facet = design[which];
  if (typeof facet !== "function") {
    if (which === "kinds") return "[]";
    throw new Error(`its design has no \`${which}\``);
  }
  const answered = facet(JSON.parse(asked));
  return JSON.stringify(answered === undefined ? null : answered);
};
)js";

constexpr std::string_view api = R"js(
export const operation = (name, handler) => {
  if (typeof name !== "string" || typeof handler !== "function") throw new TypeError("operation(name, handler): a name and a function");
  globalThis.__mstudioOperations.set(name, handler);
};
export const request = (asked) => JSON.parse(globalThis.__mstudioRequest(JSON.stringify(asked)));
export const state = (save, restore) => {
  if (typeof save !== "function" || typeof restore !== "function") throw new TypeError("state(save, restore): two functions — what it keeps, and how it takes it back");
  globalThis.__mstudioKept = { save, restore };
};
export const design = (facets) => {
  if (!facets || typeof facets.children !== "function" || typeof facets.properties !== "function")
    throw new TypeError("design({ children, properties }): functions of an address — the nodes inside it, its properties");
  globalThis.__mstudioDesign = facets;
};
)js";

}  // namespace

struct ScriptContext::Impl {
    mlibs::ts::Host host;
    ScriptRequest   request;
};

namespace {

// `mstudio/plugin`, or the plugin's own file inside its directory; nothing else.
mlibs::ts::Modules beside(const std::filesystem::path& directory) {
    return {.root = directory,
            .refusal = [](std::string_view name) {
                return std::format("a plugin imports \"mstudio/plugin\" and its own files, not `{}`: it has no files, network or processes of its own", name);
            },
            .missing = [](std::string_view name) { return std::format("no module `{}` beside the plugin", name); },
            .named = {}};
}

// A global function of the context called with text arguments: what it returned, as text. Error: what it threw.
std::expected<std::string, std::string> invoke(ScriptContext::Impl& impl, std::string_view function, std::span<const std::string_view> given) {
    auto out = impl.host.call_global(function, given);
    if (!out) return std::unexpected(out.error().text());
    return std::move(*out);
}

bool given(ScriptContext::Impl& impl, std::string_view test) {
    const auto value = impl.host.evaluate_text(test);
    return value && *value == "true";
}

}  // namespace

ScriptContext::ScriptContext(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ScriptContext::~ScriptContext() = default;

std::expected<std::unique_ptr<ScriptContext>, std::string> ScriptContext::open(const std::filesystem::path& entry, ScriptRequest request, ScriptLimits limits) {
    auto code = mlibs::ts::compile(entry);
    if (!code) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(entry), code.error().message));
    std::error_code error;
    const auto absolute = std::filesystem::absolute(entry, error).lexically_normal();
    std::unique_ptr<Impl> impl{new Impl{
        .host = {mlibs::ts::Language::plain,
                 {.time = limits.time, .memory_bytes = limits.memory_bytes, .stack_bytes = limits.stack_bytes},
                 beside(absolute.parent_path())},
        .request = std::move(request)}};
    impl->host.module(std::string(plugin_module), std::string(api));
    // `__mstudioRequest(json)`: the host's answer.
    impl->host.add("", "__mstudioRequest", 1, [held = impl.get()](mlibs::ts::Call& call) -> mlibs::ts::Answer {
        if (call.count() < 1 || !held->request) return std::unexpected(std::string("request(asked): a request object"));
        return mlibs::ts::Value(held->request(call.text(0)));
    });
    if (auto prepared = impl->host.prepare(setup, "<setup>"); !prepared) return std::unexpected(prepared.error().text());
    if (auto run = impl->host.run(*code, mcpplibs::os::fs::generic_utf8(absolute)); !run) return std::unexpected(run.error().text());
    return std::unique_ptr<ScriptContext>(new ScriptContext(std::move(impl)));
}

std::size_t ScriptContext::memory() const { return impl_->host.memory(); }

std::vector<std::string> ScriptContext::operations() const {
    std::vector<std::string> out;
    const auto listed = impl_->host.evaluate_text("JSON.stringify([...globalThis.__mstudioOperations.keys()])");
    if (!listed) return out;
    const std::string& json = *listed;
    // ["a","b"]: names are words, so a plain split reads them.
    for (std::size_t at = json.find('"'); at != std::string::npos; at = json.find('"', at)) {
        const auto end = json.find('"', at + 1);
        if (end == std::string::npos) break;
        out.push_back(json.substr(at + 1, end - at - 1));
        at = end + 1;
    }
    return out;
}

std::expected<std::string, std::string> ScriptContext::call(std::string_view operation, std::string_view request) {
    const std::array<std::string_view, 2> arguments{operation, request};
    return invoke(*impl_, "__mstudioCall", arguments);
}

bool ScriptContext::keeps_state() const { return given(*impl_, "globalThis.__mstudioKept !== null"); }
bool ScriptContext::designs() const { return given(*impl_, "globalThis.__mstudioDesign !== null"); }

std::expected<std::string, std::string> ScriptContext::save() {
    const std::array<std::string_view, 2> arguments{"save", "null"};
    return invoke(*impl_, "__mstudioHook", arguments);
}

std::expected<void, std::string> ScriptContext::restore(std::string_view json) {
    const std::array<std::string_view, 2> arguments{"restore", json};
    auto done = invoke(*impl_, "__mstudioHook", arguments);
    if (!done) return std::unexpected(done.error());
    return {};
}

std::expected<std::string, std::string> ScriptContext::design(std::string_view facet, std::string_view argument) {
    const std::array<std::string_view, 2> arguments{facet, argument};
    return invoke(*impl_, "__mstudioHook", arguments);
}

}  // namespace mstudio
