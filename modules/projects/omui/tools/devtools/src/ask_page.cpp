// omui-devtools ask-page: a page asked as its agents ask it (`window.omui.request`), from a command line — a page packed
// in a directory served, or one at an address, opened in a headless Chromium with a profile that is kept, each request
// answered with its records, a line each. What the page keeps in the browser is there at the next call, as at a
// person's next visit: a call opens the page, asks, and gives it a moment to write behind before it goes.
module omui.devtools.program;

import std;
import mcpplibs.os;
import omui.devtools.browser;
import omui.devtools.cdp;

namespace omui::devtools::program {

int ask_page(const AskPage& asked, std::ostream& out, std::ostream& err) {
    const auto fail = [&](std::string_view why) {
        err << std::format("omui-devtools ask-page: {}\n", why);
        return 2;
    };
    const auto chrome = asked.chrome.empty() ? browser::chromium() : std::optional(asked.chrome);
    if (!chrome) return fail("no Chromium here (--chrome, OMUI_CHROME, or one on PATH)");
    std::unique_ptr<cdp::Server> server;
    std::string address = asked.page;
    std::vector<std::string> flags{"--enable-unsafe-swiftshader"};
    if (!address.starts_with("http://") && !address.starts_with("https://")) {
        // The same origin at every call on a profile: what the browser keeps is an origin's, its port with it.
        const std::filesystem::path noted = asked.profile.empty() ? std::filesystem::path() : asked.profile / "page.port";
        std::uint16_t port = 0;
        if (const auto text = noted.empty() ? mcpplibs::os::result<std::string>(std::string()) : mcpplibs::os::fs::read(noted)) (void)std::from_chars(text->data(), text->data() + text->size(), port);
        auto started = cdp::Server::start(cdp::pages(mcpplibs::os::fs::from_utf8(asked.page)), port);
        if (!started) return fail(port ? std::format("the port of this profile's page, {}, is another program's now: {}", port, started.error()) : started.error());
        server = std::move(*started);
        address = server->url();
        if (!noted.empty() && port == 0) {
            std::error_code made;
            std::filesystem::create_directories(noted.parent_path(), made);
            (void)mcpplibs::os::fs::write(noted, std::to_string(server->port()));
        }
    }
    std::error_code error;
    if (!asked.profile.empty()) {
        std::filesystem::create_directories(asked.profile, error);
        flags.push_back(std::format("--user-data-dir={}", mcpplibs::os::fs::utf8(std::filesystem::absolute(asked.profile, error))));
    }
    auto browser = cdp::Browser::launch(*chrome, {.flags = std::move(flags)});
    if (!browser) return fail(browser.error());
    if (auto sent = (*browser)->call("Page.navigate", {{"url", address}}); !sent) return fail(sent.error());
    const auto began = std::chrono::steady_clock::now();
    for (;;) {
        const auto there = (*browser)->value("(async () => { try { return !!window.omui && (await window.omui.request({ op: 'subjects' })).exitCode === 0; } catch { return false; } })()");
        if (there && cdp::truthy(*there)) break;
        if (std::chrono::steady_clock::now() - began > asked.wait) return fail(std::format("the page answers no agent within {} s", asked.wait.count() / 1000));
        (*browser)->pump(std::chrono::milliseconds(30));
    }
    // What the page opens after it answers (a project kept in the browser) is there too.
    (*browser)->pump(asked.settle);
    int code = 0;
    for (const std::string& request : asked.requests) {
        const cdp::json parsed = cdp::json::parse(request, nullptr, false);
        if (!parsed.is_object()) {
            out << R"({"kind":"error","code":"invalid-argument","text":"a request is one JSON object: '{\"op\":\"subjects\"}'"})" << '\n' << R"({"kind":"result","exitCode":2})" << '\n';
            code = 2;
            continue;
        }
        const auto answered = (*browser)->value(std::format("window.omui.request({}).then((a) => a.records)", parsed.dump()));
        if (!answered || !answered->is_array()) return fail(answered ? "the page answered no records" : answered.error());
        for (const auto& record : *answered) {
            out << record.dump() << '\n';
            if (cdp::text(cdp::at(record, "kind")) == "result") code = std::max(code, static_cast<int>(cdp::number(cdp::at(record, "exitCode"))));
        }
    }
    out.flush();
    (*browser)->pump(asked.settle);
    (*browser)->close();
    return code;
}

}  // namespace omui::devtools::program
