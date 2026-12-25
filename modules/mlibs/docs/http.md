# HTTP, WebSocket and TLS

[`mlibs.http`](../../base/http) (preview) is HTTP/1.1 for a program's own servers and clients, once for the whole system. It is a package apart from `utils` because the parser of untrusted network input is a third-party one (llhttp).

## Messages

A reader takes what has arrived on a connection, in pieces of any size, and gives back whole messages; llhttp runs strict with no lenient flag. Bodies come by Content-Length, in chunks, or (a response) to the connection's end; messages may follow one another; an upgrade ends the reading and leaves what follows to the new protocol. Limits hold before a byte is kept: the head (its line and headers, each counted with its framing) and the body, a declared length over the limit refused at the head. Writers frame requests and responses, and `receive` reads one whole message from a connection of `mcpplibs.os`. Request smuggling's shapes (two lengths, a length with chunks, a chunked coding that is not last), lines without CR, a space before a colon, NUL in a value, unknown versions and broken chunk sizes are refused for good.

```cpp
http::RequestReader reader({.head = 64 * 1024, .body = 8 * 1024 * 1024});
while (auto request = http::receive(connection, reader, std::chrono::seconds(10))) {
    if (!*request) break;                          // none whole in time, or the connection ended
    connection.write(http::response(200, (*request)->body, {.type = http::media_type(".json"),
                                                            .keep_alive = (*request)->keep_alive}));
}
// an error: malformed or over a limit (reader.too_large(): 413 rather than 400); close the connection
```

## WebSocket

`websocket_request`, `websocket_response` and `websocket_accepted` carry out RFC 6455's handshake over the HTTP above; a key that is not 16 bytes, another version or method is refused (400, or 426 with the version spoken). `Framing` is the protocol with no connection, on wslay: pings answered, fragments joined, text checked as UTF-8, a violation closed with 1002, 1007 or 1009. `Socket` runs it over a connection, one thread sending while another receives. A send that would put more than `SocketLimits::queued` bytes in waiting is refused (backpressure).

```cpp
auto socket = http::Socket::connect(std::move(connection), "/devtools/page/1", "127.0.0.1:9222", std::chrono::seconds(30));
socket->send(R"({"id":1,"method":"Page.navigate"})");
auto message = socket->receive(std::chrono::seconds(10));   // a Message, nothing in time, or why not
```

## Server and link

`Server` serves HTTP/1.1 and WebSocket with a thread a connection at the address given: the loopback by default, or `any_v4`/`any_v6`. Requests are kept alive when the client asks. A request that is not HTTP is answered 400, one over the limits 413, a connection past `connections` 503 with Retry-After, and a connection with no whole request in `idle` is closed. An upgrade goes to the `upgrade` handler as a `Socket`, which writes from a thread of its own; with nothing heard for `heartbeat` it pings, and it gives the peer up after `silence` or when a write has not finished in `stall`.

```cpp
auto server = http::Server::start({.at = {mcpplibs::os::net::address::any_v4(), 8080}},
    [](const http::Request& request) { return http::Reply{.body = "{}"}; },
    [](http::Socket& socket, const http::Request&) { while (auto m = socket.receive(std::chrono::minutes(5))) { /* … */ } });
```

`Link` is a client's WebSocket opened by address and not waited for: `Link::open("ws://127.0.0.1:7700/agent")` returns at once, what is sent before it opens goes out then, and `receive` with no patience gives what has arrived. In a page it is the page's own WebSocket (`wss://` too); on a system `mlibs::http::tls::open` opens one under TLS.

## TLS

The feature `tls` (`import mlibs.http.tls;`) puts TLS 1.2 and 1.3 under the streams, by mbedTLS. `server(identity)` is `ServerOptions::secure` (ALPN http/1.1); `connect(connection, host, trust)` checks the certificate and the host name (`verify = false` for tests only); `self_signed(names)` makes an EC P-256 key and a certificate for development, tests and a local network. No call into mbedTLS blocks, so a Socket's reader and writer share the stream.

```cpp
auto identity = http::tls::self_signed({"localhost", "192.168.1.20"});
auto server = http::Server::start({.at = {mcpplibs::os::net::address::any_v4(), 8443}, .secure = *http::tls::server(*identity)}, handler, upgrade);
auto stream = http::tls::connect(std::move(connection), "localhost", {.authorities = identity->certificate});
```

## Evidence and limits

- Framing and limits, malformed input, chunked bodies, pipelining and upgrades are tests of the package; Autobahn's sections 1–7 and 9 are written as the suite's client writes them (the suite itself is a Python 2 program or a Docker image; its compression cases are not offered, there being no permessage-deflate).
- The server is reached over IPv4's and IPv6's loopback; a peer that reads nothing is refused further sends and then given up at the stall.
- TLS: https and wss on the loopback with certificate and name verified; a headless Chromium's page served over https has its WebSocket over wss echoed.
- `Link` takes an address as numbers on a system; looking a host's name up is not done.

Users: omui's bridge (`omui connect`), its devtools' page servers and DevTools client.
