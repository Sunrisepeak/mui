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

`Server` serves HTTP/1.1 and WebSocket from a thread per connection, at the endpoint it is given: the loopback by default, or the unspecified address (`any_v4`, `any_v6`) so that other machines reach it (mcpplibs.os 0.4.19's TCP). Requests are kept alive when the client asks. One that is not HTTP is answered 400, one over the limits 413, a connection past `connections` 503 with Retry-After, and a connection with no whole request in `idle` is closed. An upgrade goes to the `upgrade` handler as a `Socket`. A `Socket` writes from a thread of its own, so a peer that reads slowly holds back only that writer: sends are refused once `queued` bytes wait. While it receives, it watches its peer. With nothing heard for `heartbeat` it pings, and it gives the peer up after `silence` with nothing heard (gone without a close) or when a write has not finished in `stall` (it reads nothing).

```cpp
auto server = http::Server::start({.at = {mcpplibs::os::net::address::any_v4(), 8080}},
    [](const http::Request& request) { return http::Reply{.body = "{}"}; },
    [](http::Socket& socket, const http::Request&) { while (auto message = socket.receive(std::chrono::minutes(5))) { /* … */ } });
```

`Link` is a client's WebSocket opened by address and not waited for: `Link::open("ws://127.0.0.1:7700/agent")` returns at once, what is sent before it is open goes out then, and `receive` with no patience gives what has arrived. A connection that takes minutes to fail holds no one up. In a page it is the page's own WebSocket, `wss://` too, whose certificate the browser checks; on a system `mlibs::http::tls::open` opens one under TLS.

The feature `tls` (`import mlibs.http.tls;`, D-379) puts TLS 1.2 and 1.3 under the streams, by mbedTLS (mwrap's collection). `server(identity)` is `ServerOptions::secure`: each accepted connection's handshake, presenting a certificate chain and its key, ALPN http/1.1. `connect(connection, host, trust)` is a client's handshake, checking the certificate and the host name (`verify = false` only for a test). `self_signed(names)` makes an EC P-256 key and a certificate it signs for host names and addresses (development, tests, a local network where the person adds it). A page served over https reaches only wss: this is what lets a browser in. The stream keeps its TLS context and the ciphertext either side of it, so no call into mbedTLS blocks and a Socket's reader and writer share it.

```cpp
auto identity = http::tls::self_signed({"localhost", "192.168.1.20"});
auto server = http::Server::start({.at = {mcpplibs::os::net::address::any_v4(), 8443}, .secure = *http::tls::server(*identity)}, handler, upgrade);
auto stream = http::tls::connect(std::move(connection), "localhost", {.authorities = identity->certificate});
```

It is a package of its own rather than a tool of `mlibs.utils` because utils takes the standard library alone, and the parser of untrusted network input here is a third-party one (D-377). It replaced the head-only framing that was in `mlibs.utils`; its users (omui's bridge `omui connect`, the page servers and DevTools client of omui's devtools) read whole messages with it.

## Agent surface

The transport under an agent's endpoints, with no catalog of its own: what it carries (a bridge's requests, a page's replies) is served by the catalog of the program that listens. Its refusals are text that says what was wrong (`not HTTP/1.x: …`, `a body of N bytes (at most M)`), so a server can answer them as they are.

## State

Preview. Done:
- HTTP/1.1 with llhttp: requests and responses (chunked bodies and trailers, pipelining, keep-alive, upgrades and the bytes after them, a response to the connection's end, a HEAD request's answer); malformed input refused for good, including request smuggling's shapes (two lengths, a length with chunks, a chunked coding that is not last), lines without CR, a space before a colon, a NUL in a value, unknown versions, broken chunk sizes; limits on the head and the body; the writers; `receive`.
- WebSocket with wslay: the handshake and its refusals; framing both ways (every length's encoding to 3 MiB, masks, fragments with pings between); violations closed with 1002, 1007 or 1009, including the two shapes wslay answers without a code (a frame it cannot read, a close of one byte), which the framing closes with 1002 itself; backpressure; a client and a server over a connection.
- A subset of the Autobahn test suite (tests/autobahn_test.cpp): its sections 1 (text and binary of 0 to 65536 bytes), 2 (pings and pongs), 3 (reserved bits), 4 (reserved opcodes), 5 (fragmentation), 6 (UTF-8, whole and across fragments), 7 (close codes and reasons) and 9 (1 and 4 MiB, whole and in 64 KiB fragments), each case's frames written as the suite's client writes them. The suite itself (wstest, a Python 2 program, or its Docker image) does not run on this machine; its compression cases (12, 13) are not offered (no permessage-deflate).
- The server at any address (mcpplibs.os 0.4.19): reached over IPv4's and IPv6's loopback, kept alive, 400 and 413, 503 past the limit, idle connections closed; a peer that reads nothing (2.9 MB taken before the sends were refused, then given up at the 300 ms stall), one gone without a close, one that answers no ping (given up after its silence).
- TLS (the feature `tls`): https and wss on the loopback with the client verifying the certificate and the name (a 1 MiB wss message echoed), another certificate trusted, a name the certificate lacks and plain HTTP to the TLS listener each refused; a real headless Chromium on an https page of the TLS server, its WebSocket over wss echoed (omui devtools' cdp_test).
- Users moved onto it: omui's bridge, omui devtools' page servers and DevTools client.

Next: a host's name looked up for `Link` on a system (an address is numbers now).

## Users

omui's CLI (`omui connect`'s bridge), omui's devtools (the test page servers on its `Server`, the DevTools endpoint's client and its page's WebSocket).

Run `mcpp test -p mlibs.http`.
