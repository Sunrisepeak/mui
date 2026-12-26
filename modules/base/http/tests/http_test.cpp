// mlibs.http: messages read whole however they arrive (byte by byte, several at once), their
// bodies by length, in chunks or to the end; an upgrade and what follows it; malformed and
// oversized input refused; the writers; a message received from a loopback connection.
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

// Every byte fed on its own: the reader holds nothing back between pieces.
template <class Reader>
std::expected<void, std::string> bytewise(Reader& reader, std::string_view text) {
    for (const char letter : text)
        if (auto fed = reader.feed(std::string_view(&letter, 1)); !fed)
            return fed;
    return {};
}

template <class Reader>
std::string refusal(std::string_view text, http::Limits limits = {}) {
    Reader reader(limits);
    const auto fed = reader.feed(text);
    return fed ? std::string() : fed.error();
}

}  // namespace

static UTest reading{
    "http.read", [] {
        "a request read a byte at a time: method, path, query, headers in lower case, the body"_test =
            [] {
                const std::string sent =
                    "POST /omui/v1/next?session=ab%20c&x=1 HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                    "Content-Length: 5\r\nOrigin:  http://a \r\n\r\nhello";
                http::RequestReader reader;
                expect(bytewise(reader, sent.substr(0, 30)).has_value() && !reader.next() &&
                       reader.inside());
                expect(bytewise(reader, sent.substr(30)).has_value());
                const auto request = reader.next();
                expect(request.has_value() && !reader.inside());
                if (!request)
                    return;
                expect(eq(request->method, std::string("POST")) &&
                       eq(request->path, std::string("/omui/v1/next")));
                expect(eq(request->query, std::string("session=ab%20c&x=1")) &&
                       eq(request->body, std::string("hello")));
                expect(eq(request->header("origin"), std::string_view("http://a")) &&
                       eq(request->header("host"), std::string_view("127.0.0.1")));
                expect(request->keep_alive && !request->upgrade);
                expect(eq(http::decoded(http::query_value(request->query, "session")),
                          std::string("ab c")) &&
                       eq(http::query_value(request->query, "y"), std::string()));
            };

        "chunked bodies put together, a request's and a response's; trailers read past"_test = [] {
            http::RequestReader requests;
            expect(bytewise(requests,
                            "PUT /up HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n"
                            "4\r\nWiki\r\n6;note=x\r\npedia \r\n0\r\nExpires: never\r\n\r\n")
                       .has_value());
            const auto request = requests.next();
            expect(request && eq(request->body, std::string("Wikipedia ")));
            http::ResponseReader responses;
            expect(responses
                       .feed("HTTP/1.1 200 OK\r\nTransfer-Encoding: "
                             "chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n")
                       .has_value());
            const auto response = responses.next();
            expect(response && response->status == 200 && eq(response->body, std::string("abc")) &&
                   eq(response->reason, std::string("OK")));
        };

        "several messages on one connection, each whole in turn; who keeps it alive; nothing after a close"_test =
            [] {
                http::RequestReader reader;
                expect(reader
                           .feed("GET /a HTTP/1.1\r\nHost: h\r\n\r\nGET /b HTTP/1.0\r\nConnection: "
                                 "keep-alive\r\n\r\n"
                                 "GET /c HTTP/1.1\r\nHost: h\r\nConnection: close\r\n\r\n")
                           .has_value());
                const auto first = reader.next(), second = reader.next(), third = reader.next();
                expect(first && second && third && !reader.next());
                if (!first || !second || !third)
                    return;
                expect(eq(first->path, std::string("/a")) && eq(second->path, std::string("/b")) &&
                       eq(third->path, std::string("/c")));
                expect(first->keep_alive && second->keep_alive && !third->keep_alive);
                const auto after = reader.feed("GET /d HTTP/1.1\r\nHost: h\r\n\r\n");
                expect(!after.has_value() && !reader.next())
                    << "a request after the one that closed the connection";
                http::RequestReader old;
                expect(old.feed("GET /e HTTP/1.0\r\n\r\n").has_value());
                const auto plain = old.next();
                expect(plain && !plain->keep_alive) << "HTTP/1.0 closes unless asked";
            };

        "an upgrade ends the reading: what follows is the new protocol's, however it arrives"_test =
            [] {
                http::RequestReader reader;
                expect(reader
                           .feed("GET /socket HTTP/1.1\r\nHost: h\r\nUpgrade: "
                                 "websocket\r\nConnection: Upgrade\r\n"
                                 "Sec-WebSocket-Version: 13\r\n\r\n\x81\x05")
                           .has_value());
                expect(reader.feed("hello").has_value());
                const auto request = reader.next();
                expect(request && request->upgrade && reader.ended());
                expect(eq(reader.rest(), std::string("\x81\x05hello")) &&
                       eq(reader.rest(), std::string()));
                http::ResponseReader answer;
                expect(
                    bytewise(answer,
                             "HTTP/1.1 101 Switching Protocols\r\nUpgrade: "
                             "websocket\r\nConnection: Upgrade\r\n"
                             "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n\x81\x02hi")
                        .has_value());
                const auto response = answer.next();
                expect(response && response->status == 101 && response->upgrade &&
                       eq(response->header("sec-websocket-accept"),
                          std::string_view("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=")));
                expect(eq(answer.rest(), std::string("\x81\x02hi")));
            };

        "a response to the connection's end is whole at the end; one cut short is an error"_test =
            [] {
                http::ResponseReader open_ended;
                expect(open_ended.feed("HTTP/1.0 200 OK\r\n\r\nall of ").has_value() &&
                       !open_ended.next());
                expect(open_ended.feed("it").has_value() && open_ended.end().has_value());
                const auto response = open_ended.next();
                expect(response && eq(response->body, std::string("all of it")) &&
                       open_ended.ended());
                http::ResponseReader cut;
                expect(cut.feed("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nshort").has_value());
                expect(!cut.end().has_value() && !cut.next());
                http::ResponseReader heading;
                heading.expect_head();
                expect(heading
                           .feed("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\nHTTP/1.1 204 No "
                                 "Content\r\n\r\n")
                           .has_value());
                const auto head = heading.next(), after = heading.next();
                expect(head && head->body.empty() && after && after->status == 204);
            };

        "malformed input refused for good: not HTTP, smuggling's shapes, broken lines and tokens"_test =
            [] {
                using Requests = http::RequestReader;
                expect(!refusal<Requests>("HELLO\r\n\r\n").empty());
                expect(
                    !refusal<Requests>("GET / HTTP/1.1\r\nContent-Length: lots\r\n\r\n").empty());
                expect(!refusal<Requests>(
                            "GET / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\nab")
                            .empty());
                expect(!refusal<Requests>("POST / HTTP/1.1\r\nContent-Length: "
                                          "3\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n")
                            .empty());
                expect(!refusal<Requests>(
                            "POST / HTTP/1.1\r\nTransfer-Encoding: chunked, identity\r\n\r\n")
                            .empty());
                expect(!refusal<Requests>("GET / HTTP/1.1\r\nHost : h\r\n\r\n")
                            .empty());  // a space before the colon
                expect(
                    !refusal<Requests>("GET / HTTP/1.1\nHost: h\n\n").empty());  // lines without CR
                expect(!refusal<Requests>(std::string("GET / HTTP/1.1\r\nX: a\0b\r\n\r\n", 26))
                            .empty());
                expect(!refusal<Requests>("GET / HTTP/9.9\r\n\r\n").empty());
                expect(!refusal<Requests>(
                            "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n")
                            .empty());
                expect(!refusal<http::ResponseReader>("SSH-2.0-OpenSSH\r\n\r\n").empty());
                expect(!refusal<http::ResponseReader>("HTTP/1.1 2000 OK\r\n\r\n").empty());
                http::RequestReader reader;
                expect(!reader.feed("BREW / HTCPCP/1.0\r\n\r\n").has_value());
                expect(!reader.feed("GET / HTTP/1.1\r\n\r\n").has_value() && !reader.next())
                    << "an error is final";
            };

        "limits hold before the bytes are kept: the head, a declared body, a body in chunks"_test =
            [] {
                const http::Limits small{.head = 256, .body = 16};
                http::RequestReader long_head(small);
                expect(!long_head.feed("GET /" + std::string(300, 'a') + " HTTP/1.1\r\n\r\n")
                            .has_value() &&
                       long_head.too_large());
                http::RequestReader many(small);
                std::string headers = "GET / HTTP/1.1\r\n";
                for (int index = 0; index < 100; ++index)
                    headers += "a:\r\n";  // small headers, each counted with its framing
                expect(!many.feed(headers + "\r\n").has_value() && many.too_large());
                http::RequestReader declared(small);
                expect(
                    !declared.feed("POST / HTTP/1.1\r\nContent-Length: 17\r\n\r\n").has_value() &&
                    declared.too_large())
                    << "refused at its head, before any of the body";
                http::RequestReader chunked(small);
                expect(!chunked
                            .feed("POST / HTTP/1.1\r\nTransfer-Encoding: "
                                  "chunked\r\n\r\n10\r\n0123456789abcdef\r\n1\r\nx\r\n")
                            .has_value() &&
                       chunked.too_large());
                http::RequestReader exact(small);
                expect(exact.feed("POST / HTTP/1.1\r\nContent-Length: 16\r\n\r\n0123456789abcdef")
                           .has_value() &&
                       exact.next());
                expect(!refusal<http::RequestReader>("HELLO\r\n\r\n", small).empty());
            };
    }};

static UTest writing{
    "http.write", [] {
        "a response's framing; reasons; decoding leaves a broken escape as it is; media types"_test =
            [] {
                expect(eq(http::response(404, "", {.type = "text/plain"}),
                          std::string(
                              "HTTP/1.1 404 Not Found\r\nContent-Type: "
                              "text/plain\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")));
                expect(http::response(200, "{}", {.headers = {{"Cache-Control", "no-store"}}})
                           .ends_with("Cache-Control: no-store\r\n\r\n{}"));
                expect(eq(http::response(404, "", {.type = "", .keep_alive = true}),
                          std::string("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: "
                                      "keep-alive\r\n\r\n")));
                expect(eq(http::decoded("a%2Fb%zz%4"), std::string("a/b%zz%4")));
                expect(eq(http::media_type(".wasm"), std::string_view("application/wasm")) &&
                       eq(http::media_type(".xyz"), std::string_view("application/octet-stream")));
            };

        "a client's request: its line, Host, the headers given, the body's length; read back"_test =
            [] {
                expect(
                    eq(http::request("GET", "/json/version", "127.0.0.1:9222"),
                       std::string("GET /json/version HTTP/1.1\r\nHost: 127.0.0.1:9222\r\n\r\n")));
                const std::string posted =
                    http::request("POST", "/out", "localhost", {{"Origin", "null"}}, "hi");
                expect(eq(posted, std::string("POST /out HTTP/1.1\r\nHost: localhost\r\nOrigin: "
                                              "null\r\nContent-Length: 2\r\n\r\nhi")));
                http::RequestReader reader;
                expect(reader.feed(posted).has_value());
                const auto request = reader.next();
                expect(request && eq(request->body, std::string("hi")) &&
                       eq(request->header("origin"), std::string_view("null")));
                http::ResponseReader answers;
                expect(answers.feed(http::response(200, "{\"a\":1}", {.keep_alive = true}))
                           .has_value());
                const auto response = answers.next();
                expect(response && response->keep_alive &&
                       eq(response->body, std::string("{\"a\":1}")) &&
                       eq(response->header("content-type"), std::string_view("application/json")));
            };
    }};

static UTest receiving{
    "http.receive", loopback_listening, [] {
        "from a connection: two requests sent together, then an answer that runs to the end"_test =
            [] {
                auto listener = os::net::loopback_listener::listen(0);
                expect(listener.has_value());
                if (!listener)
                    return;
                const std::uint16_t port = listener->port();
                std::vector<std::string> paths;
                std::jthread server([&] {
                    auto accepted = listener->accept();
                    if (!accepted)
                        return;
                    http::RequestReader reader;
                    for (int index = 0; index < 2; ++index) {
                        auto request = http::receive(*accepted, reader, std::chrono::seconds(10));
                        if (!request || !*request)
                            return;
                        paths.push_back((*request)->path + ":" + (*request)->body);
                    }
                    static_cast<void>(accepted->write("HTTP/1.0 200 OK\r\n\r\n"));
                    static_cast<void>(accepted->write("to the end"));
                    accepted->shutdown_write();
                });
                auto client = os::net::connect_loopback(port);
                expect(client.has_value());
                if (!client)
                    return;
                const std::string both = http::request("POST", "/one", "h", {}, "1") +
                                         http::request("POST", "/two", "h", {}, "22");
                expect(client->write(both.substr(0, 7)).has_value() &&
                       client->write(both.substr(7)).has_value());
                http::ResponseReader answers;
                const auto response = http::receive(*client, answers, std::chrono::seconds(10));
                server.join();
                expect(response && *response && eq((*response)->body, std::string("to the end")));
                expect(eq(paths, std::vector<std::string>{"/one:1", "/two:22"}));
                expect(answers.ended()) << "the connection's end, seen";
            };

        "patience runs out without a whole message: nothing yet, what arrived kept; a broken one: an error"_test =
            [] {
                auto listener = os::net::loopback_listener::listen(0);
                expect(listener.has_value());
                if (!listener)
                    return;
                auto client = os::net::connect_loopback(listener->port());
                auto accepted = listener->accept();
                expect(client.has_value() && accepted.has_value());
                if (!client || !accepted)
                    return;
                expect(client->write("GET /slow HTTP/1.1\r\nHo").has_value());
                http::RequestReader reader;
                const auto early = http::receive(*accepted, reader, std::chrono::milliseconds(100));
                expect(early && !*early && reader.inside() && !reader.ended());
                expect(client->write("st: h\r\n\r\n").has_value());
                const auto later = http::receive(*accepted, reader, std::chrono::seconds(10));
                expect(later && *later && eq((*later)->path, std::string("/slow")));
                expect(client->write("GET / HTTP/1.1\r\nContent-Length: 9\r\n\r\ncut").has_value());
                client->shutdown_write();
                const auto cut = http::receive(*accepted, reader, std::chrono::seconds(10));
                expect(!cut.has_value()) << "the connection ended inside a message";
            };
    }};
