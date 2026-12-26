// mlibs.ts:host over QuickJS-ng (the module mcpplibs.mwrap.quickjs_ng): the one unit that speaks to the engine.
module mlibs.ts;

import std;
import mcpplibs.os;
import mcpplibs.mwrap.quickjs_ng;

namespace mlibs::ts {

using namespace mcpplibs::mwrap::quickjs_ng;          // quickjs.h's API
using namespace mcpplibs::mwrap::quickjs_ng::macros;  // its macros (JS_UNDEFINED, JS_EVAL_TYPE_MODULE …)

namespace {

// A file's name without the version a changed module has in its own (`/a/stage.ts#v2`): that alone, for a directory may
// have a `#` in its name.
std::string_view unversioned(std::string_view name) {
    const auto mark = name.rfind("#v");
    if (mark == std::string_view::npos || mark + 2 == name.size()) return name;
    return std::ranges::all_of(name.substr(mark + 2), [](char letter) { return letter >= '0' && letter <= '9'; }) ? name.substr(0, mark) : name;
}

}  // namespace

struct Host::Impl {
    Language language;
    Limits   limits;
    Modules  modules;
    Host*    host = nullptr;
    std::weak_ptr<Impl> self;
    JSRuntime* runtime = nullptr;
    JSContext* context = nullptr;
    std::map<std::string, std::function<std::optional<std::string>()>, std::less<>> named;
    std::map<std::uint32_t, JSValue> refs;
    std::uint32_t                    next_ref = 1;
    std::vector<std::unique_ptr<Native>> natives;
    std::map<std::string, std::string> overrides;
    std::map<std::string, int>         versions;
    std::set<std::string>              loaded;
    std::map<std::string, std::set<std::string>> importers;  // file → those that import it
    std::map<std::uint32_t, JSModuleDef*> kept_modules;
    std::uint32_t                      next_module = 1;
    std::function<void(const ScriptError&)> report;
    int                                   active = 0;
    bool                                  dead = false;
    std::chrono::steady_clock::time_point deadline;
    bool                                  timed_out = false;
    int                                   given_count = 0;  // the arguments of the native call running
    JSValueConst*                         given = nullptr;

    ~Impl() { close(); }

    void close() {
        if (!runtime) return;
        for (auto& [id, value] : refs) JS_FreeValue(context, value);
        refs.clear();
        JS_FreeContext(context);
        JS_FreeRuntime(runtime);
        context = nullptr;
        runtime = nullptr;
    }

    // Around the script's JavaScript: its time starts at the outermost entry; a teardown asked meanwhile waits.
    struct Inside {
        std::shared_ptr<Impl> self;  // the host may be destroyed by what its script does: the state outlives the call
        explicit Inside(std::shared_ptr<Impl> impl) : self(std::move(impl)) {
            if (self->active++ == 0) {
                // What a call may use is counted from where it is called: how deep the caller stands, and on which thread, is
                // not the script's. (Without this the engine counts from where it was made.)
                JS_UpdateStackTop(self->runtime);
                self->timed_out = false;
                self->deadline = std::chrono::steady_clock::now() + self->limits.time;
            }
        }
        ~Inside() {
            if (--self->active == 0 && self->dead) self->close();
        }
        Inside(const Inside&) = delete;
        Inside& operator=(const Inside&) = delete;
    };

    std::string text_of(JSValueConst value) const {
        std::size_t size = 0;
        const char* characters = JS_ToCStringLen(context, &size, value);
        if (!characters) return {};  // (no room for it, or its own `toString` throws)
        std::string out(characters, size);
        JS_FreeCString(context, characters);
        return out;
    }

    // The places a stack names in files of the script's, the innermost first: "    at f (/path/file.ts:3:12)".
    static std::vector<CalledAt> places_in(std::string_view stack, std::size_t most, const std::function<bool(std::string_view)>& not_the_scripts = {}) {
        std::vector<CalledAt> places;
        std::string_view inner;  // the function of the line before: what this line's place calls
        while (!stack.empty() && places.size() < most) {
            const std::size_t end = stack.find('\n');
            std::string_view line = stack.substr(0, end);
            stack = end == std::string_view::npos ? std::string_view{} : stack.substr(end + 1);
            const std::string_view called = inner;
            inner = {};
            if (const auto at = line.find("at "); at != std::string_view::npos) line.remove_prefix(at + 3);
            // (The first ` (`: a directory's name may hold brackets of its own.)
            if (const auto open = line.find(" ("); open != std::string_view::npos && line.ends_with(')')) {
                inner = line.substr(0, open);
                line = line.substr(open + 2, line.size() - open - 3);
            }
            const auto column = line.rfind(':');
            if (column == std::string_view::npos) continue;
            const auto row = line.rfind(':', column - 1);
            if (row == std::string_view::npos) continue;
            Position out;
            const auto read = [](std::string_view digits, std::uint32_t& into) {
                return std::from_chars(digits.data(), digits.data() + digits.size(), into).ec == std::errc{};
            };
            if (!read(line.substr(row + 1, column - row - 1), out.line) || !read(line.substr(column + 1), out.column)) continue;
            const std::string_view file = unversioned(line.substr(0, row));
            if (file.empty() || file.front() == '<' || (not_the_scripts && not_the_scripts(file))) continue;
            out.file = std::string(file);
            places.push_back({std::string(called), std::move(out)});
        }
        return places;
    }

    // Whether more than half of the memory it may use is taken (what does not fit may be as large as all there is).
    [[nodiscard]] bool near_full() const {
        JSMemoryUsage usage{};
        JS_ComputeMemoryUsage(runtime, &usage);
        return usage.malloc_limit > 0 && usage.malloc_size > usage.malloc_limit / 2;
    }

    // What was thrown (freed here).
    ScriptError thrown(JSValue value) const {
        ScriptError out;
        out.out_of_time = timed_out;
        out.message = timed_out ? std::string("it ran out of its time (a loop that does not end?)") : text_of(value);
        // An error whose text cannot be made has no room to be made in; one that could not be made itself is null.
        if ((out.message.empty() && !JS_IsString(value)) || (JS_IsNull(value) && near_full())) out.message = "it ran out of its memory";
        JSValue stack = JS_GetPropertyStr(context, value, "stack");
        if (!timed_out && JS_IsString(stack)) out.stack = text_of(stack);
        JS_FreeValue(context, stack);
        JS_FreeValue(context, value);
        if (auto places = places_in(out.stack, 1); !places.empty()) out.at = std::move(places.front().at);
        return out;
    }
    ScriptError thrown() const { return thrown(JS_GetException(context)); }

    // The jobs run until none is left: the first that fails is the failure (plain), each reported (full).
    std::expected<void, ScriptError> run_jobs() {
        JSContext* of = nullptr;
        while (true) {
            const int ran = JS_ExecutePendingJob(runtime, &of);
            if (ran == 0) return {};
            if (ran > 0) continue;
            if (language == Language::plain) return std::unexpected(thrown());
            if (report) report(thrown());
            else (void)thrown();
        }
    }

    // A module's evaluation is a promise: rejected is its failure; pending too, where the language alone runs.
    std::expected<void, ScriptError> settled(JSValue promise) {
        if (!JS_IsPromise(promise)) return {};
        const auto state = JS_PromiseState(context, promise);
        if (state == JS_PROMISE_REJECTED) return std::unexpected(thrown(JS_PromiseResult(context, promise)));
        if (state == JS_PROMISE_PENDING && language == Language::plain)
            return std::unexpected(ScriptError{.message = "the module did not finish (it waits on something that never comes)", .at = {}, .stack = {}, .unfinished = true});
        return {};
    }

    void drop(Ref function) {
        if (const auto found = refs.find(static_cast<std::uint32_t>(function)); found != refs.end() && context) {
            JS_FreeValue(context, found->second);
            refs.erase(found);
        }
    }

    std::uint32_t keep(JSValueConst value) {
        const std::uint32_t id = next_ref++;
        refs.emplace(id, JS_DupValue(context, value));
        return id;
    }
};

struct Call::Impl {
    Host::Impl& host;
};

namespace {

Host::Impl& of(JSContext* context) { return *static_cast<Host::Impl*>(JS_GetContextOpaque(context)); }

int interrupt(JSRuntime*, void* opaque) {
    auto* impl = static_cast<Host::Impl*>(opaque);
    if (impl->limits.time.count() == 0 || std::chrono::steady_clock::now() < impl->deadline) return 0;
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

constexpr std::array<std::string_view, 7> suffixes{"", ".ts", ".mts", ".js", ".mjs", "/index.ts", "/index.js"};

bool by_path(std::string_view name) { return name.starts_with("./") || name.starts_with("../") || name.starts_with("/"); }

// The file `name` (by path) is from the file `from`: the first of its forms that is there, else as it is written.
std::string file_of(std::string_view from, std::string_view name, const std::function<bool(const std::string&)>& held) {
    const auto wanted = (name.starts_with("/") ? mcpplibs::os::fs::from_utf8(name) : mcpplibs::os::fs::from_utf8(from).parent_path() / mcpplibs::os::fs::from_utf8(name))
                            .lexically_normal();
    for (const std::string_view suffix : suffixes) {
        const std::string candidate = mcpplibs::os::fs::generic_utf8(wanted) + std::string(suffix);
        std::error_code error;
        if ((held && held(candidate)) || std::filesystem::is_regular_file(mcpplibs::os::fs::extended(mcpplibs::os::fs::from_utf8(candidate)), error)) return candidate;
    }
    return mcpplibs::os::fs::generic_utf8(wanted);
}

// A name by path: its file, from the importing module's directory; a changed one's version in its name; who imports it.
char* normalize(JSContext* context, const char* base, const char* name, void*) {
    Host::Impl& impl = of(context);
    if (!by_path(name)) return js_strdup(context, name);
    std::string_view from = base;
    from = unversioned(from);
    std::string file = file_of(from, name, [&](const std::string& candidate) { return impl.overrides.contains(candidate); });
    impl.importers[file].insert(std::string(from));
    if (const auto version = impl.versions.find(file); version != impl.versions.end() && version->second > 0) file += std::format("#v{}", version->second);
    return js_strdup(context, file.c_str());
}

JSModuleDef* load(JSContext* context, const char* name, void*) {
    Host::Impl& impl = of(context);
    const std::string_view asked = name;
    if (const auto named = impl.named.find(asked); named != impl.named.end()) {
        auto source = named->second();
        if (!source) {
            JS_ThrowReferenceError(context, "%s", impl.modules.refusal(asked).c_str());
            return nullptr;
        }
        return compiled(context, *source, name);
    }
    if (impl.modules.named) {
        if (auto source = impl.modules.named(asked)) {
            if (!*source) {
                JS_ThrowReferenceError(context, "%s", source->error().c_str());
                return nullptr;
            }
            return compiled(context, **source, name);
        }
    }
    const std::string file(unversioned(asked));
    const auto path = mcpplibs::os::fs::from_utf8(file).lexically_normal();
    if (impl.modules.root) {
        const auto inside = path.lexically_relative(*impl.modules.root);
        if (!path.is_absolute() || inside.empty() || *inside.begin() == "..") {
            JS_ThrowReferenceError(context, "%s", impl.modules.refusal(asked).c_str());
            return nullptr;
        }
    }
    std::string code;
    const bool typed = file.ends_with(".ts") || file.ends_with(".mts");
    if (const auto edited = impl.overrides.find(file); edited != impl.overrides.end()) {
        if (typed) {
            auto stripped = compile_source(edited->second, file);
            if (!stripped) {
                JS_ThrowSyntaxError(context, "%s", stripped.error().message.c_str());
                return nullptr;
            }
            code = std::move(*stripped);
        } else {
            code = edited->second;
        }
    } else {
        std::error_code error;
        if (!std::filesystem::is_regular_file(mcpplibs::os::fs::extended(path), error)) {
            JS_ThrowReferenceError(context, "%s", impl.modules.missing(asked).c_str());
            return nullptr;
        }
        if (typed) {
            auto stripped = compile(path);
            if (!stripped) {
                JS_ThrowSyntaxError(context, "%s", stripped.error().message.c_str());
                return nullptr;
            }
            code = std::move(*stripped);
        } else {
            code = mcpplibs::os::fs::read(mcpplibs::os::fs::extended(path)).value_or("");
        }
    }
    impl.loaded.insert(file);
    if (impl.modules.prepared) code = impl.modules.prepared(file, std::move(code));
    return compiled(context, code, name);
}

JSValue to_js(JSContext* context, const Value& value) {
    return std::visit(
        [&](const auto& held) -> JSValue {
            using T = std::remove_cvref_t<decltype(held)>;
            if constexpr (std::same_as<T, std::monostate>) return JS_UNDEFINED;
            else if constexpr (std::same_as<T, bool>) return JS_NewBool(context, held);
            else if constexpr (std::same_as<T, std::int64_t>) return JS_NewInt64(context, held);
            else if constexpr (std::same_as<T, double>) return JS_NewFloat64(context, held);
            else return JS_NewStringLen(context, held.data(), held.size());
        },
        value.held);
}

JSValue native(JSContext* context, JSValueConst, int count, JSValueConst* values, int magic, JSValueConst*) {
    Host::Impl& impl = of(context);
    const int             outer_count = impl.given_count;
    JSValueConst* const   outer_given = impl.given;
    impl.given_count = count;
    impl.given = values;
    Call::Impl held{impl};
    Call       call(held);
    Answer     answer = (*impl.natives[static_cast<std::size_t>(magic)])(call);
    impl.given_count = outer_count;
    impl.given = outer_given;
    if (auto* value = std::get_if<Value>(&answer)) return to_js(context, *value);
    if (auto* failed = std::get_if<std::unexpected<std::string>>(&answer))
        return JS_ThrowPlainError(context, "%.*s", static_cast<int>(failed->error().size()), failed->error().data());
    Pending& pending = std::get<Pending>(answer);
    JSValue resolving[2];
    JSValue promise = JS_NewPromiseCapability(context, resolving);
    if (JS_IsException(promise)) return promise;
    Settle settle;
    settle.of = impl.self.lock();
    settle.resolve = Ref{impl.keep(resolving[0])};
    settle.reject = Ref{impl.keep(resolving[1])};
    JS_FreeValue(context, resolving[0]);
    JS_FreeValue(context, resolving[1]);
    pending.begin(settle);
    return promise;
}

}  // namespace

// On the Web a call takes the engine's own stack too, which a program cannot read, and running out of that ends the
// page. Measured (2026-12-22, Chromium and node, a release program): the deepest recursions — a call, a callback, an
// accessor, JSON nested without end — stay within it at 96 KiB of the program's stack and not at 128. Half the way,
// since a page calls a script from a frame of its own.
std::optional<std::filesystem::path> imported_file(const std::filesystem::path& from, std::string_view specifier) {
    if (!by_path(specifier)) return std::nullopt;
    const auto file = mcpplibs::os::fs::from_utf8(file_of(mcpplibs::os::fs::generic_utf8(from), specifier, {}));
    std::error_code error;
    if (!std::filesystem::is_regular_file(mcpplibs::os::fs::extended(file), error)) return std::nullopt;
    return file;
}

// Elsewhere a thread's own may be 512 KB (macOS), and a script has half. Windows gives a thread 1 MB, and a call of the
// engine takes more of it: a value goes by its address there, a copy at each place one is passed (built unoptimised
// 15.6 KB a script's call, 9.0 on Linux; optimised 1.4 and 1.0).
std::size_t script_stack() noexcept { return (mcpplibs::os::is_emscripten ? 64 : mcpplibs::os::is_windows ? 512 : 256) * 1024; }

std::string ScriptError::text() const { return stack.empty() ? message : std::format("{}\n{}", message, stack); }

std::size_t Call::count() const noexcept { return static_cast<std::size_t>(impl.host.given_count); }
std::string Call::text(std::size_t i) const { return i < count() ? impl.host.text_of(impl.host.given[i]) : std::string("undefined"); }
std::int64_t Call::integer(std::size_t i) const {
    std::int64_t out = 0;
    if (i < count()) (void)JS_ToInt64(impl.host.context, &out, impl.host.given[i]);
    return out;
}
double Call::number(std::size_t i) const {
    double out = 0;
    if (i < count()) (void)JS_ToFloat64(impl.host.context, &out, impl.host.given[i]);
    return out;
}
bool Call::truthy(std::size_t i) const { return i < count() && JS_ToBool(impl.host.context, impl.host.given[i]) > 0; }
bool Call::is_function(std::size_t i) const { return i < count() && JS_IsFunction(impl.host.context, impl.host.given[i]); }
Ref Call::keep(std::size_t i) { return i < count() ? Ref{impl.host.keep(impl.host.given[i])} : Ref::none; }
std::vector<Ref> Call::functions(std::size_t i) {
    std::vector<Ref> out;
    if (i >= count()) return out;
    JSContext* const context = impl.host.context;
    JSValue length = JS_GetPropertyStr(context, impl.host.given[i], "length");
    std::int64_t n = 0;
    (void)JS_ToInt64(context, &n, length);
    JS_FreeValue(context, length);
    for (std::int64_t k = 0; k < n; ++k) {
        JSValue one = JS_GetPropertyUint32(context, impl.host.given[i], static_cast<std::uint32_t>(k));
        out.push_back(Ref{impl.host.keep(one)});
        JS_FreeValue(context, one);
    }
    return out;
}
std::optional<Position> Call::at() {
    auto places = called_from();
    return places.empty() ? std::nullopt : std::optional(std::move(places.front().at));
}
std::vector<CalledAt> Call::called_from() {
    // The engine records a stack where an error is thrown: one thrown and caught here is the call's.
    JSContext* const context = impl.host.context;
    (void)JS_ThrowPlainError(context, "at");
    const ScriptError here = impl.host.thrown();
    return Host::Impl::places_in(here.stack, 64, [&](std::string_view file) { return impl.host.named.contains(file); });
}
Host& Call::host() const noexcept { return *impl.host.host; }

void Settle::operator()(std::expected<std::string, std::string> outcome) const {
    const auto held = std::static_pointer_cast<Host::Impl>(of.lock());
    if (!held || held->dead || !held->runtime) return;
    Host::Impl& impl = *held;
    Host::Impl::Inside inside(held);
    const auto found = impl.refs.find(static_cast<std::uint32_t>(outcome ? resolve : reject));
    if (found == impl.refs.end()) return;  // settled already
    const std::string& text = outcome ? *outcome : outcome.error();
    JSValue argument = JS_NewStringLen(impl.context, text.data(), text.size());
    JSValue settling = JS_DupValue(impl.context, found->second);
    JSValue answered = JS_Call(impl.context, settling, JS_UNDEFINED, 1, &argument);
    JS_FreeValue(impl.context, settling);
    JS_FreeValue(impl.context, answered);
    JS_FreeValue(impl.context, argument);
    impl.drop(resolve);
    impl.drop(reject);
    (void)impl.run_jobs();
}

Host::Host(Language language, Limits limits, Modules modules) : impl_(std::make_shared<Impl>()) {
    Impl& impl = *impl_;
    impl.language = language;
    impl.limits = limits;
    impl.modules = std::move(modules);
    impl.host = this;
    impl.self = impl_;
    impl.runtime = JS_NewRuntime();
    if (limits.memory_bytes) JS_SetMemoryLimit(impl.runtime, limits.memory_bytes);
    if (limits.stack_bytes) JS_SetMaxStackSize(impl.runtime, limits.stack_bytes);
    JS_SetInterruptHandler(impl.runtime, interrupt, &impl);
    JS_SetModuleLoaderFunc(impl.runtime, normalize, load, nullptr);
    if (language == Language::full) {
        impl.context = JS_NewContext(impl.runtime);
    } else {
        // The language alone: no Date (a clock), no WeakRef, no I/O of any kind.
        impl.context = JS_NewContextRaw(impl.runtime);
        JS_AddIntrinsicBaseObjects(impl.context);
        JS_AddIntrinsicEval(impl.context);
        JS_AddIntrinsicRegExpCompiler(impl.context);
        JS_AddIntrinsicRegExp(impl.context);
        JS_AddIntrinsicJSON(impl.context);
        JS_AddIntrinsicProxy(impl.context);
        JS_AddIntrinsicMapSet(impl.context);
        JS_AddIntrinsicTypedArrays(impl.context);
        JS_AddIntrinsicPromise(impl.context);
        JS_AddIntrinsicBigInt(impl.context);
    }
    JS_SetContextOpaque(impl.context, &impl);
}

Host::~Host() {
    impl_->dead = true;
    if (impl_->active == 0) impl_->close();
}

void Host::module(std::string name, std::string source) {
    impl_->named[std::move(name)] = [source = std::move(source)] { return std::optional<std::string>(source); };
}
void Host::module(std::string name, std::function<std::optional<std::string>()> source) { impl_->named[std::move(name)] = std::move(source); }

void Host::add(std::string_view global, std::string_view name, int arity, Native function) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    JSContext* const context = impl.context;
    JSValue object = JS_GetGlobalObject(context);
    if (!global.empty()) {
        const std::string held(global);
        JSValue inner = JS_GetPropertyStr(context, object, held.c_str());
        if (JS_IsUndefined(inner)) {
            inner = JS_NewObject(context);
            JS_SetPropertyStr(context, object, held.c_str(), JS_DupValue(context, inner));
        }
        JS_FreeValue(context, object);
        object = inner;
    }
    impl.natives.push_back(std::make_unique<Native>(std::move(function)));
    const std::string held(name);
    JS_SetPropertyStr(context, object, held.c_str(),
                      JS_NewCFunctionData(context, native, arity, static_cast<int>(impl.natives.size() - 1), 0, nullptr));
    JS_FreeValue(context, object);
}

void Host::on_error(std::function<void(const ScriptError&)> report) { impl_->report = std::move(report); }

std::expected<void, ScriptError> Host::prepare(std::string_view code, std::string_view name) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    const std::string held(code), named(name);
    JSValue value = JS_Eval(impl.context, held.data(), held.size(), named.c_str(), JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(value)) return std::unexpected(impl.thrown());
    JS_FreeValue(impl.context, value);
    return {};
}

std::expected<Module, ScriptError> Host::run(std::string_view code, std::string_view name) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    const std::string held(code), named(name);
    JSValue module = JS_Eval(impl.context, held.data(), held.size(), named.c_str(), JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(module)) return std::unexpected(impl.thrown());
    auto* const definition = static_cast<JSModuleDef*>(JS_VALUE_GET_PTR(module));
    JSValue evaluated = JS_EvalFunction(impl.context, module);
    if (JS_IsException(evaluated)) return std::unexpected(impl.thrown());
    if (auto ran = impl.run_jobs(); !ran) {
        JS_FreeValue(impl.context, evaluated);
        return std::unexpected(std::move(ran.error()));
    }
    auto settled = impl.settled(evaluated);
    JS_FreeValue(impl.context, evaluated);
    if (!settled) return std::unexpected(std::move(settled.error()));
    const std::uint32_t id = impl.next_module++;
    impl.kept_modules.emplace(id, definition);
    return Module{id};
}

std::expected<std::string, ScriptError> Host::evaluate_text(std::string_view code) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    const std::string held(code);
    JSValue value = JS_Eval(impl.context, held.data(), held.size(), "<asked>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(value)) return std::unexpected(impl.thrown());
    std::string out = impl.text_of(value);
    JS_FreeValue(impl.context, value);
    return out;
}

std::expected<std::string, ScriptError> Host::call(Ref function, std::string_view argument, bool json) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    const auto found = impl.refs.find(static_cast<std::uint32_t>(function));
    if (found == impl.refs.end()) return std::unexpected(ScriptError{.message = "the function is gone", .at = {}, .stack = {}});
    JSContext* const context = impl.context;
    const std::string held(argument);
    JSValue given = json ? JS_ParseJSON(context, held.data(), held.size(), "<event>") : JS_NewStringLen(context, held.data(), held.size());
    if (JS_IsException(given)) {  // no JSON (or no room for it): the function is not handed what is not there
        ScriptError failed = impl.thrown();
        if (impl.report) impl.report(failed);
        return std::unexpected(std::move(failed));
    }
    JSValue called = JS_DupValue(context, found->second);  // held for the call: it may release itself
    JSValue answered = JS_Call(context, called, JS_UNDEFINED, 1, &given);
    JS_FreeValue(context, called);
    JS_FreeValue(context, given);
    std::expected<std::string, ScriptError> out;
    if (JS_IsException(answered)) {
        ScriptError failed = impl.thrown();
        if (impl.report) impl.report(failed);
        out = std::unexpected(std::move(failed));
    } else {
        out = JS_IsString(answered) ? impl.text_of(answered) : std::string();
    }
    JS_FreeValue(context, answered);
    (void)impl.run_jobs();
    return out;
}

std::expected<std::string, ScriptError> Host::call_global(std::string_view function, std::span<const std::string_view> arguments) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    JSContext* const context = impl.context;
    JSValue global = JS_GetGlobalObject(context);
    const std::string held(function);
    JSValue callee = JS_GetPropertyStr(context, global, held.c_str());
    JS_FreeValue(context, global);
    std::vector<JSValue> given;
    for (const std::string_view one : arguments) given.push_back(JS_NewStringLen(context, one.data(), one.size()));
    JSValue answered = JS_Call(context, callee, JS_UNDEFINED, static_cast<int>(given.size()), given.data());
    for (JSValue one : given) JS_FreeValue(context, one);
    JS_FreeValue(context, callee);
    if (JS_IsException(answered)) return std::unexpected(impl.thrown());
    std::string out = impl.text_of(answered);
    JS_FreeValue(context, answered);
    return out;
}

std::expected<std::string, ScriptError> Host::call_with_exports(std::string_view function, Module module) {
    Impl& impl = *impl_;
    Impl::Inside inside(impl_);
    JSContext* const context = impl.context;
    const auto found = impl.kept_modules.find(module.id);
    if (found == impl.kept_modules.end()) return std::unexpected(ScriptError{.message = "the module is gone", .at = {}, .stack = {}});
    JSValue global = JS_GetGlobalObject(context);
    const std::string held(function);
    JSValue callee = JS_GetPropertyStr(context, global, held.c_str());
    JS_FreeValue(context, global);
    JSValue exports = JS_GetModuleNamespace(context, found->second);
    JSValue answered = JS_Call(context, callee, JS_UNDEFINED, 1, &exports);
    JS_FreeValue(context, exports);
    JS_FreeValue(context, callee);
    if (JS_IsException(answered)) return std::unexpected(impl.thrown());
    std::string out = impl.text_of(answered);
    JS_FreeValue(context, answered);
    return out;
}

void Host::release(Ref function) { impl_->drop(function); }

void Host::change(const std::filesystem::path& file, std::optional<std::string> text) {
    const std::string name = mcpplibs::os::fs::generic_utf8(file.lexically_normal());
    if (text) impl_->overrides[name] = std::move(*text);
    else impl_->overrides.erase(name);
    ++impl_->versions[name];
}

std::vector<std::filesystem::path> Host::loaded() const {
    std::vector<std::filesystem::path> out;
    for (const auto& file : impl_->loaded) out.push_back(mcpplibs::os::fs::from_utf8(file));
    return out;
}

std::vector<std::filesystem::path> Host::dependents(const std::filesystem::path& file) const {
    std::set<std::string> seen;
    std::vector<std::string> stack{mcpplibs::os::fs::generic_utf8(file.lexically_normal())};
    while (!stack.empty()) {
        const std::string at = std::move(stack.back());
        stack.pop_back();
        if (const auto found = impl_->importers.find(at); found != impl_->importers.end())
            for (const std::string& by : found->second)
                if (seen.insert(by).second) stack.push_back(by);
    }
    std::vector<std::filesystem::path> out;
    for (const auto& one : seen) out.push_back(mcpplibs::os::fs::from_utf8(one));
    return out;
}

std::size_t Host::memory() const {
    JSMemoryUsage usage{};
    JS_ComputeMemoryUsage(impl_->runtime, &usage);
    return usage.memory_used_size > 0 ? static_cast<std::size_t>(usage.memory_used_size) : 0;
}

bool Host::running() const noexcept { return impl_->active > 0; }

}  // namespace mlibs::ts
