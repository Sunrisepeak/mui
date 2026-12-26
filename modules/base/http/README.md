# mlibs.http

HTTP/1.1, WebSocket and TLS for a program's own servers and clients. Label: **preview**.

```cpp
import mlibs.http;
namespace http = mlibs::http;

auto server = http::Server::start({.at = {mcpplibs::os::net::address::any_v4(), 8080}},
    [](const http::Request& request) { return http::Reply{.body = "{}"}; },
    [](http::Socket& socket, const http::Request&) { while (auto m = socket.receive(std::chrono::minutes(5))) { /* … */ } });
```

| Part | What |
|---|---|
| readers, writers, `receive` | whole messages from a connection (llhttp, strict), limits before a byte is kept |
| `Framing`, `Socket` | RFC 6455 over wslay, with backpressure |
| `Server`, `Link` | a server with a thread a connection; a client's WebSocket, the page's own in a page |
| feature `tls` | TLS 1.2/1.3 by mbedTLS, and a self-signed identity |

Refused and said: smuggling shapes, unknown versions, broken chunk sizes, over limits (413), violations (1002, 1007, 1009). No permessage-deflate; `Link` takes an address as numbers on a system.

## Agent surface

The transport under an agent's endpoints, with no catalog of its own: what it carries is served by the catalog of the listening program. Its refusals are text that says what was wrong (`not HTTP/1.x: …`, `a body of N bytes (at most M)`).

Details: [HTTP, WebSocket and TLS](../../mlibs/docs/http.md). Test: `mcpp test -p mlibs.http`.
