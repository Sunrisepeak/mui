// mlibs.http's server and a socket's watch on its peer: listening at the unspecified address,
// requests kept alive, malformed and oversized ones refused, connections past the limit and idle
// ones closed; a WebSocket through the server, a peer that reads nothing (backpressure, then the
// stall), one that goes away without a close, and one that stays and answers nothing.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.http;

using namespace mcpplibs::mtest;
namespace http = mlibs::http;
namespace net = mcpplibs::os::net;

namespace {

// A listening socket on the loopback. A page has none (its sockets are a WebSocket proxy's), and
// node gives one only with its `ws` package: there the cases that listen are skipped, never passed.
const capability loopback_listening{
    "loopback listening", {.test = [] { return net::loopback_listener::listen(0).has_value(); }}};

http::Reply echo_reply(const http::Request& request) {
    return {.body = request.method + " " + request.path + " " + request.body, .type = "text/plain"};
}

// One whole response to what was written on `connection`.
std::optional<http::Response> exchange(mcpplibs::os::ipc::connection& connection,
                                       http::ResponseReader& reader, std::string_view sent) {
    if (!sent.empty() && !connection.write(sent))
        return std::nullopt;
    auto answer = http::receive(connection, reader, std::chrono::seconds(10));
    return answer && *answer ? std::optional<http::Response>(std::move(**answer)) : std::nullopt;
}

// A raw connection that upgrades and then does only what the test says (reads nothing, answers
// no ping), as a peer that misbehaves does.
std::optional<mcpplibs::os::ipc::connection> raw_upgrade(std::uint16_t port) {
    auto connection = net::connect_loopback(port);
    if (!connection)
        return std::nullopt;
    const std::string key = http::websocket_key();
    if (!connection->write(http::websocket_request("/socket", "h", key)))
        return std::nullopt;
    http::ResponseReader reader;
    auto answer = http::receive(*connection, reader, std::chrono::seconds(10));
    if (!answer || !*answer || !http::websocket_accepted(**answer, key))
        return std::nullopt;
    return std::move(*connection);
}

}  // namespace

static UTest listening{
    "http.server", loopback_listening, [] {
        "at the unspecified address: the port the system chose, reached over IPv4's and IPv6's loopback"_test =
            [] {
                auto server = http::Server::start({.at = {net::address::any_v4(), 0}}, echo_reply);
                expect(server.has_value()) << (server ? "" : server.error());
                if (!server)
                    return;
                const std::uint16_t port = (*server)->local().port;
                expect(port != 0 && (*server)->local().address.is_unspecified());
                auto connection = net::connect({net::address::loopback_v4(), port});
                expect(connection.has_value());
                if (!connection)
                    return;
                http::ResponseReader reader;
                const auto answer =
                    exchange(*connection, reader, http::request("GET", "/here", "h"));
                expect(answer && eq(answer->body, std::string("GET /here ")));
                const auto peer = net::peer(*connection);
                expect(peer && peer->port == port);
                if (!net::ipv6())
                    return;
                auto six = http::Server::start({.at = {net::address::any_v6(), 0}}, echo_reply);
                expect(six.has_value());
                if (!six)
                    return;
                auto over_six = net::connect({net::address::loopback_v6(), (*six)->local().port});
                expect(over_six.has_value());
                if (!over_six)
                    return;
                http::ResponseReader six_reader;
                const auto six_answer =
                    exchange(*over_six, six_reader, http::request("POST", "/v6", "h", {}, "x"));
                expect(six_answer && eq(six_answer->body, std::string("POST /v6 x")));
            };

        "kept alive: three requests on one connection; one that asks to close ends it"_test = [] {
            auto server = http::Server::start({}, echo_reply);
            expect(server.has_value());
            if (!server)
                return;
            auto connection = net::connect_loopback((*server)->local().port);
            expect(connection.has_value());
            if (!connection)
                return;
            http::ResponseReader reader;
            for (const std::string path : {"/1", "/2"}) {
                const auto answer = exchange(*connection, reader, http::request("GET", path, "h"));
                expect(answer && answer->keep_alive && answer->body == "GET " + path + " ");
            }
            const auto last = exchange(*connection, reader,
                                       http::request("GET", "/3", "h", {{"Connection", "close"}}));
            expect(last && !last->keep_alive);
            expect(!http::receive(*connection, reader, std::chrono::seconds(5))
                        .value_or(std::nullopt) &&
                   reader.ended())
                << "the server closed it";
        };

        "malformed and oversized: 400 and 413, then the connection's end"_test = [] {
            auto server = http::Server::start({.limits = {.head = 1024, .body = 64}}, echo_reply);
            expect(server.has_value());
            if (!server)
                return;
            const auto refused = [&](std::string_view sent) {
                auto connection = net::connect_loopback((*server)->local().port);
                if (!connection)
                    return 0;
                http::ResponseReader reader;
                const auto answer = exchange(*connection, reader, sent);
                return answer ? answer->status : 0;
            };
            expect(eq(refused("HELLO THERE\r\n\r\n"), 400));
            expect(eq(refused("POST / HTTP/1.1\r\nContent-Length: 65\r\n\r\n"), 413));
            expect(eq(refused("GET /" + std::string(2000, 'a') + " HTTP/1.1\r\n\r\n"), 413));
            expect(eq(refused(http::request("POST", "/fits", "h", {}, std::string(64, 'b'))), 200));
        };

        "past the connection limit: 503; an idle connection closed after its time"_test = [] {
            auto server =
                http::Server::start({.connections = 2, .idle = std::chrono::milliseconds(300)},
                                    echo_reply);
            expect(server.has_value());
            if (!server)
                return;
            const std::uint16_t port = (*server)->local().port;
            auto first = net::connect_loopback(port), second = net::connect_loopback(port);
            expect(first.has_value() && second.has_value());
            // Both served before the third comes.
            for (int wait = 0; wait < 100 && (*server)->open() < 2; ++wait)
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            auto third = net::connect_loopback(port);
            expect(third.has_value());
            if (!third)
                return;
            http::ResponseReader reader;
            const auto busy = exchange(*third, reader, "");
            expect(busy && busy->status == 503 &&
                   eq(busy->header("retry-after"), std::string_view("1")));
            // The two say nothing: closed after 300 ms.
            http::ResponseReader idle_reader;
            const auto ended = http::receive(*first, idle_reader, std::chrono::seconds(5));
            expect(ended && !*ended && idle_reader.ended()) << "the idle connection closed";
        };
    }};

static UTest watching{
    "http.server.websocket", loopback_listening, [] {
        "a WebSocket through the server: echoed, then closed both ways"_test = [] {
            auto server =
                http::Server::start({}, echo_reply, [](http::Socket& socket, const http::Request&) {
                    for (;;) {
                        auto message = socket.receive(std::chrono::seconds(10));
                        if (!message || !*message)
                            return;
                        static_cast<void>(socket.send("echo " + (*message)->data));
                    }
                });
            expect(server.has_value());
            if (!server)
                return;
            auto connection = net::connect_loopback((*server)->local().port);
            expect(connection.has_value());
            if (!connection)
                return;
            auto socket = http::Socket::connect(std::move(*connection), "/socket", "h",
                                                std::chrono::seconds(10));
            expect(socket.has_value()) << (socket ? "" : socket.error());
            if (!socket)
                return;
            expect(socket->send("hi").has_value());
            const auto answer = socket->receive(std::chrono::seconds(10));
            expect(answer && *answer && eq((*answer)->data, std::string("echo hi")));
            expect(socket->close(1000).has_value());
            const auto after = socket->receive(std::chrono::seconds(10));
            expect(after && !*after && socket->closed() && socket->closed()->code == 1000);
        };

        "a peer that reads nothing: sends refused once the queue is full, then given up at the stall"_test =
            [] {
                std::atomic<std::size_t> sent{0}, refused{0};
                std::string why;
                std::atomic<bool> finished{false};
                auto server =
                    http::Server::start({.socket = {.queued = 1 << 20,
                                                    .stall = std::chrono::milliseconds(300)}},
                                        echo_reply,
                                        [&](http::Socket& socket, const http::Request&) {
                                            const std::string piece(64 * 1024, 'q');
                                            for (int index = 0; index < 4000 && refused < 8;
                                                 ++index) {
                                                if (socket.send(piece).has_value())
                                                    sent += piece.size();
                                                else {
                                                    ++refused;
                                                    std::this_thread::sleep_for(
                                                        std::chrono::milliseconds(20));
                                                }
                                            }
                                            auto message = socket.receive(std::chrono::seconds(10));
                                            why = message ? std::string("no failure")
                                                          : message.error();
                                            finished = true;
                                        });
                expect(server.has_value());
                if (!server)
                    return;
                auto peer = raw_upgrade((*server)->local().port);
                expect(peer.has_value());
                for (int wait = 0; wait < 500 && !finished; ++wait)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                expect(finished.load() && refused.load() > 0) << "backpressure said";
                // The limit counts a message with its frame's header, so sixteen of 64 KiB do not fit in 1 MiB:
                // with nothing written yet fifteen are taken, and the one refused is the one that passes the limit.
                expect(sent.load() + 64 * 1024 >= std::size_t{1} << 20)
                    << std::format("{} bytes taken before", sent.load());
                expect(why.contains("read nothing")) << why;
                std::println("  a peer reading nothing: {} bytes taken before {} sends were "
                             "refused; then: {}",
                             sent.load(), refused.load(), why);
            };

        "a peer gone without a close, and one that stays and answers no ping: each said"_test = [] {
            std::mutex said;
            std::vector<std::string> reasons;
            auto server =
                http::Server::start({.socket = {.heartbeat = std::chrono::milliseconds(100),
                                                .silence = std::chrono::milliseconds(400)}},
                                    echo_reply, [&](http::Socket& socket, const http::Request&) {
                                        auto message = socket.receive(std::chrono::seconds(10));
                                        const std::scoped_lock hold(said);
                                        reasons.push_back(message ? std::string("no failure")
                                                                  : message.error());
                                    });
            expect(server.has_value());
            if (!server)
                return;
            auto gone = raw_upgrade((*server)->local().port);
            expect(gone.has_value());
            if (gone)
                gone->shutdown();
            auto silent = raw_upgrade((*server)->local().port);
            expect(silent.has_value());
            for (int wait = 0; wait < 300; ++wait) {
                {
                    const std::scoped_lock hold(said);
                    if (reasons.size() == 2)
                        break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            const std::scoped_lock hold(said);
            expect(eq(reasons.size(), std::size_t{2}));
            expect(std::ranges::any_of(reasons, [](const std::string& reason) {
                return reason.contains("no close");
            })) << "gone without a close";
            expect(std::ranges::any_of(reasons, [](const std::string& reason) {
                return reason.contains("nothing heard");
            })) << "silent: given up after 400 ms";
        };
    }};
