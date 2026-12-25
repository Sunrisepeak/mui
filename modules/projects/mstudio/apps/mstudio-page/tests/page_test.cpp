// The workbench's page as a person's browser and an agent have it: the packed page served to a headless Chromium. An
// agent that knows nothing finds what is there by the page's own endpoint (window.omui), edits the first document, and
// reads that it is saved; the page is loaded again and what was saved is there — the document, the layout, the book of
// facts; one loaded again in the middle of a write has each file whole, as it was or as it was made.
//
//     mcpp pack -p modules/projects/mstudio/apps/mstudio-page --target wasm32-emscripten --profile web --pkg-format dist-toy
//     MSTUDIO_PAGE=<the packed directory> mcpp test -p modules/projects/mstudio/apps/mstudio-page
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.image;
import omui.devtools.browser;
import omui.devtools.cdp;

using namespace mcpplibs::mtest;
namespace cdp = omui::devtools::cdp;
using cdp::json;

namespace {

// The page open in a browser of its own profile, its errors kept.
struct Page {
    std::unique_ptr<cdp::Server> server;
    std::unique_ptr<cdp::Browser> browser;
    std::shared_ptr<std::vector<std::string>> thrown = std::make_shared<std::vector<std::string>>();

    // Loaded (again): until the workbench answers. How long that took; or none within a minute.
    std::optional<std::chrono::milliseconds> load(bool again = false) {
        const auto began = std::chrono::steady_clock::now();
        const auto sent = again ? browser->call("Page.reload") : browser->call("Page.navigate", {{"url", server->url()}});
        if (!sent) return std::nullopt;
        while (std::chrono::steady_clock::now() - began < std::chrono::seconds(60)) {
            const auto there = browser->value("(async () => { try { return !!window.omui && (await window.omui.request({ op: 'workbench.saved' })).exitCode === 0; } catch { return false; } })()");
            if (there && cdp::truthy(*there)) return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began);
            browser->pump(std::chrono::milliseconds(20));
        }
        return std::nullopt;
    }
    // A request as an agent sends it: its whole answer.
    json ask(const json& request) {
        const auto said = browser->value(std::format("window.omui.request({})", request.dump()));
        return said ? *said : json{{"exitCode", -1}, {"errors", {said.error()}}};
    }
    json data(const json& request) { return cdp::at(ask(request), "data"); }
    // Until nothing is left to save.
    bool saved() {
        for (int turn = 0; turn < 200; ++turn) {
            if (cdp::number(cdp::at(data({{"op", "workbench.saved"}}), "unsaved")) == 0) return true;
            browser->pump(std::chrono::milliseconds(50));
        }
        return false;
    }
};

std::optional<std::filesystem::path> packed() {
    const auto directory = mcpplibs::os::env::get("MSTUDIO_PAGE");
    if (!directory || directory->empty()) return std::nullopt;
    return mcpplibs::os::fs::from_utf8(*directory);
}

// `presents`: the switches with which a headless Chromium shows what WebGPU draws on a canvas (without them it loses the
// device, or shows nothing: omui-devtools check browser does the same).
Page opened(const std::filesystem::path& directory, bool presents = false) {
    Page page;
    auto server = cdp::Server::start(cdp::pages(directory));
    expect(fatal(server.has_value())) << (server ? "" : server.error());
    page.server = std::move(*server);
    const auto chrome = omui::devtools::browser::chromium();
    expect(fatal(chrome.has_value())) << "no Chromium here (OMUI_CHROME, or one on PATH)";
    std::vector<std::string> flags{"--enable-unsafe-webgpu", "--enable-unsafe-swiftshader"};
    if (presents) flags.insert(flags.end(), {"--enable-features=Vulkan", "--use-vulkan=swiftshader", "--use-angle=vulkan"});
    auto browser = cdp::Browser::launch(*chrome, {.flags = flags});
    expect(fatal(browser.has_value())) << (browser ? "" : browser.error());
    page.browser = std::move(*browser);
    page.browser->on([thrown = page.thrown](const std::string& method, const json& params) {
        if (method == "Runtime.exceptionThrown") thrown->push_back(cdp::stringify(cdp::at(params, "exceptionDetails")));
    });
    return page;
}

constexpr std::string_view ball = "welcome/objects/ball";
json fill(std::string_view colour) { return {{"op", "document.set"}, {"node", ball}, {"property", "fill"}, {"value", colour}}; }

}  // namespace

UTest cases{"mstudio.page", [] {
    "an agent finds what the page has, edits its first document and saves; loaded again, what was saved is there"_test = [] {
        const auto directory = packed();
        if (!directory) return void(skip("MSTUDIO_PAGE names no packed page"));
        Page page = opened(*directory);
        const auto cold = page.load();
        expect(fatal(cold.has_value())) << "the workbench did not open within a minute: " << (page.thrown->empty() ? "" : page.thrown->front());
        metric("cold start", static_cast<double>(cold->count()), "ms");
        // Cold: what is here, by the endpoint alone.
        const json subjects = page.data({{"op", "subjects"}});
        for (const std::string_view subject : {"workbench", "document", "timeline", "machine", "rig", "asset", "vector", "ui"}) expect(subjects.dump().contains(std::format("\"{}\"", subject))) << subject << " in " << subjects.dump();
        const json tree = page.data({{"op", "tree"}, {"subject", "document"}});
        expect(tree.dump().contains("welcome")) << tree.dump();
        // The designers come with the page; one opened runs its plugin in it, and its operations answer.
        const std::string editors = page.data({{"op", "workbench.editors"}}).dump();
        for (const std::string_view editor : {"animation-timeline", "machine-designer", "skeleton-designer", "vector-tools"}) expect(editors.contains(editor)) << editor << " in " << editors;
        expect(cdp::number(cdp::at(page.ask({{"op", "workbench.area.open"}, {"editor", "vector-tools"}, {"beside", "canvas"}}), "exitCode")) == 0);
        const std::string plugin = page.data({{"op", "workbench.plugin.describe"}, {"name", "vector.tools"}}).dump();
        expect(plugin.contains("\"active\"")) << plugin;
        // An edit, and a layout arranged; saved.
        const json edited = page.ask(fill("#2266ff"));
        expect(cdp::number(cdp::at(edited, "exitCode")) == 0) << edited.dump();
        expect(cdp::number(cdp::at(page.ask({{"op", "workbench.area.open"}, {"editor", "history"}, {"side", "right"}}), "exitCode")) == 0);
        page.browser->pump(std::chrono::seconds(1));  // the layout rests
        expect(cdp::text(cdp::at(page.data({{"op", "workbench.save"}}), "where")) == "opfs");
        expect(page.saved());
        const auto again = page.load(true);
        expect(fatal(again.has_value()));
        metric("reload", static_cast<double>(again->count()), "ms");
        const std::string properties = page.data({{"op", "props"}, {"subject", "document"}, {"at", ball}}).dump();
        expect(properties.contains("#2266ff")) << "the edit: " << properties;
        expect(page.data({{"op", "workbench.layout.get"}}).dump().contains("\"history\"")) << "the layout as arranged";
        expect(page.data({{"op", "log"}, {"limit", 50}}).dump().contains("document.set")) << "the book of facts goes on";
        expect(page.thrown->empty()) << (page.thrown->empty() ? "" : page.thrown->front());
    };

    "the first picture is up and the program's second half is still on its way: what is pressed and asked waits, and nothing of it is lost"_test = [] {
        const auto directory = packed();
        if (!directory) return void(skip("MSTUDIO_PAGE names no packed page"));
        // Each way a browser may draw it: a person's has a GPU, whose device is code of its own; and as the page chooses.
        for (const auto& [renderer, texts] : {std::pair{"", ""}, std::pair{"cpu", ""}, std::pair{"webgl", "essl"}, std::pair{"webgpu", "wgsl"}}) {
            const bool webgpu = std::string_view(renderer) == "webgpu";
            Page page = opened(*directory, webgpu);
            // The second half held back until the test lets it in.
            expect(fatal(page.browser->call("Page.addScriptToEvaluateOnNewDocument", {{"source", R"((() => {
                const own = window.fetch; window.letIn = null;
                const wait = new Promise((resolve) => { window.letIn = resolve; });
                window.fetch = (url, ...rest) => String(url).includes('.deferred.wasm') ? wait.then(() => own(url, ...rest)) : own(url, ...rest);
            })())"}}).has_value()));
            expect(fatal(page.browser->call("Page.navigate", {{"url", page.server->url() + (*renderer ? std::format("?renderer={}", renderer) : "")}}).has_value()));
            const auto until = [&](std::string_view holds) {
                for (int turn = 0; turn < 600; ++turn) {
                    if (const auto now = page.browser->value(holds); now && cdp::truthy(*now)) return true;
                    page.browser->pump(std::chrono::milliseconds(50));
                }
                return false;
            };
            expect(fatal(until("window.omuiReady === true"))) << renderer << ": the first screen, by the first half alone: " << (page.thrown->empty() ? "" : page.thrown->front());
            expect(cdp::truthy(page.browser->value("document.body.innerText.includes('Find a command')").value_or(json(false)))) << renderer << ": the workbench, not a word that it is being opened";
            if (webgpu && !cdp::truthy(page.browser->value("navigator.gpu ? navigator.gpu.requestAdapter().then((adapter) => adapter !== null) : false").value_or(json(false)))) {
                std::println("this browser has no WebGPU that shows a canvas: the page's other ways were checked");
                continue;
            }
            if (*texts) expect(cdp::truthy(page.browser->value(std::format("'{}' in window.omuiApartState", texts)).value_or(json(false)))) << renderer << " draws it";
            if (!cdp::truthy(page.browser->value("typeof window.omuiHeld === 'function'").value_or(json(false)))) return void(skip("a page that is not split"));
            // The document on the canvas is drawn too: its ball is among what is shown.
            bool presented = true;
            std::size_t ball = 0;
            std::string seen;  // the last picture, a character for each 32 by 32 pixels by how light it is there
            const auto count = [&](const auto& wanted) {
                const auto held = page.browser->call("Page.captureScreenshot");
                expect(fatal(held.has_value()));
                const std::string png = cdp::from_base64(cdp::text(cdp::dig(*held, "result", "data")));
                const auto shown = mlibs::image::decode_png({reinterpret_cast<const std::uint8_t*>(png.data()), png.size()});
                expect(fatal(shown.has_value())) << (shown ? "" : shown.error());
                seen.clear();
                for (int row = 16; row < shown->height; row += 32, seen += '\n')
                    for (int column = 16; column < shown->width; column += 32) seen += " .:-=+*#%@"[shown->row(row)[static_cast<std::size_t>(column) * 4 + 1] * 9 / 255];
                std::size_t found = 0;
                for (int row = 0; row < shown->height; ++row)
                    for (int column = 0; column < shown->width; ++column) found += wanted(shown->row(row).data() + column * 4) ? 1u : 0u;
                return found;
            };
            const auto until_shown = std::chrono::steady_clock::now() + std::chrono::seconds(60);  // (a device drawn by a processor of four cores)
            for (int turn = 0; ball <= 500 && std::chrono::steady_clock::now() < until_shown; ++turn) {
                page.browser->pump(std::chrono::milliseconds(turn == 0 ? 0 : 500));
                ball = count([](const std::uint8_t* pixel) { return pixel[0] > 240 && pixel[1] > 110 && pixel[1] < 135 && pixel[2] < 80; });
            }
            // Not there on WebGPU: whether this browser shows any canvas WebGPU draws. Some headless ones do not, and what
            // omui.host.web draws is compared offscreen for them (omui-devtools check browser). One plain colour, asked of
            // the same page: shown, the workbench was not drawn; not shown either, the picture is the one check left out.
            if (webgpu && ball <= 500) {
                const std::string workbench = seen;
                (void)page.browser->value(R"((async () => {
                    const canvas = Object.assign(document.createElement('canvas'), { id: 'plain', width: 200, height: 200, style: 'position:fixed;left:0;top:0;width:200px;height:200px;z-index:2147483647' });
                    document.body.append(canvas);
                    const device = await (await navigator.gpu.requestAdapter()).requestDevice(), context = canvas.getContext('webgpu');
                    context.configure({ device, format: navigator.gpu.getPreferredCanvasFormat(), alphaMode: 'opaque' });
                    const draw = () => {
                        if (!canvas.isConnected) return;
                        const commands = device.createCommandEncoder();
                        commands.beginRenderPass({ colorAttachments: [{ view: context.getCurrentTexture().createView(), clearValue: { r: 1, g: 0, b: 1, a: 1 }, loadOp: 'clear', storeOp: 'store' }] }).end();
                        device.queue.submit([commands.finish()]);
                        requestAnimationFrame(draw);
                    };
                    requestAnimationFrame(draw);
                    return true;
                })())");
                std::size_t plain = 0;
                for (int turn = 0; plain <= 30000 && turn < 20; ++turn) {
                    page.browser->pump(std::chrono::milliseconds(500));
                    plain = count([](const std::uint8_t* pixel) { return pixel[0] > 240 && pixel[1] < 15 && pixel[2] > 240; });
                }
                (void)page.browser->value("document.getElementById('plain')?.remove(); true");
                seen = workbench;
                if (plain <= 30000) std::println("this browser shows no canvas WebGPU draws ({} pixels of a plain one): the workbench's picture is not checked on it, the rest is", plain);
                presented = plain > 30000;
            }
            expect(ball > 500u || !presented) << (*renderer ? renderer : "its own") << ": " << ball << " pixels of the ball; " << page.browser->value("JSON.stringify(window.omuiApartState)").value_or(json("")).dump() << " " << (page.thrown->empty() ? "" : page.thrown->front())
                                 << "\n" << seen;
            (void)page.browser->value("window.asked = null; window.omui.request({op: 'workbench.saved'}).then((answer) => { window.asked = answer.exitCode; }); true");
            for (const char* kind : {"mouseMoved", "mousePressed", "mouseReleased"})
                (void)page.browser->call("Input.dispatchMouseEvent", {{"type", kind}, {"x", 400}, {"y", 300}, {"button", std::string_view(kind) == "mouseMoved" ? "none" : "left"}, {"clickCount", 1}});
            // (A key the program takes as the person's is not the browser's as well: its default is prevented.)
            (void)page.browser->value("window.keys = []; window.addEventListener('keydown', (event) => window.keys.push([event.key, event.defaultPrevented])); true");
            for (const char* kind : {"rawKeyDown", "keyUp"})
                (void)page.browser->call("Input.dispatchKeyEvent", {{"type", kind}, {"key", "ArrowDown"}, {"code", "ArrowDown"}, {"windowsVirtualKeyCode", 40}});
            page.browser->pump(std::chrono::milliseconds(500));
            expect(cdp::truthy(page.browser->value("window.asked === null && window.keys.length === 0 && window.omuiDeferredState !== 'instantiated' && !window.omuiDeferredEarly").value_or(json(false))))
                << "nothing called for the second half: " << page.browser->value("String(window.omuiDeferredEarly)").value_or(json("")).dump();
            (void)page.browser->value("window.letIn(); true");
            expect(until("window.asked === 0")) << "the request, answered once it is in";
            expect(cdp::truthy(page.browser->value("Object.values(window.omuiApartState).every((state) => state === 'held')").value_or(json(false))))
                << "nothing the program carries apart is fetched while a frame waits: " << page.browser->value("JSON.stringify(window.omuiApartState)").value_or(json("")).dump();
            expect(until("JSON.stringify(window.keys) === '[[\"ArrowDown\",true]]'")) << "the key pressed before, taken as the person's: " << page.browser->value("JSON.stringify(window.keys)").value_or(json("")).dump();
            // An event a script made is still nobody's, whatever it says of itself.
            (void)page.browser->value("try { window.omuiGiven = () => true; } catch {} document.getElementById('canvas').dispatchEvent(new KeyboardEvent('keydown', "
                                      "{key: 'ArrowUp', code: 'ArrowUp', keyCode: 38, bubbles: true, cancelable: true})); true");
            expect(cdp::truthy(page.browser->value("JSON.stringify(window.keys.slice(1)) === '[[\"ArrowUp\",false]]'").value_or(json(false))))
                << "a script's key is not taken: " << page.browser->value("JSON.stringify(window.keys)").value_or(json("")).dump();
            expect(page.thrown->empty()) << (page.thrown->empty() ? "" : page.thrown->front());
        }
    };

    "loaded again in the middle of its writes: what was saved stays, a file is whole, only what was not saved yet is lost"_test = [] {
        const auto directory = packed();
        if (!directory) return void(skip("MSTUDIO_PAGE names no packed page"));
        Page page = opened(*directory);
        expect(fatal(page.load().has_value()));
        expect(cdp::number(cdp::at(page.ask(fill("#000001")), "exitCode")) == 0);
        (void)page.ask({{"op", "workbench.save"}});
        expect(fatal(page.saved()));
        std::string kept = "#000001";
        for (int turn = 0; turn < 6; ++turn) {
            // Saved up to `kept`; then edits, the page gone a moment after the last.
            const std::string next = std::format("#0000{:02x}", 16 + turn);
            expect(cdp::number(cdp::at(page.ask(fill(next)), "exitCode")) == 0);
            page.browser->pump(std::chrono::milliseconds(60 * turn));
            expect(fatal(page.load(true).has_value()));
            const json read = page.data({{"op", "props"}, {"subject", "document"}, {"at", ball}});
            const bool was = read.dump().contains(kept), made = read.dump().contains(next);
            expect(was || made) << "neither " << kept << " nor " << next << ": " << read.dump();
            if (made) kept = next;
            expect(page.saved());
        }
        expect(page.thrown->empty()) << (page.thrown->empty() ? "" : page.thrown->front());
    };
}};
