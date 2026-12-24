module omui.devtools.page;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.delivery;
import mlibs.version;
import omui.devtools.browser;
import omui.devtools.cdp;
import mlibs.devtools.run;
import mlibs.devtools.size;

namespace omui::devtools::page {

namespace browser = omui::devtools::browser;
namespace cdp = omui::devtools::cdp;
namespace run = mlibs::devtools::run;

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using cdp::json;

namespace {

bool write_file(const fs::path& path, std::string_view bytes) {
    std::error_code error;
    if (path.has_parent_path())
        fs::create_directories(path.parent_path(), error);
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    return static_cast<bool>(out);
}

int failed(std::string_view message) {
    std::cout << "::error::" << message << '\n' << std::flush;
    return 1;
}

double mib(std::uint64_t bytes) {
    return static_cast<double>(bytes) / 1048576.0;
}

std::string last_lines(std::string_view text, std::size_t count) {
    std::vector<std::string_view> lines;
    for (auto part : std::views::split(text, '\n'))
        lines.emplace_back(part.begin(), part.end());
    while (!lines.empty() && lines.back().empty())
        lines.pop_back();
    std::string out;
    for (std::size_t index = lines.size() > count ? lines.size() - count : 0; index < lines.size();
         ++index)
        out += std::string(lines[index]) + "\n";
    return out;
}

// `mcpp ARGS…` at the root within the machine's share, its output shown.
bool mcpp_shown(const fs::path& root, std::vector<std::string> args) {
    const auto done =
        run::program(root, "mcpp", std::move(args),
                     {.shown = true,
                      .variables = {{"MCPP_JOBS", std::to_string(run::share_of_machine())}}});
    return done && done->status == 0;
}

// A page script's String(value), as console.log joins its arguments.
std::string shown(const json& argument) {
    const json& value = cdp::at(argument, "value");
    if (!value.is_null()) {
        if (value.is_string())
            return value.get<std::string>();
        if (value.is_number())
            return cdp::js_number(value.get<double>());
        if (value.is_boolean())
            return value.get<bool>() ? "true" : "false";
        if (value.is_object())
            return "[object Object]";
        return value.dump();
    }
    return cdp::text(cdp::at(argument, "description"));
}

}  // namespace

std::optional<fs::path> newest(std::vector<fs::path> paths) {
    if (paths.empty())
        return std::nullopt;
    // `<version>/bin/<tool>`: by the version.
    const auto version = [](const fs::path& tool) {
        return os::fs::utf8(tool.parent_path().parent_path().filename());
    };
    return *std::ranges::max_element(paths, [&](const fs::path& left, const fs::path& right) {
        return mlibs::version::compare(version(left), version(right)) < 0;
    });
}

std::expected<std::string, std::string>
with_decoded_size(std::string_view page, std::string_view wasm, std::uint64_t size) {
    const std::string key = cdp::q(wasm) + ":";
    std::size_t found = std::string_view::npos, count = 0;
    for (std::size_t at = page.find(key); at != std::string_view::npos;
         at = page.find(key, at + 1)) {
        std::size_t digits = at + key.size();
        while (digits < page.size() && std::isdigit(static_cast<unsigned char>(page[digits])))
            ++digits;
        if (digits == at + key.size())
            continue;
        if (count++ == 0)
            found = at;
    }
    if (count != 1)
        return std::unexpected(
            std::format("page-split: the page states no decoded size for {}", wasm));
    std::size_t digits = found + key.size();
    while (digits < page.size() && std::isdigit(static_cast<unsigned char>(page[digits])))
        ++digits;
    return std::string(page.substr(0, found)) + key + std::to_string(size) +
           std::string(page.substr(digits));
}

int split(const fs::path& root, const Split& asked) {
    const std::vector<std::string>& routes = asked.routes;
    const fs::path& names = asked.names;
    const fs::path packed = asked.page.is_absolute() ? asked.page : root / asked.page;
    const fs::path work = root / "target/page-split";
    const bool require = os::env::get("OMUI_REQUIRE_BROWSER") == "1";
    const auto give_up = [&](std::string_view why) {
        if (require)
            return failed(std::format("page-split: {}", why));
        std::cout << "::notice::page-split: " << why << "; the program stays whole\n";
        return 0;
    };
    std::vector<fs::path> splitters;
    const fs::path home = os::fs::from_utf8(os::env::get("HOME").value_or(""));
    std::error_code error;
    for (const fs::path packages :
         {home / ".mcpp/registry/data/xpkgs/xim-x-emsdk", home / ".xlings/data/xpkgs/xim-x-emsdk"})
        for (const auto& entry : fs::directory_iterator(packages, error))
            if (fs::exists(entry.path() / "bin/wasm-split"))
                splitters.push_back(entry.path() / "bin/wasm-split");
    const auto splitter = newest(splitters);
    if (!splitter)
        return give_up("no wasm-split (Binaryen, from the emsdk mcpp installs)");
    if (!browser::chromium())
        return give_up("no headless Chromium to profile the first screen in");
    const std::string wasm_split = os::fs::utf8(*splitter);
    // What Emscripten's wasm32 output uses: wasm-split must read and write the same features (and
    // none newer, as compact imports, that browsers reject).
    const std::vector<std::string> features{"--enable-bulk-memory",
                                            "--enable-exception-handling",
                                            "--enable-bulk-memory-opt",
                                            "--enable-nontrapping-float-to-int",
                                            "--enable-sign-ext",
                                            "--enable-mutable-globals",
                                            "--enable-multivalue",
                                            "--enable-reference-types",
                                            "--enable-call-indirect-overlong"};
    const auto splitting = [&](std::vector<std::string> args, std::string_view log,
                               std::string_view what) {
        std::vector<std::string> all = features;
        all.insert(all.end(), args.begin(), args.end());
        const auto done = run::program(root, wasm_split, all, {.merged = true});
        write_file(work / log, done ? done->out : done.error());
        if (done && done->status == 0)
            return true;
        std::cout << last_lines(done ? done->out : done.error(), 5);
        failed(std::format("page-split: wasm-split could not {}", what));
        return false;
    };

    fs::remove_all(work, error);
    fs::create_directories(work, error);
    const auto page = mcpplibs::os::fs::read(packed / "index.html");
    if (!page)
        return failed(
            std::format("page-split: {} does not exist", os::fs::utf8(packed / "index.html")));
    static const std::regex named(R"re(var omuiWasm = "([^"]+)";)re");
    std::smatch found;
    if (!std::regex_search(*page, found, named))
        return failed(std::format("page-split: {} names no program (var omuiWasm)",
                                  os::fs::utf8(packed / "index.html")));
    const std::string wasm = found[1].str();
    if (!page->contains("var omuiDeferred = null;"))
        return failed(
            std::format("page-split: {} is split already, or its loader predates the split",
                        os::fs::utf8(packed / "index.html")));
    const std::string whole = os::fs::utf8(work / "whole.wasm"),
                      instrumented = os::fs::utf8(work / "instrumented.wasm");
    fs::copy_file(packed / wasm, work / "whole.wasm", fs::copy_options::overwrite_existing, error);
    if (!splitting({"--instrument", whole, "-o", instrumented}, "instrument.log",
                   "instrument the program"))
        return 1;

    fs::copy(packed, work / "page", fs::copy_options::recursive, error);
    fs::copy_file(work / "instrumented.wasm", work / "page" / wasm,
                  fs::copy_options::overwrite_existing, error);
    const auto edited = with_decoded_size(mcpplibs::os::fs::read(work / "page/index.html").value_or(""), wasm,
                                          fs::file_size(work / "instrumented.wasm", error));
    if (!edited) {
        std::cerr << edited.error() << '\n';
        return 1;
    }
    write_file(work / "page/index.html", *edited);
    // The first screen at each route asked (a site's in each language it speaks: a Chinese home draws with its
    // own face, through code the English one never runs), drawn each way a browser may draw it — a person's has a GPU, and
    // a first screen that ran another device's code would call for the second half before it is here — or as the page
    // chooses by itself, which tries one and falls back on the next: where there is no GPU, and where it refuses the one
    // there is; merged.
    constexpr std::array<std::string_view, 5> renderers{"cpu", "webgl", "webgpu", "none", "refused"};
    std::vector<std::string> merging{"--merge-profiles"};
    for (std::size_t index = 0; index < routes.size(); ++index)
        for (const std::string_view renderer : renderers) {
            const fs::path out = work / std::format("route-{}.{}.profile", index, renderer);
            if (profile({.page = work / "page", .out = out, .route = routes[index], .renderer = std::string(renderer)}) != 0)
                return 1;
            merging.push_back(os::fs::utf8(out));
        }
    merging.insert(merging.end(), {"-o", os::fs::utf8(work / "first-screen.profile")});
    if (!splitting(merging, "merge.log", "merge the profiles"))
        return 1;
    if (!splitting({"--split", "--profile=" + os::fs::utf8(work / "first-screen.profile"),
                    "--export-prefix=%", "--placeholder-namespace=placeholder", whole, "-o1",
                    os::fs::utf8(work / "first.wasm"), "-o2", os::fs::utf8(work / "deferred.wasm")},
                   "split.log", "split the program"))
        return 1;
    if (!mcpp_shown(root, {"run", "omui-gen", "-p", "omui.gen", "--", "dist-toy-split",
                           os::fs::utf8(packed), "--primary", os::fs::utf8(work / "first.wasm"),
                           "--deferred", os::fs::utf8(work / "deferred.wasm"), "--lazy", ""}))
        return 1;
    for (const std::string name : {"whole.wasm", "first.wasm", "deferred.wasm"}) {
        const std::string data = mcpplibs::os::fs::read(work / name).value_or("");
        std::cout << std::format("page-split: {:<14} {:6.2f} MiB, gzip {:5.2f} MiB\n", name,
                                 mib(data.size()), mib(mlibs::delivery::gzip(data, 9).size()));
    }
    // The first half by owner: the functions the first screen ran (the profile, by their index among the program's
    // own functions) named by the release's symbol map — the same program, so its bytes, not an analysis build's.
    if (!names.empty()) {
        std::vector<std::string> printing = features;
        printing.insert(printing.end(), {"--print-profile=" + os::fs::utf8(work / "first-screen.profile"), whole});
        const auto printed = run::program(root, wasm_split, printing, {.merged = false});
        if (!printed || printed->status != 0) return failed("page-split: wasm-split could not print the profile");
        std::string kept;
        bool keeping = false;
        for (const auto line : std::views::split(std::string_view(printed->out), '\n')) {
            const std::string_view text(line.begin(), line.end());
            if (text.starts_with("Keeping functions")) keeping = true;
            else if (text.starts_with("Splitting out functions")) keeping = false;
            else if (keeping && text.starts_with("+ ")) kept += std::format("{}\n", text.substr(2));
        }
        write_file(work / "first.functions", kept);
        if (!mcpp_shown(root, {"run", "omui-gen", "-p", "omui.gen", "--", "size", whole, "--names", os::fs::utf8(names), "--only",
                               os::fs::utf8(work / "first.functions"), "--markdown", os::fs::utf8(work / "first.owners.md"), "--json",
                               os::fs::utf8(work / "first.owners.json")}))
            return 1;
    }
    fs::remove_all(work / "page", error);
    if (asked.budget.empty()) return 0;
    const std::map<std::string, std::uint64_t> measured{{"page.first", fs::file_size(work / "first.wasm", error)},
                                                        {"page.later", fs::file_size(work / "deferred.wasm", error)}};
    const auto over = mlibs::devtools::size::over_budget(measured, os::fs::read(root / asked.budget).value_or(""));
    for (const auto& message : over) std::cout << "::error::page-split: " << message << '\n';
    if (over.empty()) std::cout << std::format("page-split: within {}\n", os::fs::generic_utf8(asked.budget));
    return over.empty() ? 0 : 1;
}

int profile(const Profile& asked) {
    const auto chrome = browser::chromium();
    if (!chrome) {
        std::cerr << "usage: omui-devtools page profile DIR PROFILE [--route R] [--idle MS] (no "
                     "headless Chromium: OMUI_CHROME)\n";
        return 2;
    }
    auto server = cdp::Server::start(cdp::pages(asked.page));
    if (!server) {
        std::cerr << "page-profile: " << server.error() << '\n';
        return 1;
    }
    std::vector<std::string> flags{"--disable-gpu"};
    if (asked.renderer != "cpu" && asked.renderer != "none") flags = {"--enable-unsafe-webgpu", "--enable-unsafe-swiftshader"};
    auto launched = cdp::Browser::launch(*chrome, {.width = 1280, .height = 800, .flags = flags});
    if (!launched) {
        std::cerr << "page-profile: " << launched.error() << '\n';
        return 1;
    }
    auto& page = **launched;
    std::vector<std::string> errors;
    page.on([&](const std::string& method, const json& params) {
        if (method != "Runtime.exceptionThrown")
            return;
        const json& details = cdp::at(params, "exceptionDetails");
        const json& description = cdp::dig(details, "exception", "description");
        errors.push_back(description.is_null() ? cdp::text(cdp::at(details, "text"))
                                               : cdp::text(description));
    });
    const auto fail = [&](std::string message) {
        std::cerr << message << '\n';
        page.close();
        return 1;
    };
    // The instance that carries the profile: the loader's own instantiation.
    if (!page.call("Page.addScriptToEvaluateOnNewDocument", {{"source", R"((() => {
  const keep = (result) => { const instance = result.instance || result; if (instance.exports && instance.exports.__write_profile) window.omuiProfiled = instance; return result; };
  const instantiate = WebAssembly.instantiate, streaming = WebAssembly.instantiateStreaming;
  WebAssembly.instantiate = function (...a) { return instantiate.apply(this, a).then(keep); };
  if (streaming) WebAssembly.instantiateStreaming = function (...a) { return streaming.apply(this, a).then(keep); };
})();)"}}))
        return fail("page-profile: the page did not answer");
    // A browser that gives a page little gives it no storage either (a private window's, Safari's).
    if (asked.renderer == "none" &&
        !page.call("Page.addScriptToEvaluateOnNewDocument",
                   {{"source", "if (navigator.storage) navigator.storage.getDirectory = () => Promise.reject(new DOMException('none here', 'UnknownError'));"}}))
        return fail("page-profile: the page did not answer");
    if (const auto navigated =
            page.call("Page.navigate",
                      {{"url", (*server)->url() + "index.html" +
                                   (asked.renderer == "none" || asked.renderer == "refused" ? "" : "?renderer=" + asked.renderer) +
                                   (asked.route.empty() ? "" : "#" + asked.route)}});
        !navigated)
        return fail("page-profile: " + navigated.error());
    bool presented = false;
    for (int attempt = 0; attempt < 600 && !presented; ++attempt) {
        const auto seen = page.value("!!(window.omuiProfiled && window.omuiReady)");
        if (!seen)
            return fail("page-profile: " + seen.error());
        presented = cdp::truthy(*seen);
        if (!presented)
            page.pump(std::chrono::milliseconds(100));
    }
    if (!presented)
        return fail(
            std::format("page-profile: the instrumented page never presented its first frame{}",
                        errors.empty() ? "" : ": " + errors.front()));
    const auto mouse = [&](std::string type, double x, double y, json extra = json::object()) {
        json params = {{"type", std::move(type)}, {"x", x}, {"y", y}};
        params.update(extra);
        return page.call("Input.dispatchMouseEvent", std::move(params)).has_value();
    };
    bool answering = true;
    // The pointer across the first screen, slowly: hover states, Mui turning to it.
    for (int step = 0; step <= 24 && answering; ++step) {
        answering = mouse("mouseMoved", 80 + step * 46, 120 + (step % 6) * 100);
        page.pump(std::chrono::milliseconds(60));
    }
    page.pump(std::chrono::milliseconds(1200));
    // Down the page to its end, a wheel's notch at a time, and back up.
    for (int notch = 0; notch < 40 && answering; ++notch) {
        answering = mouse("mouseWheel", 640, 400, {{"deltaX", 0}, {"deltaY", 240}});
        page.pump(std::chrono::milliseconds(80));
    }
    page.pump(std::chrono::milliseconds(1000));
    for (int notch = 0; notch < 40 && answering; ++notch) {
        answering = mouse("mouseWheel", 640, 400, {{"deltaX", 0}, {"deltaY", -240}});
        page.pump(std::chrono::milliseconds(50));
    }
    page.pump(std::chrono::milliseconds(asked.idle_ms));
    const auto encoded = page.value(R"((() => {
  const exports = window.omuiProfiled.exports;
  const memory = Object.values(exports).find((v) => v instanceof WebAssembly.Memory);
  const pages = 64, at = memory.grow(pages) * 65536;
  const length = exports.__write_profile(at, pages * 65536);
  const bytes = new Uint8Array(memory.buffer, at, length);
  let text = ''; for (const byte of bytes) text += String.fromCharCode(byte);
  return btoa(text);
})())");
    page.close();
    (*server)->close();
    if (!encoded) {
        std::cerr << "page-profile: " << encoded.error() << '\n';
        return 1;
    }
    if (!cdp::truthy(*encoded)) {
        std::cerr << "page-profile: no profile written\n";
        return 1;
    }
    const std::string bytes = cdp::from_base64(cdp::text(*encoded));
    write_file(asked.out, bytes);
    std::cout << std::format("page-profile: {} bytes, drawn by {}{}{}\n", bytes.size(), asked.renderer,
                             asked.route.empty() ? "" : " (route " + asked.route + ")",
                             errors.empty() ? ""
                                            : std::format("; {} page exception(s): {}",
                                                          errors.size(), errors.front()));
    return errors.empty() ? 0 : 1;
}

int drive(const Drive& asked) {
    const auto chrome = browser::chromium();
    if (!chrome) {
        std::cerr << "usage: omui-devtools page drive URL OUT.png [SECONDS] [WIDTH] [HEIGHT] "
                     "[SCRIPT] (no headless Chromium: OMUI_CHROME)\n";
        return 2;
    }
    // --flag instead of the default --disable-gpu: a page on this machine's GPU, e.g.
    // --flag=--enable-unsafe-webgpu
    // --flag=--enable-features=Vulkan --flag=--use-angle=vulkan --flag=--ignore-gpu-blocklist.
    const std::vector<std::string> flags =
        asked.flags.empty() ? std::vector<std::string>{"--disable-gpu"} : asked.flags;
    auto launched =
        cdp::Browser::launch(*chrome,
                             {.width = asked.width, .height = asked.height, .flags = flags});
    if (!launched) {
        std::cerr << "omui-devtools page drive: " << launched.error() << '\n';
        return 1;
    }
    auto& page = **launched;
    // A built page's directory: served as Pages serves it. A route's directory of a built site (oweb site.build: the
    // site's routes table above it) is served with its site, so what the page finds from its site's top (the
    // engine's files) is there.
    std::string url = asked.url;
    std::unique_ptr<cdp::Server> served;
    if (std::error_code error; fs::is_directory(mcpplibs::os::fs::from_utf8(asked.url), error)) {
        const fs::path page_dir = fs::absolute(mcpplibs::os::fs::from_utf8(asked.url), error).lexically_normal();
        fs::path top = page_dir;
        for (fs::path up = page_dir; up.has_relative_path(); up = up.parent_path())
            if (fs::exists(up / "site.routes.xdef.json", error)) {
                top = up;
                break;
            }
        auto server = cdp::Server::start(cdp::pages(top));
        if (!server) {
            std::cerr << "omui-devtools page drive: " << server.error() << '\n';
            return 1;
        }
        served = std::move(*server);
        std::string route = mcpplibs::os::fs::generic_utf8(page_dir.lexically_relative(top));
        if (route == ".") route.clear();
        url = served->url() + route + (route.empty() ? "" : "/") + "index.html";
    }
    std::vector<std::string> logs;
    page.on([&](const std::string& method, const json& params) {
        if (method == "Runtime.consoleAPICalled") {
            std::string line = cdp::text(cdp::at(params, "type")) + " ";
            bool first = true;
            for (const auto& argument : cdp::at(params, "args")) {
                line += (first ? "" : " ") + shown(argument);
                first = false;
            }
            logs.push_back(std::move(line));
        }
        if (method == "Runtime.exceptionThrown")
            logs.push_back("EXC " +
                           cdp::stringify(cdp::at(params, "exceptionDetails")).substr(0, 300));
    });
    static_cast<void>(page.call("Runtime.enable"));
    static_cast<void>(page.call("Emulation.setDeviceMetricsOverride", {{"width", asked.width},
                                                                       {"height", asked.height},
                                                                       {"deviceScaleFactor", 1},
                                                                       {"mobile", false}}));
    if (asked.no_script) static_cast<void>(page.call("Emulation.setScriptExecutionDisabled", {{"value", true}}));
    static_cast<void>(page.call("Page.navigate", {{"url", url}}));
    page.pump(std::chrono::milliseconds(static_cast<long long>(asked.seconds * 1000)));
    // --click X,Y: a person's click there first (trusted, as DevTools gives it): what lets a page
    // start its sound.
    if (asked.click) {
        for (const std::string type : {"mousePressed", "mouseReleased"})
            static_cast<void>(page.call("Input.dispatchMouseEvent", {{"type", type},
                                                                     {"x", asked.click->first},
                                                                     {"y", asked.click->second},
                                                                     {"button", "left"},
                                                                     {"clickCount", 1}}));
        page.pump(std::chrono::milliseconds(1500));
    }
    if (!asked.script.empty()) {
        const auto answer = page.call("Runtime.evaluate", {{"expression", asked.script},
                                                           {"awaitPromise", true},
                                                           {"returnByValue", true}});
        if (answer) {
            const json& value = cdp::dig(*answer, "result", "result", "value");
            logs.push_back("EVAL " +
                           cdp::stringify(value.is_null() ? cdp::at(*answer, "result") : value)
                               .substr(0, 2000));
        }
        page.pump(std::chrono::milliseconds(3000));
    }
    const auto shot = page.call("Page.captureScreenshot", {{"format", "png"}});
    if (shot)
        cdp::write_base64(asked.out, cdp::text(cdp::dig(*shot, "result", "data")));
    for (std::size_t index = 0; index < logs.size(); ++index)
        std::cout << (index ? "\n" : "") << logs[index];
    std::cout << '\n';
    page.close();
    if (served) served->close();
    return 0;
}

}  // namespace omui::devtools::page
