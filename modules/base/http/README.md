# mlibs.http

HTTP/1.1 for a program's own servers and clients, once for the whole repository. A reader takes what has arrived on a connection, in pieces of any size, and gives back whole messages. Parsing is llhttp's (Node.js's parser, through mwrap's collection), run strict with no lenient flag. Bodies come by Content-Length, in chunks, or (a response) to the connection's end. Several messages may follow one another on one connection. A message that upgrades the connection (WebSocket's handshake) ends the reading and leaves what follows it to the new protocol. Every limit holds before a byte is kept: the head (its line and headers, each header counted with its framing) and the body, with a declared length over the limit refused at the head. Writers frame a request or a response, and `receive` reads one whole message from a connection of `mcpplibs.os`.

```cpp
import mlibs.http;
namespace http = mlibs::http;

http::RequestReader reader({.head = 64 * 1024, .body = 8 * 1024 * 1024});
while (auto request = http::receive(connection, reader, std::chrono::seconds(10))) {
    if (!*request) break;                          // none whole in time, or the connection ended
    connection.write(http::response(200, (*request)->body, {.type = http::media_type(".json"),
                                                            .keep_alive = (*request)->keep_alive}));
}
// an error: malformed or over a limit (reader.too_large(): 413 rather than 400); close the connection

connection.write(http::request("GET", "/json/version", "127.0.0.1:9222"));
http::ResponseReader answers;
auto answer = http::receive(connection, answers, std::chrono::seconds(5));   // status, headers, body
```

WebSocket (RFC 6455): `websocket_request`, `websocket_response` and `websocket_accepted` carry out the handshake over the HTTP above (tokens in lists, case aside; a key that is not 16 bytes, another version or another method refused: 400, or 426 with the version spoken). `Framing` is the protocol with no connection. Bytes go in, messages and the bytes to write come out, and wslay (through mwrap's collection) does the framing: pings are answered, fragments are joined, text is checked as UTF-8, and a violation closes with its code (1002 for the protocol, 1007 for text that is not UTF-8, 1009 for a message over the limit). `Socket` runs it over a connection of `mcpplibs.os`, a client's or a server's, and one thread may send while another receives. Backpressure: a send that would put more than `SocketLimits::queued` bytes in waiting is refused, so the sender writes what waits first.

```cpp
auto socket = http::Socket::connect(std::move(connection), "/devtools/page/1", "127.0.0.1:9222", std::chrono::seconds(30));
socket->send(R"({"id":1,"method":"Page.navigate"})");
auto message = socket->receive(std::chrono::seconds(10));   // a Message, nothing in time, or why not
```

It is a package of its own rather than a tool of `mlibs.utils` because utils takes the standard library alone, and the parser of untrusted network input here is a third-party one (D-377). It replaced the head-only framing that was in `mlibs.utils`; its users (omui's bridge `omui connect`, the page servers and DevTools client of omui's devtools) read whole messages with it.

## Agent surface

The transport under an agent's endpoints, with no catalog of its own: what it carries (a bridge's requests, a page's replies) is served by the catalog of the program that listens. Its refusals are text that says what was wrong (`not HTTP/1.x: …`, `a body of N bytes (at most M)`), so a server can answer them as they are.

## State

Preview. Done: requests and responses read with llhttp (chunked bodies and trailers, pipelining, keep-alive, upgrades and the bytes after them, a response to the connection's end, a HEAD request's answer); malformed input refused for good, covering request smuggling's shapes (two lengths, a length with chunks, a chunked coding that is not last), lines without CR, a space before a colon, a NUL in a value, unknown versions, broken chunk sizes; limits on the head and the body; the writers; `receive` over a connection. WebSocket: the handshake (RFC 6455's example key, refusals), framing with wslay both ways (every length's encoding to 3 MiB, masks, fragments with pings between, the protocol's violations closed with 1002, 1007 or 1009, including the frames wslay fails without a code), backpressure on what waits to be written, a client and a server over the loopback; the DevTools client of omui's devtools uses it. Next: listening beyond the loopback, with backpressure and disconnection over the connection itself; the feature `tls` (mbedTLS); a subset of the Autobahn suite's cases.

## Users

omui's CLI (`omui connect`'s bridge), omui's devtools (the test page servers, the DevTools endpoint's client and its page's WebSocket).

Run `mcpp test -p mlibs.http`.
