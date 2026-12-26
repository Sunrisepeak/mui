// A client's WebSocket by address, not waited for (Link): what is sent before it is open goes out then; nothing is there
// until something comes; a close and a failure are said, for good.
import std;
import mlibs.http;
import mlibs.http.tls;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace http = mlibs::http;
namespace net = mcpplibs::os::net;

namespace {

// The next message, looked for as a window does: without waiting, a frame at a time.
std::optional<std::string> next_of(http::Link& link) {
    for (const auto until = std::chrono::steady_clock::now() + 5s; std::chrono::steady_clock::now() < until; std::this_thread::sleep_for(1ms)) {
        auto got = link.receive(0ms);
        if (!got) return std::format("failed: {}", got.error());
        if (*got) return std::move((*got)->data);
        if (link.closed()) return std::nullopt;
    }
    return std::string("nothing came");
}

// A listening socket on the loopback: a page has none (tls_test says why).
const capability loopback_listening{"loopback listening", {.test = [] { return net::loopback_listener::listen(0).has_value(); }}};

}  // namespace

static UTest cases{"mlibs.http.link", loopback_listening, [] {
    "opened by address: what was sent before it was open arrives, in order; its end is said"_test = [] {
        auto server = http::Server::start({.at = {net::address::loopback_v4(), 0}}, [](const http::Request&) { return http::Reply{.status = 404}; },
                                          [](http::Socket& socket, const http::Request&) {
                                              while (!socket.closed()) {
                                                  auto got = socket.receive(20ms);
                                                  if (!got) return;
                                                  if (!*got) continue;
                                                  if ((*got)->data == "leave") return (void)socket.close(4001, "as asked");
                                                  (void)socket.send("heard " + (*got)->data);
                                              }
                                          });
        expect(fatal(server.has_value())) << (server ? "" : server.error());
        auto link = http::Link::open(std::format("ws://{}/room", (*server)->local().to_string()));
        expect(fatal(link.has_value())) << (link ? "" : link.error());
        expect(link->send("one").has_value() && link->send("two").has_value());
        expect(eq(next_of(*link).value_or("closed"), std::string("heard one")) && eq(next_of(*link).value_or("closed"), std::string("heard two")));
        expect(link->opened() && !link->closed());
        expect(link->send("leave").has_value());
        expect(!next_of(*link).has_value() && !link->opened());
        const auto closed = link->closed();
        expect(fatal(closed.has_value()));
        expect(eq(static_cast<int>(closed->code), 4001) && closed->reason == "as asked") << closed->reason;
    };

    "under TLS: opened by its address, a message read without waiting as over TCP"_test = [] {
        const auto identity = http::tls::self_signed({"localhost", "127.0.0.1"});
        expect(fatal(identity.has_value()));
        auto secure = http::tls::server(*identity);
        expect(fatal(secure.has_value()));
        auto server = http::Server::start({.at = {net::address::loopback_v4(), 0}, .secure = *secure}, [](const http::Request&) { return http::Reply{.status = 404}; },
                                          [](http::Socket& socket, const http::Request&) {
                                              while (!socket.closed()) {
                                                  auto got = socket.receive(20ms);
                                                  if (!got) return;
                                                  if (*got) (void)socket.send("heard " + (*got)->data);
                                              }
                                          });
        expect(fatal(server.has_value())) << (server ? "" : server.error());
        const std::string at = std::format("wss://{}/room", (*server)->local().to_string());
        auto trusting = http::tls::open(at, {.authorities = identity->certificate});
        expect(fatal(trusting.has_value())) << (trusting ? "" : trusting.error());
        expect(trusting->send("one").has_value() && trusting->send(std::string(100000, 'x')).has_value());
        expect(eq(next_of(*trusting).value_or("closed"), std::string("heard one")));
        expect(eq(next_of(*trusting).value_or("closed").size(), std::size_t{100006}));
        auto another = http::tls::open(at, {.authorities = http::tls::self_signed({"127.0.0.1"})->certificate});
        expect(fatal(another.has_value()));
        expect(next_of(*another).value_or("").contains("certificate")) << "another's certificate trusted: refused";
    };

    "no one there: said once it is known, and to what is sent after; an address of another kind refused at once"_test = [] {
        std::uint16_t port = 0;
        {
            auto taken = net::loopback_listener::listen(0);
            expect(fatal(taken.has_value()));
            port = taken->port();
        }
        auto link = http::Link::open(std::format("ws://127.0.0.1:{}/", port));
        expect(fatal(link.has_value()));
        expect(next_of(*link).value_or("").contains("no connection to"));
        expect(!link->send("hello").has_value() && link->closed().has_value());
        expect(!http::Link::open("http://127.0.0.1/").has_value() && http::Link::open("wss://127.0.0.1/").error().contains("tls"));
    };
}};
