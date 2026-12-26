// mlibs.http's WebSocket: the handshake's keys and answers (RFC 6455's own example), a client's and
// a server's framing talking to each other through bytes alone, the protocol's rules held (a
// violation closes with its code), backpressure, and a socket over a loopback connection.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.http;

using namespace mcpplibs::mtest;
namespace http = mlibs::http;
namespace os = mcpplibs::os;

namespace {

// A listening socket on the loopback. A page has none (its sockets are a WebSocket proxy's), and
// node gives one only with its `ws` package: there the cases that listen are skipped, never passed.
const capability loopback_listening{
    "loopback listening", {.test = [] { return os::net::loopback_listener::listen(0).has_value(); }}};

// Everything each side has to write, handed to the other until neither has more.
void exchange(http::Framing& client, http::Framing& server) {
    for (int round = 0; round < 16; ++round) {
        const std::string to_server = client.outgoing(), to_client = server.outgoing();
        if (to_server.empty() && to_client.empty())
            return;
        if (!to_server.empty())
            static_cast<void>(server.feed(to_server));
        if (!to_client.empty())
            static_cast<void>(client.feed(to_client));
    }
}

// A frame as a peer that breaks the rules may write it (no mask, reserved bits, any opcode).
std::string raw_frame(std::uint8_t first, std::string_view payload, bool masked) {
    std::string out(1, static_cast<char>(first));
    const std::uint8_t mask_bit = masked ? 0x80 : 0;
    if (payload.size() < 126) {
        out += static_cast<char>(mask_bit | payload.size());
    } else {
        out += static_cast<char>(mask_bit | 126);
        out += static_cast<char>(payload.size() >> 8);
        out += static_cast<char>(payload.size() & 0xff);
    }
    const std::array<char, 4> mask{0x11, 0x22, 0x33, 0x44};
    if (masked)
        out.append(mask.data(), mask.size());
    for (std::size_t index = 0; index < payload.size(); ++index)
        out += masked ? static_cast<char>(payload[index] ^ mask[index % 4]) : payload[index];
    return out;
}

// The close code the server's framing answers a client's bytes with (0: none sent).
std::uint16_t answered_close(std::string_view sent, http::SocketLimits limits = {}) {
    http::Framing server(http::Role::server, limits);
    static_cast<void>(server.feed(sent));
    const std::string out = server.outgoing();
    for (std::size_t at = 0; at + 1 < out.size();) {
        const auto opcode = static_cast<std::uint8_t>(out[at]) & 0x0f;
        const std::size_t length = static_cast<std::uint8_t>(out[at + 1]) & 0x7f;
        if (opcode == 8 && length >= 2 && at + 4 <= out.size())
            return static_cast<std::uint16_t>((static_cast<std::uint8_t>(out[at + 2]) << 8) |
                                              static_cast<std::uint8_t>(out[at + 3]));
        at += 2 + length;
    }
    return 0;
}

}  // namespace

static UTest handshake{
    "http.websocket.handshake", [] {
        "the accept for RFC 6455's example key; a fresh key is 16 bytes"_test = [] {
            expect(eq(http::websocket_accept("dGhlIHNhbXBsZSBub25jZQ=="),
                      std::string("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")));
            const std::string key = http::websocket_key();
            expect(eq(key.size(), std::size_t{24}) && key != http::websocket_key());
        };

        "a client's upgrade read by a server and answered; the answer accepted by the client"_test =
            [] {
                const std::string key = http::websocket_key();
                http::RequestReader requests;
                expect(requests
                           .feed(http::websocket_request("/devtools/page/1", "127.0.0.1:9222", key))
                           .has_value());
                const auto request = requests.next();
                expect(request && request->upgrade);
                if (!request)
                    return;
                const auto answer = http::websocket_response(*request);
                expect(answer.has_value());
                if (!answer)
                    return;
                http::ResponseReader responses;
                expect(responses.feed(*answer).has_value());
                const auto response = responses.next();
                expect(response && http::websocket_accepted(*response, key).has_value());
                expect(response &&
                       !http::websocket_accepted(*response, http::websocket_key()).has_value())
                    << "another key's answer";
            };

        "upgrades refused: not GET, no Upgrade, another version, a key that is not 16 bytes"_test =
            [] {
                const auto refused = [](std::string_view text) {
                    http::RequestReader reader;
                    static_cast<void>(reader.feed(text));
                    const auto request = reader.next();
                    return !request || !http::websocket_response(*request).has_value();
                };
                const std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
                expect(refused(
                    "POST / HTTP/1.1\r\nHost: h\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                    "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
                    key + "\r\nContent-Length: 0\r\n\r\n"));
                expect(refused("GET / HTTP/1.1\r\nHost: h\r\nSec-WebSocket-Version: "
                               "13\r\nSec-WebSocket-Key: " +
                               key + "\r\n\r\n"));
                expect(refused(
                    "GET / HTTP/1.1\r\nHost: h\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                    "Sec-WebSocket-Version: 8\r\nSec-WebSocket-Key: " +
                    key + "\r\n\r\n"));
                expect(refused(
                    "GET / HTTP/1.1\r\nHost: h\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                    "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: c2hvcnQ=\r\n\r\n"));
                expect(!refused("GET / HTTP/1.1\r\nHost: h\r\nUpgrade: WebSocket\r\nConnection: "
                                "keep-alive, Upgrade\r\n"
                                "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
                                key + "\r\n\r\n"))
                    << "tokens in a list, case aside (Firefox's Connection)";
            };
    }};

static UTest framing{
    "http.websocket.framing", [] {
        "text and binary both ways, a ping answered, a close completed with its code and reason"_test =
            [] {
                http::Framing client(http::Role::client), server(http::Role::server);
                expect(client.send("hello").has_value() &&
                       client.send(std::string("\0\x01\xff", 3), true).has_value());
                expect(server.send("welcome").has_value());
                exchange(client, server);
                const auto first = server.next(), second = server.next(), back = client.next();
                expect(first && !first->binary && eq(first->data, std::string("hello")));
                expect(second && second->binary && eq(second->data, std::string("\0\x01\xff", 3)));
                expect(back && eq(back->data, std::string("welcome")));
                expect(client.ping("beat").has_value());
                exchange(client, server);
                expect(!server.next() && !client.next()) << "a ping and its pong are no messages";
                expect(client.close(4001, "done here").has_value());
                exchange(client, server);
                const auto seen = server.closed();
                expect(seen && seen->code == 4001 && eq(seen->reason, std::string("done here")));
                expect(client.closed() && server.finished() && client.finished());
                expect(!client.send("late").has_value()) << "nothing after a close";
            };

        "a client masks every frame, a server none: what each writes says so"_test = [] {
            http::Framing client(http::Role::client), server(http::Role::server);
            expect(client.send("x").has_value() && server.send("y").has_value());
            const std::string from_client = client.outgoing(), from_server = server.outgoing();
            expect(from_client.size() == 2 + 4 + 1 &&
                   (static_cast<std::uint8_t>(from_client[1]) & 0x80) != 0);
            expect(eq(from_server, std::string("\x81\x01y")));
        };

        "every length's encoding (7, 16 and 64 bits, a screenshot's 3 MiB) both ways, masked from the client"_test =
            [] {
                for (const std::size_t size :
                     {std::size_t{0}, std::size_t{5}, std::size_t{125}, std::size_t{126},
                      std::size_t{65535}, std::size_t{65536}, std::size_t{3} << 20}) {
                    std::string payload(size, '\0');
                    for (std::size_t index = 0; index < size; ++index)
                        payload[index] = static_cast<char>(index * 31 + 7);
                    http::Framing client(http::Role::client, {.message = std::size_t{8} << 20}),
                        server(http::Role::server, {.message = std::size_t{8} << 20});
                    expect(client.send(payload, true).has_value());
                    const std::string wire = client.outgoing();
                    expect(size == 0 || wire.substr(wire.size() - size) != payload)
                        << "masked on the wire";
                    // In pieces of 1000 bytes, as a connection may deliver them.
                    for (std::size_t at = 0; at < wire.size(); at += 1000)
                        expect(server.feed(std::string_view(wire).substr(at, 1000)).has_value());
                    const auto heard = server.next();
                    expect(heard && heard->binary && heard->data == payload)
                        << std::format("to the server, {} bytes", size);
                    expect(server.send(payload, true).has_value());
                    expect(client.feed(server.outgoing()).has_value());
                    const auto back = client.next();
                    expect(back && back->data == payload)
                        << std::format("to the client, {} bytes", size);
                }
            };

        "fragments joined into one message, a ping between them answered"_test = [] {
            http::Framing server(http::Role::server);
            expect(server
                       .feed(raw_frame(0x01, "frag", true) + raw_frame(0x89, "p", true) +
                             raw_frame(0x00, "men", true) + raw_frame(0x80, "ted", true))
                       .has_value());
            const auto message = server.next();
            expect(message && eq(message->data, std::string("fragmented")));
            expect(eq(server.outgoing(), std::string("\x8a\x01p"))) << "the pong";
        };

        "the protocol's rules: each violation closes with its code"_test = [] {
            expect(eq(answered_close(raw_frame(0x81, "unmasked", false)), std::uint16_t{1002}));
            expect(eq(answered_close(raw_frame(0xc1, "rsv1", true)), std::uint16_t{1002}));
            expect(eq(answered_close(raw_frame(0x83, "opcode 3", true)), std::uint16_t{1002}));
            expect(
                eq(answered_close(raw_frame(0x09, "a ping in pieces", true)), std::uint16_t{1002}));
            expect(eq(answered_close(raw_frame(0x80, "a continuation of nothing", true)),
                      std::uint16_t{1002}));
            expect(eq(answered_close(raw_frame(0x89, std::string(126, 'p'), true)),
                      std::uint16_t{1002}));
            expect(
                eq(answered_close(
                       raw_frame(0x81, "\xce\xba\xe1\xbd\xb9\xcf\x83\xce\xbc\xce\xb5\xed\xa0\x80",
                                 true)),
                   std::uint16_t{1007}))
                << "a surrogate in text";
            expect(
                eq(answered_close(raw_frame(0x81, std::string(200, 'x'), true), {.message = 100}),
                   std::uint16_t{1009}));
            expect(eq(answered_close(raw_frame(0x88, "\x03\xe8", true)), std::uint16_t{1000}))
                << "a close answered with its own code";
            expect(eq(answered_close(raw_frame(0x88, "\x03\xed", true)), std::uint16_t{1002}))
                << "1005 is never sent";
            expect(eq(answered_close(
                          raw_frame(0x81, "\xce\xba\xe1\xbd\xb9\xcf\x83\xce\xbc\xce\xb5", true)),
                      std::uint16_t{0}))
                << "valid UTF-8: no close";
        };

        "backpressure: a send that would put more than the limit in waiting is refused"_test = [] {
            http::Framing server(http::Role::server, {.queued = 1000});
            expect(server.send(std::string(600, 'a')).has_value());
            expect(!server.send(std::string(600, 'b')).has_value()) << "1200 bytes would wait";
            expect(server.queued() >= 600);
            expect(server.outgoing().size() >= 600 && server.queued() == 0);
            expect(server.send(std::string(600, 'b')).has_value()) << "written: room again";
        };
    }};

static UTest
    sockets{"http.websocket.socket", loopback_listening, [] {
                "a client and a server over the loopback: echo, then a close both ways"_test = [] {
                    auto listener = os::net::loopback_listener::listen(0);
                    expect(listener.has_value());
                    if (!listener)
                        return;
                    const std::uint16_t port = listener->port();
                    std::vector<std::string> heard;
                    std::optional<http::Closing> server_saw;
                    std::jthread server([&] {
                        auto accepted = listener->accept();
                        if (!accepted)
                            return;
                        http::RequestReader reader;
                        auto request = http::receive(*accepted, reader, std::chrono::seconds(10));
                        if (!request || !*request)
                            return;
                        auto socket =
                            http::Socket::accept(std::move(*accepted), **request, reader.rest());
                        if (!socket)
                            return;
                        for (;;) {
                            auto message = socket->receive(std::chrono::seconds(10));
                            if (!message || !*message)
                                break;
                            heard.push_back((*message)->data);
                            static_cast<void>(socket->send("echo " + (*message)->data));
                        }
                        server_saw = socket->closed();
                    });
                    auto connection = os::net::connect_loopback(port);
                    expect(connection.has_value());
                    if (!connection)
                        return;
                    auto socket = http::Socket::connect(std::move(*connection), "/echo",
                                                        std::format("127.0.0.1:{}", port),
                                                        std::chrono::seconds(10));
                    expect(socket.has_value()) << (socket ? "" : socket.error());
                    if (!socket)
                        return;
                    std::vector<std::string> answers;
                    for (const std::string& word :
                         std::array{std::string("one"), std::string(70000, 'w')}) {
                        expect(socket->send(word).has_value());
                        auto answer = socket->receive(std::chrono::seconds(10));
                        if (answer && *answer)
                            answers.push_back((*answer)->data);
                    }
                    // At no patience: nothing waited for, and what has arrived is read.
                    const auto none = socket->receive(std::chrono::milliseconds(0));
                    expect(none && !*none) << "nothing has arrived";
                    expect(socket->send("two").has_value());
                    std::optional<std::string> arrived;
                    for (int attempt = 0; attempt < 500 && !arrived; ++attempt) {
                        if (auto got = socket->receive(std::chrono::milliseconds(0)); got && *got)
                            arrived = (*got)->data;
                        else
                            std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                    expect(arrived == std::optional<std::string>("echo two")) << "read at no patience";
                    expect(socket->close(1000, "bye").has_value());
                    auto after = socket->receive(std::chrono::seconds(10));
                    server.join();
                    expect(after && !*after && socket->closed() && socket->closed()->code == 1000);
                    expect(eq(heard.size(), std::size_t{3}) && eq(answers.size(), std::size_t{2}));
                    expect(answers.size() == 2 && eq(answers[0], std::string("echo one")) &&
                           eq(answers[1].size(), std::size_t{70005}));
                    expect(server_saw && server_saw->code == 1000 &&
                           eq(server_saw->reason, std::string("bye")));
                };
            }};
