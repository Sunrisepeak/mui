// omui-devtools cdp (its WebSocket is mlibs.http's, tested there): gzip chosen as Pages chooses it
// and round-tripped; a request path resolved without leaving the root; a
// page script's reading of values; a check's error emulated; the server answering over the
// loopback, kept alive, gzip when asked; a real headless Chromium driven over its page's WebSocket.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.delivery;
import nlohmann.json;
import omui.devtools.browser;
import omui.devtools.cdp;

using namespace mcpplibs::mtest;
namespace cdp = omui::devtools::cdp;

static UTest cases{
    "devtools.cdp", [] {
        "what Pages serves: the word in Accept-Encoding, the content types (gzip and its kinds are mlibs.delivery's)"_test =
            [] {
                expect(cdp::accepts_gzip("gzip, deflate, br") &&
                       cdp::accepts_gzip("br;q=1, gzip;q=0.8") &&
                       !cdp::accepts_gzip("br, x-gzipped") && !cdp::accepts_gzip(""));
                expect(eq(cdp::pages_type(".wasm"), std::string_view("application/wasm")) &&
                       eq(cdp::pages_type(".svg"), std::string_view("application/octet-stream")));
            };

        "a request path: decoded, its query and fragment dropped, never above the root"_test = [] {
            expect(eq(cdp::resolved_path("/"), std::string("")));
            expect(eq(cdp::resolved_path("/index.html?x=1#/docs"), std::string("index.html")));
            expect(eq(cdp::resolved_path("/a%20b/./c/../d.js"), std::string("a b/d.js")));
            expect(eq(cdp::resolved_path("/../../etc/passwd"), std::string("etc/passwd")));
        };

        "values read as a page script reads them; numbers as a template literal writes them"_test =
            [] {
                const auto value = nlohmann::json::parse(
                    R"({"data":{"nodes":[{"id":"a","bounds":[1,2,3,4]},{"id":"b"}]},"n":0,"s":""})");
                expect(eq(cdp::text(cdp::dig(value, "data", "nodes", 0, "id")), std::string("a")));
                expect(cdp::dig(value, "data", "nodes", 5, "id").is_null() &&
                       cdp::dig(value, "n", "x").is_null());
                expect(!cdp::truthy(value["n"]) && !cdp::truthy(value["s"]) &&
                       cdp::truthy(value["data"]) && !cdp::truthy(cdp::at(value, "missing")));
                expect(cdp::box(cdp::dig(cdp::find_id(value["data"]["nodes"], "a"), "bounds"))
                           .has_value() &&
                       !cdp::box(cdp::find_id(value["data"]["nodes"], "b")).has_value());
                expect(eq(cdp::js_number(0.25), std::string("0.25")) &&
                       eq(cdp::js_number(3), std::string("3")) &&
                       eq(cdp::js_number(-21), std::string("-21")));
                expect(eq(cdp::q("a\"b"), std::string("\"a\\\"b\"")));
            };

        "a check's error: what follows is skipped, the guard records it, a finally runs anyway"_test =
            [] {
                cdp::Script script;
                script.check(true, "first");
                script.guard("the scenario completes", [&] {
                    script.check(true, "inside");
                    script.raise("it broke");
                    script.check(true, "after the error: not recorded");
                });
                bool ran = false;
                script.guard("unused", [&] { script.finally([&] { ran = true; }); });
                const auto& checks = script.report["checks"];
                expect(eq(checks.size(), std::size_t{3}) && ran);
                if (checks.size() == 3) {
                    expect(eq(checks[2]["what"].get<std::string>(),
                              std::string("the scenario completes")) &&
                           !checks[2]["ok"].get<bool>());
                    expect(
                        eq(checks[2]["detail"].get<std::string>(), std::string("Error: it broke")));
                }
                expect(!script.all_ok() && !script.thrown());
            };

        "the server over the loopback: a file, kept alive for the next request, gzip when asked, 404 for what is not there"_test =
            [] {
                const auto directory = std::filesystem::temp_directory_path() /
                                       std::format("omui-cdp-test-{}", std::random_device{}());
                std::filesystem::create_directories(directory / "docs");
                std::ofstream(directory / "index.html", std::ios::binary) << std::string(4000, 'a');
                std::ofstream(directory / "docs" / "index.html", std::ios::binary) << "docs";
                auto server = cdp::Server::start(cdp::pages(directory));
                expect(server.has_value());
                if (server) {
                    const auto page = cdp::get((*server)->port(), "/");
                    expect(page.has_value() && eq(page->size(), std::size_t{4000}));
                    expect(cdp::get((*server)->url() + "docs/").value_or("") == "docs");
                    expect(!cdp::get((*server)->port(), "/missing.js").has_value());
                    // Two requests on one connection, the second asking for gzip.
                    auto connection = mcpplibs::os::net::connect_loopback((*server)->port());
                    expect(connection.has_value());
                    if (connection) {
                        static_cast<void>(connection->write(
                            "GET /docs/ HTTP/1.1\r\nHost: x\r\n\r\nGET /index.html "
                            "HTTP/1.1\r\nHost: x\r\nAccept-Encoding: gzip\r\n\r\n"));
                        std::string arrived;
                        for (int attempt = 0;
                             attempt < 50 && !arrived.contains("content-encoding: gzip");
                             ++attempt) {
                            auto chunk = connection->read_for(std::chrono::milliseconds(100));
                            if (chunk && *chunk)
                                arrived += **chunk;
                        }
                        for (int attempt = 0; attempt < 10; ++attempt) {
                            auto chunk = connection->read_for(std::chrono::milliseconds(50));
                            if (chunk && *chunk)
                                arrived += **chunk;
                        }
                        expect(arrived.starts_with("HTTP/1.1 200 OK") &&
                               arrived.contains("Connection: keep-alive") &&
                               arrived.contains("content-encoding: gzip"))
                            << arrived.substr(0, 300);
                        const std::size_t second =
                            arrived.find("\r\n\r\n", arrived.find("HTTP/1.1 200", 10));
                        if (second != std::string::npos)
                            expect(mlibs::delivery::gunzip(std::string_view(arrived).substr(second + 4))
                                       .value_or("") == std::string(4000, 'a'));
                    }
                    (*server)->close();
                }
                std::error_code error;
                std::filesystem::remove_all(directory, error);
            };
    
        "a real Chromium over its page's WebSocket: a value, a large answer, an event, the close"_test = [] {
            const auto chrome = omui::devtools::browser::chromium();
            if (!chrome)
                return skip("no headless Chromium here (OMUI_CHROME, or the workspace's on PATH)");
            auto launched = cdp::Browser::launch(*chrome, {});
            expect(launched.has_value()) << (launched ? "" : launched.error());
            if (!launched)
                return;
            auto& browser = **launched;
            expect(!browser.version().empty());
            const auto sum = browser.value("6 * 7");
            expect(sum && *sum == 42);
            // Two MiB back in one message: the 64-bit length and fragments, as a screenshot's are.
            const auto large = browser.value("'x'.repeat(2 * 1024 * 1024)");
            expect(large && large->is_string() && large->get<std::string>().size() == std::size_t{2} << 20);
            std::atomic<int> logged{0};
            browser.on([&](std::string_view method, const nlohmann::json&) {
                if (method == "Runtime.consoleAPICalled")
                    ++logged;
            });
            expect(browser.call("Runtime.enable").has_value());
            expect(browser.value("console.log('heard'), 1").has_value());
            browser.pump(std::chrono::milliseconds(500));
            expect(logged.load() >= 1) << "the console event delivered";
            browser.close();
        };
}};

