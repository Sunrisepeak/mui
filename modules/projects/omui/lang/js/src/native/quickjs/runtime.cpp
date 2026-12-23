// The `openmui` module's native half (`__omui`), on a script host of mlibs.ts
// (the whole language). Everything here runs on the script thread: the engine
// is single-threaded. The JavaScript functions the runtime may call later
// (handlers, verbs, watches) are kept by the host; what reaches the runtime is
// their number.
module omui.lang.js;

import std;
import mcpplibs.os;
import nlohmann.json;
import omui.abi;
import omui.lang;
import omui.lang.ts;
import mlibs.ts;
import :prelude;
import :natives;

namespace omui::lang::js {

using mlibs::ts::Answer;
using mlibs::ts::Call;
using mlibs::ts::Ref;

struct Script::Impl final : Engine {
    Session&                                    session;
    std::unique_ptr<mlibs::ts::Host>            js;
    std::function<void(std::string_view)>       errors = [](std::string_view m) { std::println(std::cerr, "openmui js: {}", m); };
    std::string                                 module_source;  // the prelude and a builder per component
    Natives                                     natives{session, *this};  // `__omui`'s table, its state (signals, watches, views' handlers)
    std::shared_ptr<bool>                       alive = natives.alive;  // false once the script is destroyed
    // The text an edit gives a file instead of the file's (hot reload, Live Design), for where elements were built; the
    // host holds the same. On the script thread.
    std::map<std::string, std::string>          overrides;
    std::map<std::string, std::string>          ran;  // each script's text as it last ran (keep_built_at: where its elements were built)

    explicit Impl(Session& s) : session(s) {
        // The text that ran for a file: a script's (its JavaScript keeps the TypeScript's places), an edited module's, the file's.
        natives.text_of = [this](std::string_view file) -> std::optional<std::string> {
            if (const auto it = ran.find(std::string(file)); it != ran.end()) return it->second;
            if (const auto it = overrides.find(std::string(file)); it != overrides.end()) return it->second;
            if (auto read = mcpplibs::os::fs::read(mcpplibs::os::fs::from_utf8(file))) return std::move(*read);
            return std::nullopt;
        };
    }

    void release(int id) override {
        if (js) js->release(Ref(static_cast<std::uint32_t>(id)));
    }

    // Calls a kept function with one argument (a JSON text, parsed or as a
    // string); answers its result as text (JSON.stringify'd by the prelude for
    // verbs), or nothing when it threw.
    std::optional<std::string> call(int id, std::string_view arg, bool parse) override {
        if (!js) return std::nullopt;
        auto out = js->call(Ref(static_cast<std::uint32_t>(id)), arg, parse);
        if (!out) return std::nullopt;
        return std::move(*out);
    }
};

namespace {

// What a native answers from a result of the table's.
// One template, not three overloads: choosing among overloads makes libc++ try converting a Result<void> into a
// Result<std::string>, which is a hard error there (std::string's constructor from a `const void&`).
template <class T>
Answer answer(const Result<T>& r) {
    if (!r) return std::unexpected(r.error().text());
    if constexpr (std::is_void_v<T>) return mlibs::ts::Value();
    else if constexpr (std::is_same_v<T, std::string>) return mlibs::ts::Value(*r);
    else return mlibs::ts::Value(static_cast<std::int64_t>(*r));
}

Answer text_value(std::string s) { return mlibs::ts::Value(std::move(s)); }

int number_of(Ref kept) { return static_cast<int>(kept); }

// ── __omui: the table's (natives.cpp) ──

void add_natives(Script::Impl& s) {
    mlibs::ts::Host& js = *s.js;
    Natives& natives = s.natives;
    const auto add = [&](std::string_view name, int arity, mlibs::ts::Native fn) { js.add("__omui", name, arity, std::move(fn)); };
    add("signalCreate", 2, [&](Call& c) { return answer(natives.signal_create(c.text(0), c.count() > 1 ? c.text(1) : std::string())); });
    add("signalGet", 1, [&](Call& c) { return text_value(natives.signal_get(c.integer(0))); });
    add("signalSet", 2, [&](Call& c) -> Answer {
        natives.signal_set(c.integer(0), c.text(1));
        return mlibs::ts::Value();
    });
    add("signalWatch", 2, [&](Call& c) -> Answer {
        if (!c.is_function(1)) return std::unexpected(std::string("watch(fn)"));
        natives.signal_watch(c.integer(0), number_of(c.keep(1)));
        return mlibs::ts::Value();
    });
    add("catalog", 0, [&](Call&) { return text_value(natives.catalog()); });
    add("mount", 3, [&](Call& c) {
        std::vector<int> handlers;
        for (const Ref one : c.functions(2)) handlers.push_back(number_of(one));
        return answer(natives.mount(c.text(0), c.text(1), std::move(handlers)));
    });
    add("unmount", 1, [&](Call& c) { return answer(natives.unmount(c.text(0))); });
    add("document", 1, [&](Call& c) { return answer(natives.document(c.text(0))); });
    add("verb", 3, [&](Call& c) { return answer(natives.verb(c.text(0), c.text(1), number_of(c.keep(2)))); });
    add("task", 1, [&](Call& c) { return answer(natives.task(c.text(0))); });
    add("invoke", 2, [&](Call& c) { return answer(natives.invoke(c.text(0), c.text(1))); });
    add("act", 1, [&](Call& c) { return answer(natives.act(c.text(0))); });
    add("snapshot", 1, [&](Call& c) { return answer(natives.snapshot(c.text(0))); });
    add("find", 1, [&](Call& c) { return answer(natives.find(c.text(0))); });
    add("get", 2, [&](Call& c) { return answer(natives.get(c.integer(0), c.text(1))); });
    add("set", 2, [&](Call& c) { return answer(natives.set(c.integer(0), c.text(1))); });
    add("rows", 1, [&](Call& c) { return answer(natives.rows(c.text(0))); });
    add("splice", 4, [&](Call& c) { return answer(natives.splice(c.text(0), c.integer(1), c.integer(2), c.text(3))); });
    add("log", 1, [](Call& c) -> Answer {
        std::println(std::cerr, "js: {}", c.text(0));
        return mlibs::ts::Value();
    });
    add("nativeCall", 3, [&](Call& c) { return answer(natives.native_call(c.text(0), c.text(1), c.text(2))); });
    // An `async` one: a promise of its result as JSON text. It runs on a worker thread; the promise settles on the
    // script thread, and its jobs run then.
    add("nativeAsync", 3, [&](Call& c) -> Answer {
        return mlibs::ts::Pending{[&, module = c.text(0), function = c.text(1), arguments = c.text(2)](mlibs::ts::Settle settle) {
            natives.native_async(module, function, arguments, [settle](Result<std::string> r) {
                if (r) settle(*r);
                else settle(std::unexpected(r.error().text()));
            });
        }};
    });
    add("theme", 1, [&](Call& c) { return answer(natives.theme(c.text(0))); });
    add("themes", 0, [&](Call&) { return text_value(natives.themes()); });
    // Whether the elements it builds carry where they were built (development mode).
    add("keepsBuiltAt", 0, [&](Call&) -> Answer { return mlibs::ts::Value(natives.keep_built_at); });
    add("copy", 1, [&](Call& c) { return answer(natives.copy(c.text(0))); });
    add("linkAgent", 0, [&](Call&) { return answer(natives.link_agent()); });
    add("agentLink", 0, [&](Call&) { return answer(natives.agent_link()); });
}

// Its modules: "openmui" (registered), "openmui:native/<name>" (made when asked) and the program's own files by path.
mlibs::ts::Modules modules_of(Session& session) {
    const auto missing = [](std::string_view name) {
        return std::format("no module `{}` (scripts import \"openmui\", \"openmui:native/<name>\" and their own files by path)", name);
    };
    return {.root = std::nullopt,
            .refusal = missing,
            .missing = missing,
            .named = [&session](std::string_view name) -> std::optional<std::expected<std::string, std::string>> {
                constexpr std::string_view native = "openmui:native/";
                if (!name.starts_with(native)) return std::nullopt;
                auto source = native_module(session, name.substr(native.size()));
                if (!source)
                    return std::unexpected(std::format("no native module `{}` (the program registers its native modules before scripts run)", name.substr(native.size())));
                return std::move(*source);
            }};
}

}  // namespace

Script::Script(Session& session) : impl_(std::make_shared<Impl>(session)) {
    Impl* s = impl_.get();
    session.host().script([s] {
        // The whole language, as long as it takes, in what memory there is: an application's own scripts.
        s->js = std::make_unique<mlibs::ts::Host>(mlibs::ts::Language::full, mlibs::ts::Limits{.time = {}, .memory_bytes = 0, .stack_bytes = 0}, modules_of(s->session));
        s->js->on_error([s](const mlibs::ts::ScriptError& error) { s->errors(error.text()); });
        add_natives(*s);
        // The module: the prelude, and a builder for every registered component.
        s->module_source = openmui_module(s->session);
        s->js->module("openmui", s->module_source);
    });
}

// Safe while it loads: its JavaScript on the script thread's stack (a run
// waiting on this thread for the runtime) finishes before the context goes;
// the runs still queued, an async native's answer and what the runtime calls
// later find it gone.
Script::~Script() {
    Impl* s = impl_.get();
    s->session.host().retire([s] {
        *s->alive = false;
        if (s->js && s->js->running()) return false;
        s->js.reset();
        return true;
    });
}

void Script::on_error(std::function<void(std::string_view)> fn) { impl_->errors = std::move(fn); }

bool let_page_run() {
    std::this_thread::sleep_for(std::chrono::microseconds(100));
    return true;
}

bool page_settled() { return true; }

namespace {

Error gone() { return Error{abi::OMUI_ERROR_REFUSED, "the script is gone"}; }

Result<void> run_module(Script::Impl& s, const std::string& code, const std::string& name) {
    if (!*s.alive || !s.js) return std::unexpected(gone());
    if (s.natives.keep_built_at) s.ran[name.substr(0, name.find('#'))] = code;
    if (auto ran = s.js->run(code, name); !ran) return std::unexpected(Error{abi::OMUI_ERROR_INVALID_ARGUMENT, ran.error().text()});
    return {};
}

}  // namespace

std::future<Result<void>> Script::run(std::string code, std::string name) {
    auto done = std::make_shared<std::promise<Result<void>>>();
    auto future = done->get_future();
    // The script's state is shared with the run queued: one queued when the
    // script is destroyed finds it gone, not freed.
    std::shared_ptr<Impl> s = impl_;
    s->session.host().post([s, done, code = std::move(code), name = std::move(name)] { done->set_value(run_module(*s, code, name)); });
    return future;
}

namespace {

// A reload, on the script thread.
Result<void> reload_module(Script::Impl& s, const std::string& code, const std::string& name) {
    if (!*s.alive) return std::unexpected(gone());
    s.natives.reload();  // the run's signals found again in order, its watches let go
    // A module of the same name is cached: the new text gets a name of its own.
    static int generation = 0;
    return run_module(s, code, std::format("{}#{}", name, ++generation));
}

}  // namespace

std::future<Result<void>> Script::reload(std::string code, std::string name) {
    auto done = std::make_shared<std::promise<Result<void>>>();
    auto future = done->get_future();
    std::shared_ptr<Impl> s = impl_;
    s->session.host().post([s, done, code = std::move(code), name = std::move(name)] { done->set_value(reload_module(*s, code, name)); });
    return future;
}

void Script::module_changed(const std::filesystem::path& file, std::optional<std::string> text) {
    std::shared_ptr<Impl> s = impl_;
    const std::string name = mcpplibs::os::fs::generic_utf8(file.lexically_normal());
    s->session.host().script([&] {
        if (text)
            s->overrides[name] = *text;
        else
            s->overrides.erase(name);
        if (s->js) s->js->change(file, std::move(text));
    });
}

std::vector<std::filesystem::path> Script::modules() const {
    std::shared_ptr<Impl> s = impl_;
    return s->session.host().script([&] { return s->js ? s->js->loaded() : std::vector<std::filesystem::path>{}; });
}

void Script::keep_built_at(bool on) {
    std::shared_ptr<Impl> s = impl_;
    s->session.host().script([&] { s->natives.keep_built_at = on; });
}

Result<void> Script::reload_now(std::string code, std::string name) {
    std::shared_ptr<Impl> s = impl_;
    return s->session.host().script([&]() -> Result<void> {
        // Asked while its last run waits on the runtime's thread (a mount, a verb), this runs nested in that
        // run: a module evaluated inside another's evaluation is what QuickJS cannot do. Refused; asked again
        // once the run is done, it runs.
        if (s->js && s->js->running())
            return std::unexpected(Error{abi::OMUI_ERROR_REFUSED, "the script is still running (its last run waits on the application); try again when it is done"});
        return reload_module(*s, code, name);
    });
}

}  // namespace omui::lang::js
