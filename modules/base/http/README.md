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

It is a package of its own rather than a tool of `mlibs.utils` because utils takes the standard library alone, and the parser of untrusted network input here is a third-party one (D-377). It replaced the head-only framing that was in `mlibs.utils`; its users (omui's bridge `omui connect`, the page servers and DevTools client of omui's devtools) read whole messages with it.

## Agent surface

The transport under an agent's endpoints, with no catalog of its own: what it carries (a bridge's requests, a page's replies) is served by the catalog of the program that listens. Its refusals are text that says what was wrong (`not HTTP/1.x: …`, `a body of N bytes (at most M)`), so a server can answer them as they are.

## State

Preview. Done: requests and responses read with llhttp (chunked bodies and trailers, pipelining, keep-alive, upgrades and the bytes after them, a response to the connection's end, a HEAD request's answer); malformed input refused for good, covering request smuggling's shapes (two lengths, a length with chunks, a chunked coding that is not last), lines without CR, a space before a colon, a NUL in a value, unknown versions, broken chunk sizes; limits on the head and the body; the writers; `receive` over a connection. Next: WebSocket (RFC 6455) client and server framing with wslay, listening beyond the loopback with backpressure, and the feature `tls` (mbedTLS).

## Users

omui's CLI (`omui connect`'s bridge), omui's devtools (the test page servers, the DevTools endpoint's client).

Run `mcpp test -p mlibs.http`.
