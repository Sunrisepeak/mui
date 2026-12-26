// mlibs.http.tls: a self-signed identity; the server's handshake on each connection and a client
// that verifies the certificate and the host name; HTTP and a WebSocket over TLS on the loopback;
// a client that trusts another certificate, a name the certificate does not carry, and plain
// HTTP sent to the TLS listener, each refused.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.http;
import mlibs.http.tls;

using namespace mcpplibs::mtest;
namespace http = mlibs::http;
namespace tls = mlibs::http::tls;
namespace net = mcpplibs::os::net;

namespace {

// A listening socket on the loopback. A page has none (its sockets are a WebSocket proxy's), and
// node gives one only with its `ws` package: there the cases that listen are skipped, never passed.
const capability loopback_listening{
    "loopback listening", {.test = [] { return net::loopback_listener::listen(0).has_value(); }}};

std::unique_ptr<http::Server> secure_server(const tls::Identity& identity) {
    auto secure = tls::server(identity, std::chrono::seconds(5));
    if (!secure)
        return nullptr;
    auto server = http::Server::start(
        {.secure = *secure},
        [](const http::Request& request) {
            return http::Reply{.body = "secure " + request.path, .type = "text/plain"};
        },
        [](http::Socket& socket, const http::Request&) {
            for (;;) {
                auto message = socket.receive(std::chrono::seconds(10));
                if (!message || !*message)
                    return;
                static_cast<void>(socket.send((*message)->data, (*message)->binary));
            }
        });
    return server ? std::move(*server) : nullptr;
}

}  // namespace

static UTest identities{
    "http.tls", [] {
        "a self-signed identity: PEM certificate and key, for host names and addresses"_test = [] {
            const auto identity = tls::self_signed({"localhost", "127.0.0.1", "::1"});
            expect(identity.has_value()) << (identity ? "" : identity.error());
            if (!identity)
                return;
            expect(identity->certificate.starts_with("-----BEGIN CERTIFICATE-----"));
            expect(identity->key.contains("PRIVATE KEY-----"));
            expect(!tls::self_signed(std::span<const std::string>{}).has_value()) << "no name";
        };

        "https on the loopback: the client verifies the certificate and the name; kept alive"_test[loopback_listening] =
            [] {
                const auto identity = tls::self_signed({"localhost", "127.0.0.1"});
                expect(identity.has_value());
                if (!identity)
                    return;
                auto server = secure_server(*identity);
                expect(server != nullptr);
                if (!server)
                    return;
                const std::uint16_t port = server->local().port;
                for (const std::string host : {"localhost", "127.0.0.1"}) {
                    auto connection = net::connect_loopback(port);
                    expect(connection.has_value());
                    if (!connection)
                        return;
                    auto stream = tls::connect(std::move(*connection), host,
                                               {.authorities = identity->certificate});
                    expect(stream.has_value()) << host << ": " << (stream ? "" : stream.error());
                    if (!stream)
                        continue;
                    http::ResponseReader reader;
                    for (const std::string path : {"/one", "/two"}) {
                        expect((*stream)->write(http::request("GET", path, host)).has_value());
                        const auto answer =
                            http::receive(**stream, reader, std::chrono::seconds(10));
                        expect(answer && *answer && eq((*answer)->body, "secure " + path) &&
                               (*answer)->keep_alive);
                    }
                }
            };

        "wss on the loopback: a WebSocket through the TLS server, a large message echoed"_test[loopback_listening] =
            [] {
                const auto identity = tls::self_signed({"localhost"});
                expect(identity.has_value());
                if (!identity)
                    return;
                auto server = secure_server(*identity);
                expect(server != nullptr);
                if (!server)
                    return;
                auto connection = net::connect_loopback(server->local().port);
                expect(connection.has_value());
                if (!connection)
                    return;
                auto stream = tls::connect(std::move(*connection), "localhost",
                                           {.authorities = identity->certificate});
                expect(stream.has_value());
                if (!stream)
                    return;
                auto socket = http::Socket::connect(std::move(*stream), "/socket", "localhost",
                                                    std::chrono::seconds(10));
                expect(socket.has_value()) << (socket ? "" : socket.error());
                if (!socket)
                    return;
                for (const std::size_t size : {std::size_t{5}, std::size_t{1} << 20}) {
                    std::string payload(size, '\0');
                    for (std::size_t index = 0; index < size; ++index)
                        payload[index] = static_cast<char>(index * 13 + 1);
                    expect(socket->send(payload, true).has_value());
                    const auto back = socket->receive(std::chrono::seconds(10));
                    expect(back && *back && (*back)->data == payload)
                        << std::format("{} bytes", size);
                }
                expect(socket->close(1000, "done").has_value());
                const auto after = socket->receive(std::chrono::seconds(10));
                expect(after && !*after && socket->closed() && socket->closed()->code == 1000);
            };

        "refused: another certificate trusted, a name the certificate lacks, plain HTTP to TLS"_test[loopback_listening] =
            [] {
                const auto identity = tls::self_signed({"localhost"});
                const auto stranger = tls::self_signed({"localhost"});
                expect(identity.has_value() && stranger.has_value());
                if (!identity || !stranger)
                    return;
                auto server = secure_server(*identity);
                expect(server != nullptr);
                if (!server)
                    return;
                const std::uint16_t port = server->local().port;
                auto first = net::connect_loopback(port);
                const auto untrusted = tls::connect(std::move(*first), "localhost",
                                                    {.authorities = stranger->certificate});
                expect(!untrusted.has_value() && untrusted.error().contains("certificate"))
                    << (untrusted ? std::string("connected") : untrusted.error());
                auto second = net::connect_loopback(port);
                const auto misnamed = tls::connect(std::move(*second), "example.org",
                                                   {.authorities = identity->certificate});
                expect(!misnamed.has_value()) << "a name the certificate does not carry";
                if (!misnamed)
                    std::println("  refused: {} / {}", untrusted ? "" : untrusted.error(),
                                 misnamed.error());
                auto plain = net::connect_loopback(port);
                expect(plain.has_value());
                if (!plain)
                    return;
                http::ResponseReader reader;
                const auto answer = [&] {
                    if (!plain->write(http::request("GET", "/", "localhost")))
                        return false;
                    auto read = http::receive(*plain, reader, std::chrono::seconds(10));
                    return read && *read;
                }();
                expect(!answer) << "no HTTP answer on a TLS listener";
                auto unverified = net::connect_loopback(port);
                const auto anyway =
                    tls::connect(std::move(*unverified), "localhost", {.verify = false});
                expect(anyway.has_value()) << "no check asked: the handshake goes through";
            };
    }};
