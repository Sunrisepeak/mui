// mstudio:script (script.cppm): a script plugin's context, QuickJS-ng with the language alone.
module mstudio;

import std;
import mlibs.ts;
import mcpplibs.os;
import mcpplibs.mwrap.quickjs_ng;

namespace mstudio {

using namespace mcpplibs::mwrap::quickjs_ng;          // quickjs.h's API
using namespace mcpplibs::mwrap::quickjs_ng::macros;  // its macros (JS_UNDEFINED, JS_EVAL_TYPE_MODULE …)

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

std::string text(JSContext* context, JSValueConst value) {
    std::size_t size = 0;
    const char* characters = JS_ToCStringLen(context, &size, value);
    if (!characters) return {};
    std::string out(characters, size);
    JS_FreeCString(context, characters);
    return out;
}

}  // namespace

struct ScriptContext::Impl {
    JSRuntime* runtime = nullptr;
    JSContext* context = nullptr;
    std::filesystem::path root;
    ScriptRequest request;
    ScriptLimits limits;
    std::chrono::steady_clock::time_point deadline;
    bool timed_out = false;

    ~Impl() {
        if (context) JS_FreeContext(context);
        if (runtime) JS_FreeRuntime(runtime);
    }

    // What was thrown (freed here), with where; running out of time says so.
    std::string thrown() {
        JSValue exception = JS_GetException(context);
        std::string out = timed_out ? std::string("it ran out of its time (a loop that does not end?)") : text(context, exception);
        JSValue stack = JS_GetPropertyStr(context, exception, "stack");
        if (!timed_out && JS_IsString(stack))
            if (const auto where = text(context, stack); !where.empty()) out += std::format("\n{}", where);
        JS_FreeValue(context, stack);
        JS_FreeValue(context, exception);
        return out;
    }
    void start_clock() {
        timed_out = false;
        deadline = std::chrono::steady_clock::now() + limits.time;
    }
};

namespace {

int interrupt(JSRuntime*, void* opaque) {
    auto* impl = static_cast<ScriptContext::Impl*>(opaque);
    if (std::chrono::steady_clock::now() < impl->deadline) return 0;
    impl->timed_out = true;
    return 1;
}

JSModuleDef* compiled(JSContext* context, const std::string& code, const char* name) {
    JSValue module = JS_Eval(context, code.data(), code.size(), name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(module)) return nullptr;
    auto* definition = static_cast<JSModuleDef*>(JS_VALUE_GET_PTR(module));
    JS_FreeValue(context, module);
    return definition;
}

// `mstudio/plugin`, or the plugin's own file inside its directory; nothing else.
JSModuleDef* load(JSContext* context, const char* name, void* opaque) {
    const auto& impl = *static_cast<ScriptContext::Impl*>(opaque);
    const std::string_view module = name;
    if (module == plugin_module) return compiled(context, std::string(api), name);
    const auto path = mcpplibs::os::fs::from_utf8(module).lexically_normal();
    const auto inside = path.lexically_relative(impl.root);
    if (!path.is_absolute() || inside.empty() || *inside.begin() == "..") {
        JS_ThrowReferenceError(context, "a plugin imports \"mstudio/plugin\" and its own files, not `%s`: it has no files, network or processes of its own", name);
        return nullptr;
    }
    for (const std::string_view suffix : {"", ".ts", ".js"}) {
        auto candidate = path;
        candidate += mcpplibs::os::fs::from_utf8(suffix);
        std::error_code error;
        if (!std::filesystem::is_regular_file(mcpplibs::os::fs::extended(candidate), error)) continue;  // as `compile` opens it
        auto code = mlibs::ts::compile(candidate);
        if (!code) {
            JS_ThrowSyntaxError(context, "%s", code.error().message.c_str());
            return nullptr;
        }
        return compiled(context, *code, name);
    }
    JS_ThrowReferenceError(context, "no module `%s` beside the plugin", name);
    return nullptr;
}

// `__mstudioRequest(json)`: the host's answer.
JSValue requested(JSContext* context, JSValueConst, int count, JSValueConst* arguments) {
    auto* impl = static_cast<ScriptContext::Impl*>(JS_GetContextOpaque(context));
    if (count < 1 || !impl || !impl->request) return JS_ThrowTypeError(context, "request(asked): a request object");
    const std::string answer = impl->request(text(context, arguments[0]));
    return JS_NewStringLen(context, answer.data(), answer.size());
}

}  // namespace

ScriptContext::ScriptContext(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ScriptContext::~ScriptContext() = default;

std::expected<std::unique_ptr<ScriptContext>, std::string> ScriptContext::open(const std::filesystem::path& entry, ScriptRequest request, ScriptLimits limits) {
    auto code = mlibs::ts::compile(entry);
    if (!code) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(entry), code.error().message));
    auto impl = std::make_unique<Impl>();
    std::error_code error;
    const auto absolute = std::filesystem::absolute(entry, error).lexically_normal();
    impl->root = absolute.parent_path();
    impl->request = std::move(request);
    impl->limits = limits;
    impl->runtime = JS_NewRuntime();
    JS_SetMemoryLimit(impl->runtime, limits.memory_bytes);
    JS_SetMaxStackSize(impl->runtime, limits.stack_bytes);
    JS_SetInterruptHandler(impl->runtime, interrupt, impl.get());
    JS_SetModuleLoaderFunc(impl->runtime, nullptr, load, impl.get());
    JSContext* context = impl->context = JS_NewContextRaw(impl->runtime);
    // The language alone: no Date (a clock), no I/O of any kind.
    JS_AddIntrinsicBaseObjects(context);
    JS_AddIntrinsicEval(context);
    JS_AddIntrinsicRegExpCompiler(context);
    JS_AddIntrinsicRegExp(context);
    JS_AddIntrinsicJSON(context);
    JS_AddIntrinsicProxy(context);
    JS_AddIntrinsicMapSet(context);
    JS_AddIntrinsicTypedArrays(context);
    JS_AddIntrinsicPromise(context);
    JS_AddIntrinsicBigInt(context);
    JS_SetContextOpaque(context, impl.get());
    JSValue global = JS_GetGlobalObject(context);
    JS_SetPropertyStr(context, global, "__mstudioRequest", JS_NewCFunction(context, requested, "__mstudioRequest", 1));
    JS_FreeValue(context, global);
    impl->start_clock();
    JSValue prepared = JS_Eval(context, setup.data(), setup.size(), "<setup>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(prepared)) return std::unexpected(impl->thrown());
    JS_FreeValue(context, prepared);
    const std::string name = mcpplibs::os::fs::generic_utf8(absolute);
    JSValue module = JS_Eval(context, code->data(), code->size(), name.c_str(), JS_EVAL_TYPE_MODULE);
    if (JS_IsException(module)) return std::unexpected(impl->thrown());
    JSContext* job_context = nullptr;
    for (int ran = 1; ran > 0;) {
        ran = JS_ExecutePendingJob(impl->runtime, &job_context);
        if (ran < 0) {
            JS_FreeValue(context, module);
            return std::unexpected(impl->thrown());
        }
    }
    if (JS_IsPromise(module) && JS_PromiseState(context, module) == JS_PROMISE_REJECTED) {
        JSValue reason = JS_PromiseResult(context, module);
        std::string said = text(context, reason);
        JS_FreeValue(context, reason);
        JS_FreeValue(context, module);
        return std::unexpected(said);
    }
    JS_FreeValue(context, module);
    return std::unique_ptr<ScriptContext>(new ScriptContext(std::move(impl)));
}

std::size_t ScriptContext::memory() const {
    JSMemoryUsage usage{};
    JS_ComputeMemoryUsage(impl_->runtime, &usage);
    return usage.memory_used_size > 0 ? static_cast<std::size_t>(usage.memory_used_size) : 0;
}

std::vector<std::string> ScriptContext::operations() const {
    JSContext* context = impl_->context;
    impl_->start_clock();
    constexpr std::string_view listing = "JSON.stringify([...globalThis.__mstudioOperations.keys()])";
    JSValue names = JS_Eval(context, listing.data(), listing.size(), "<operations>", JS_EVAL_TYPE_GLOBAL);
    std::vector<std::string> out;
    if (JS_IsException(names)) {
        (void)impl_->thrown();
        return out;
    }
    const std::string json = text(context, names);
    JS_FreeValue(context, names);
    // ["a","b"]: names are words, so a plain split reads them.
    for (std::size_t at = json.find('"'); at != std::string::npos; at = json.find('"', at)) {
        const auto end = json.find('"', at + 1);
        if (end == std::string::npos) break;
        out.push_back(json.substr(at + 1, end - at - 1));
        at = end + 1;
    }
    return out;
}

namespace {

// A global function of the context called with text arguments: what it returned, as text. Error: what it threw.
std::expected<std::string, std::string> invoke(ScriptContext::Impl& impl, const char* function, std::span<const std::string_view> given) {
    JSContext* context = impl.context;
    impl.start_clock();
    JSValue global = JS_GetGlobalObject(context);
    JSValue callee = JS_GetPropertyStr(context, global, function);
    JS_FreeValue(context, global);
    std::array<JSValue, 2> arguments{JS_UNDEFINED, JS_UNDEFINED};
    for (std::size_t index = 0; index < given.size() && index < arguments.size(); ++index)
        arguments[index] = JS_NewStringLen(context, given[index].data(), given[index].size());
    JSValue result = JS_Call(context, callee, JS_UNDEFINED, static_cast<int>(std::min(given.size(), arguments.size())), arguments.data());
    for (JSValue argument : arguments) JS_FreeValue(context, argument);
    JS_FreeValue(context, callee);
    if (JS_IsException(result)) return std::unexpected(impl.thrown());
    std::string out = text(context, result);
    JS_FreeValue(context, result);
    return out;
}

bool given(ScriptContext::Impl& impl, std::string_view test) {
    JSValue value = JS_Eval(impl.context, test.data(), test.size(), "<given>", JS_EVAL_TYPE_GLOBAL);
    const bool out = !JS_IsException(value) && JS_ToBool(impl.context, value) > 0;
    if (JS_IsException(value)) (void)impl.thrown();
    JS_FreeValue(impl.context, value);
    return out;
}

}  // namespace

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
