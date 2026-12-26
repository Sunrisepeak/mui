// The page as a participant (the plan 2026-12-21's CO1, its acceptance 19): a window's project shared over TLS, and the
// packed page opened in a headless Chromium by the link the window gave — `#/join:…` — joined over `wss`: what is there
// is shown, an edit of either side is on the other, loaded again it is the same participant, and what it made while the
// window was gone is merged when it is back.
//
//     MSTUDIO_PAGE=<the packed directory> mcpp test -p modules/projects/mstudio/apps/mstudio-page
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import openas;
import mlibs.http;
import mlibs.http.tls;
import meng.agent.remote;
import omui.host.headless;
import omui.devtools.browser;
import omui.devtools.cdp;
import mstudio.project;

using namespace mcpplibs::mtest;
namespace cdp = omui::devtools::cdp;
namespace fs = std::filesystem;
using cdp::json;

namespace {

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "objects": [
    { "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] },
    { "id": "ground", "shape": { "rect": [200, 4] }, "fill": "#223344", "at": [120, 140] }
  ],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
})json";

// The window whose project it is, its frames turned while the page is waited for.
struct Owner {
    std::unique_ptr<mstudio::Project> project;
    std::optional<omui::Headless> headless;
    meng::agent::remote::Authority* authority = nullptr;

    void open(const fs::path& directory, const mlibs::crypto::SigningKey& key, const mlibs::http::tls::Identity& certificate, std::uint16_t port) {
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .person = openas::Actor{openas::Kind::person, "owner", {}}});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        project = std::move(*opened);
        omui::HeadlessOptions options;
        options.size = {900, 600};
        headless.emplace(options);
        project->attach(headless->runtime());
        auto secure = mlibs::http::tls::server(certificate);
        expect(fatal(secure.has_value()));
        for (int turn = 0; turn < 200; ++turn, std::this_thread::sleep_for(std::chrono::milliseconds(20))) {
            auto shared = project->share({.identity = std::move(*mlibs::crypto::SigningKey::from_seed(key.seed().view())), .at = {mcpplibs::os::net::address::loopback_v4(), port}, .secure = *secure});
            if (shared) authority = *shared;
            if (authority) break;
        }
        expect(fatal(authority != nullptr)) << "it listens";
    }
    void close() {
        project->detach(headless->runtime());
        authority = nullptr;
        project.reset();
        headless.reset();
    }
    void turn() {
        if (headless) (void)headless->advance(omui::seconds(1.0 / 120));
    }
    std::string text() { return project->history().sources()->texts().at("document/bounce.animation.xdef.json"); }
};

struct Page {
    std::unique_ptr<cdp::Server> server;
    std::unique_ptr<cdp::Browser> browser;
    Owner& owner;

    json ask(const json& request) {
        const auto said = browser->value(std::format("window.omui ? window.omui.request({}) : null", request.dump()));
        return said ? *said : json{{"exitCode", -1}, {"errors", {said.error()}}};
    }
    json data(const json& request) { return cdp::at(ask(request), "data"); }
    // Both sides' frames until something holds, half a minute at most.
    bool until(const std::function<bool()>& holds) {
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30); std::chrono::steady_clock::now() < end;) {
            for (int index = 0; index < 10; ++index) owner.turn();
            browser->pump(std::chrono::milliseconds(10));
            if (holds()) return true;
        }
        return false;
    }
    std::string state() { return cdp::text(cdp::at(data({{"op", "workbench.shared"}}), "state")); }
    bool here() {
        return until([&] { return state() == "here"; });
    }
    std::string text() {
        const json texts = cdp::at(data({{"op", "sources"}, {"subject", "document"}}), "texts");
        return texts.is_object() ? texts.value("bounce.animation.xdef.json", std::string()) : std::string();
    }
};

json fill(std::string_view node, std::string_view colour) { return {{"op", "document.set"}, {"node", std::format("bounce/objects/{}", node)}, {"property", "fill"}, {"value", colour}}; }

}  // namespace

UTest cases{"mstudio.page.join", [] {
    "the page joins a window's project by its link, over wss: an edit of either is on the other; loaded again, the same participant; what it made while the window was gone is merged"_test = [] {
        const auto packed = mcpplibs::os::env::get("MSTUDIO_PAGE");
        if (!packed || packed->empty()) return void(skip("MSTUDIO_PAGE names no packed page"));
        const fs::path root = temp_dir() / "join";
        std::error_code error;
        fs::remove_all(root, error);
        fs::create_directories(root);
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "bounce.animation.xdef.json", bounce).has_value()));
        const auto certificate = mlibs::http::tls::self_signed({"localhost", "127.0.0.1"});
        expect(fatal(certificate.has_value()));
        const auto key = mlibs::crypto::SigningKey::generate();
        Owner owner;
        owner.open(root, key, *certificate, 0);
        const std::uint16_t port = owner.authority->local().port;
        auto invited = owner.authority->invite(*openas::parse_grant("person:ben=reversible@*"));
        expect(fatal(invited.has_value()));
        expect(invited->invitation.at.starts_with("wss://"));

        auto server = cdp::Server::start(cdp::pages(mcpplibs::os::fs::from_utf8(*packed)));
        expect(fatal(server.has_value()));
        const auto chrome = omui::devtools::browser::chromium();
        expect(fatal(chrome.has_value())) << "no Chromium here (OMUI_CHROME, or one on PATH)";
        // The window's certificate is its own: a person adds it, this browser takes it.
        auto browser = cdp::Browser::launch(*chrome, {.flags = {"--enable-unsafe-swiftshader", "--ignore-certificate-errors"}});
        expect(fatal(browser.has_value())) << (browser ? "" : browser.error());
        Page page{.server = std::move(*server), .browser = std::move(*browser), .owner = owner};
        const std::string link = std::format("{}#/{}", page.server->url(), meng::agent::remote::join_route(invited->invitation, invited->code));
        expect(page.browser->call("Page.navigate", {{"url", link}}).has_value());
        expect(fatal(page.here())) << page.data({{"op", "workbench.shared"}}).dump();
        expect(page.text() == owner.text()) << page.text();

        expect(cdp::number(cdp::at(page.ask(fill("ball", "#2266ff")), "exitCode")) == 0);
        expect(page.until([&] { return owner.text().contains("#2266ff"); })) << owner.text();
        expect(owner.project->studio().ask(R"({"op":"document.set","node":"bounce/objects/ground","property":"fill","value":"#00aa55"})").done);
        expect(page.until([&] { return page.text() == owner.text(); })) << page.text();

        // Loaded again: the key it keeps is the same participant's.
        expect(page.browser->call("Page.reload").has_value());
        page.browser->pump(std::chrono::milliseconds(300));
        expect(fatal(page.here())) << page.data({{"op", "workbench.shared"}}).dump();
        expect(page.text() == owner.text() && cdp::text(cdp::at(page.data({{"op", "workbench.shared"}}), "as")) == "person:ben");

        // The window closed; the page goes on, and what it made is merged when the window is back.
        owner.close();
        expect(page.until([&] { return page.state() == "away"; }));
        expect(cdp::number(cdp::at(page.ask(fill("ball", "#aa00ff")), "exitCode")) == 0);
        owner.open(root, key, *certificate, port);
        expect(owner.project->studio().ask(R"({"op":"document.set","node":"bounce/objects/ground","property":"fill","value":"#ddaa00"})").done);
        expect(fatal(page.here())) << page.data({{"op", "workbench.shared"}}).dump();
        expect(page.until([&] { return owner.text().contains("#aa00ff") && page.text() == owner.text(); })) << owner.text();
        expect(owner.text().contains("#ddaa00"));
        owner.close();
    };
}};
