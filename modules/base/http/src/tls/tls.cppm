// mlibs.http.tls (the feature `tls`) — TLS 1.2 and 1.3 under mlibs.http's streams, by mbedTLS
// (mwrap's collection): a server's handshake on every connection it accepts
// (ServerOptions::secure), a client's to a host it verifies, and a self-signed identity for
// development, tests and a local network. A page served over https reaches only wss: this is what
// lets a browser in. What is carried stays the caller's to protect end to end; TLS here is the
// transport's.
//
//     auto identity = mlibs::http::tls::self_signed({"localhost", "127.0.0.1"});
//     auto secure = mlibs::http::tls::server(*identity);
//     auto server = mlibs::http::Server::start({.at = …, .secure = *secure}, handler, upgrade);
export module mlibs.http.tls;

import std;
import mcpplibs.os;
import mlibs.http;

export namespace mlibs::http::tls {

// A certificate chain (leaf first) and its private key, both PEM.
struct Identity {
    std::string certificate;
    std::string key;
};

// An EC P-256 key and a certificate it signs itself, for `names`: host names and IP addresses, the
// certificate's subject alternative names (the first also its common name), valid from a day
// before now for `days`. Trusted by those who add it (a test's client, a person's browser).
[[nodiscard]] std::expected<Identity, std::string> self_signed(std::span<const std::string> names,
                                                               int days = 30);
[[nodiscard]] std::expected<Identity, std::string>
self_signed(std::initializer_list<std::string> names, int days = 30);

using Secure = std::function<std::expected<std::unique_ptr<Stream>, std::string>(
    mcpplibs::os::ipc::connection)>;

// A server's side: each accepted connection's handshake within `patience`, presenting `identity`
// (ALPN http/1.1). For ServerOptions::secure.
[[nodiscard]] std::expected<Secure, std::string>
server(const Identity& identity, std::chrono::milliseconds patience = std::chrono::seconds(10));

struct Trust {
    std::string
        authorities;     // PEM: the roots (or the self-signed certificates) the peer's must reach
    bool verify = true;  // false: no certificate checked (a test's, never a person's)
};

// A client's side: the handshake with `host` over `connection` within `patience` (SNI, and the
// name checked against the certificate unless `trust.verify` is false).
[[nodiscard]] std::expected<std::unique_ptr<Stream>, std::string>
connect(mcpplibs::os::ipc::connection connection, std::string_view host, const Trust& trust,
        std::chrono::milliseconds patience = std::chrono::seconds(10));

// A client's WebSocket under TLS by address (`wss://HOST:PORT/PATH`, the host as numbers), not waited for.
[[nodiscard]] std::expected<Link, std::string> open(std::string_view address, Trust trust,
                                                    SocketLimits limits = {});

}  // namespace mlibs::http::tls
