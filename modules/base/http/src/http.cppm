// mlibs.http — HTTP/1.1 for a program's own servers and clients. A reader takes what has arrived
// on a connection, in pieces of any size, and gives back whole messages: llhttp parses them
// (strict: no lenient flag is set), bodies come by Content-Length, in chunks or, for a response,
// to the connection's end; several messages may follow one another on one connection; a message
// that upgrades the connection ends the reading and leaves what follows it to the new protocol.
// Every limit holds before a byte is kept. Writers frame a request or a response; `receive`
// reads one whole message from a connection of mcpplibs.os. WebSocket (RFC 6455) is below: the
// handshake over these messages, the framing (wslay), and a socket over a connection.
//
//     mlibs::http::RequestReader reader;
//     auto request = mlibs::http::receive(connection, reader, std::chrono::seconds(10));
//     if (request && *request) connection.write(mlibs::http::response(200, (*request)->body));
export module mlibs.http;

import std;
import mcpplibs.os;

namespace mlibs::http {
struct Parser;       // llhttp's state and what it has read (the implementation's)
struct SocketState;  // wslay's state and the bytes in and out
}  // namespace mlibs::http

export namespace mlibs::http {

using Headers = std::vector<std::pair<std::string, std::string>>;

// The first header of that (lower-case) name, or empty.
[[nodiscard]] std::string_view header(const Headers& headers, std::string_view name);

struct Request {
    std::string method, path, query;  // path without the query; both as sent (not decoded)
    Headers headers;                  // names in lower case, in order; values trimmed
    std::string body;                 // whole: by its length or its chunks put together
    bool keep_alive = false;          // the connection may carry another request after it
    bool upgrade = false;             // it asks for another protocol (WebSocket's handshake)

    // The first header of that (lower-case) name, or empty.
    [[nodiscard]] std::string_view header(std::string_view name) const;
};

struct Response {
    int status = 0;
    std::string reason;
    Headers headers;  // names in lower case, in order; values trimmed
    std::string body;
    bool keep_alive = false;
    bool upgrade = false;  // 101: the connection carries the protocol switched to

    // The first header of that (lower-case) name, or empty.
    [[nodiscard]] std::string_view header(std::string_view name) const;
};

struct Limits {
    std::size_t head = 64 * 1024;        // a message's line and headers
    std::size_t body = 8 * 1024 * 1024;  // its body (a Content-Length over it is refused at once)
};

// Requests from what a client sends. An error is final: the connection is not HTTP, or broke a
// limit, and is to be closed (a server answers 400, or 413 for a body over the limit).
class RequestReader {
public:
    explicit RequestReader(Limits limits = {});
    RequestReader(RequestReader&&) noexcept;
    RequestReader& operator=(RequestReader&&) noexcept;
    ~RequestReader();

    // What arrived next; each message it completes waits in `next`. Nothing is read past an
    // upgrade.
    std::expected<void, std::string> feed(std::string_view arrived);
    // The connection ended: an error when it ended inside a message.
    std::expected<void, std::string> end();
    // The oldest whole message not yet taken.
    [[nodiscard]] std::optional<Request> next();
    // A message has begun and is not whole yet.
    [[nodiscard]] bool inside() const noexcept;
    // `end` was called, or a message upgraded the connection: nothing more is read.
    [[nodiscard]] bool ended() const noexcept;
    // What followed the upgrading message, taken (the new protocol's first bytes).
    [[nodiscard]] std::string rest();
    // The message too large for the limits is what failed (413 rather than 400).
    [[nodiscard]] bool too_large() const noexcept;
private:
    std::unique_ptr<Parser> parser_;
};

// Responses from what a server sends. A response with neither a length nor chunks runs to the
// connection's end: it is whole once `end` is called.
class ResponseReader {
public:
    explicit ResponseReader(Limits limits = {});
    ResponseReader(ResponseReader&&) noexcept;
    ResponseReader& operator=(ResponseReader&&) noexcept;
    ~ResponseReader();

    std::expected<void, std::string> feed(std::string_view arrived);
    std::expected<void, std::string> end();
    [[nodiscard]] std::optional<Response> next();
    [[nodiscard]] bool inside() const noexcept;
    [[nodiscard]] bool ended() const noexcept;
    [[nodiscard]] std::string rest();
    // The next response answers a HEAD request: it has no body whatever its headers say.
    void expect_head();
private:
    std::unique_ptr<Parser> parser_;
};

// A connection's bytes, read and written: a connection of mcpplibs.os as it is (`plain`), or under
// TLS (the feature `tls`: mlibs.http.tls). Readers, sockets and the server run over it.
class Stream {
public:
    virtual ~Stream() = default;
    // One chunk within `timeout`: nothing when none came in time, empty at the end.
    [[nodiscard]] virtual std::expected<std::optional<std::string>, std::string>
    read_for(std::chrono::milliseconds timeout) = 0;
    [[nodiscard]] virtual std::expected<void, std::string> write(std::string_view bytes) = 0;
    virtual void shutdown_write() = 0;
    // Both directions ended: a thread reading wakes with the end, one writing fails. Safe from
    // another thread while one reads or writes.
    virtual void shutdown() = 0;
};

// `connection` as a Stream, its bytes as they are.
[[nodiscard]] std::unique_ptr<Stream> plain(mcpplibs::os::ipc::connection connection);

// One whole message from `stream` into `reader`, within `patience` in all: one the reader already
// holds first. Nothing when none is whole by then (the reader keeps what arrived; after the
// connection's end `reader.ended()`); an error for a malformed message, one over the limits, one
// cut short, or a connection that failed.
[[nodiscard]] std::expected<std::optional<Request>, std::string>
receive(Stream& stream, RequestReader& reader, std::chrono::milliseconds patience);
[[nodiscard]] std::expected<std::optional<Response>, std::string>
receive(Stream& stream, ResponseReader& reader, std::chrono::milliseconds patience);
// The same from a connection of mcpplibs.os.
[[nodiscard]] std::expected<std::optional<Request>, std::string>
receive(mcpplibs::os::ipc::connection& connection, RequestReader& reader,
        std::chrono::milliseconds patience);
[[nodiscard]] std::expected<std::optional<Response>, std::string>
receive(mcpplibs::os::ipc::connection& connection, ResponseReader& reader,
        std::chrono::milliseconds patience);

// A query's value for `key` (the first; not decoded), or empty.
[[nodiscard]] std::string query_value(std::string_view query, std::string_view key);

// %XX decoded (a path or a query value); '+' left as it is.
[[nodiscard]] std::string decoded(std::string_view text);

struct Options {
    std::string_view type = "application/json";  // empty: no Content-Type
    Headers headers;                             // more, as given
    bool keep_alive = false;                     // Connection: keep-alive rather than close
};

// A whole response: status line, Content-Type, Content-Length, Connection (close unless kept
// alive), the extra headers, the body.
[[nodiscard]] std::string response(int status, std::string_view body, const Options& options = {});

// A request's head and body: the request line, Host, the headers given, Content-Length when there
// is a body, the blank line. `target` is the path and query as sent.
[[nodiscard]] std::string request(std::string_view method, std::string_view target,
                                  std::string_view host, const Headers& headers = {},
                                  std::string_view body = {});

// The status's reason phrase ("OK", "Not Found"…; "Error" for one not listed).
[[nodiscard]] std::string_view reason(int status);

// A file's media type by its extension (".html", ".js", ".wasm", ".json", ".png", ".webp", ".ttf",
// ".md", ".svg", ".css", ".data"…); application/octet-stream otherwise.
[[nodiscard]] std::string_view media_type(std::string_view extension);

// --- WebSocket (RFC 6455) ---------------------------------------------------------------------

// The 16 random bytes of a client's Sec-WebSocket-Key, in base64.
[[nodiscard]] std::string websocket_key();
// The Sec-WebSocket-Accept a server answers `key` with.
[[nodiscard]] std::string websocket_accept(std::string_view key);
// A client's upgrade request for `target` on `host` (the key from websocket_key).
[[nodiscard]] std::string websocket_request(std::string_view target, std::string_view host,
                                            std::string_view key, const Headers& headers = {});
// A server's 101 answer to a request that asks to upgrade, or why the request does not
// (answer 400, or 426 with Sec-WebSocket-Version: 13 for another version).
[[nodiscard]] std::expected<std::string, std::string>
websocket_response(const Request& request, const Headers& headers = {});
// Whether a server's answer accepts the upgrade asked with `key`.
[[nodiscard]] std::expected<void, std::string> websocket_accepted(const Response& response,
                                                                  std::string_view key);

enum class Role : std::uint8_t { client, server };  // a client masks what it sends

struct SocketLimits {
    std::size_t message = 16 * 1024 * 1024;  // a message received (larger: closed with 1009)
    std::size_t queued = 64 * 1024 * 1024;   // what waits to be written (more: the send refused)
    // A Socket's watch on its peer, kept while it receives (zero: none): a ping after `heartbeat`
    // with nothing heard; the peer given up after `silence` with nothing heard (gone without a
    // close: a cable pulled, a machine asleep), or when a write has not finished in `stall` (it
    // reads nothing).
    std::chrono::milliseconds heartbeat{20000};
    std::chrono::milliseconds silence{60000};
    std::chrono::milliseconds stall{30000};
};

struct Message {
    bool binary = false;
    std::string data;  // text: valid UTF-8 (a text message that is not closes with 1007)
};

struct Closing {
    std::uint16_t code = 1005;  // 1005: none given
    std::string reason;
};

// WebSocket's framing, no connection: frames read from what arrived (pings answered, fragments
// joined, UTF-8 checked, every rule of RFC 6455 held: a violation closes with its code), messages
// queued to be sent and the bytes to write taken. wslay does the framing.
class Framing {
public:
    explicit Framing(Role role, SocketLimits limits = {});
    Framing(Framing&&) noexcept;
    Framing& operator=(Framing&&) noexcept;
    ~Framing();

    // What arrived next: whole messages wait in `next`; a close is answered.
    std::expected<void, std::string> feed(std::string_view arrived);
    [[nodiscard]] std::optional<Message> next();

    // Queued, to go out with `outgoing`; refused when it would put more than the limit in waiting
    // (backpressure: write what waits first), or after a close.
    std::expected<void, std::string> send(std::string_view data, bool binary = false);
    std::expected<void, std::string> ping(std::string_view data = {});
    std::expected<void, std::string> close(std::uint16_t code = 1000, std::string_view reason = {});

    // The bytes to write now, taken.
    [[nodiscard]] std::string outgoing();
    // Bytes waiting to be written: queued messages and outgoing bytes not yet taken.
    [[nodiscard]] std::size_t queued() const;
    // The peer's close, once it came.
    [[nodiscard]] std::optional<Closing> closed() const;
    // Closes sent and received (or the framing failed): the connection can be shut.
    [[nodiscard]] bool finished() const;
private:
    std::unique_ptr<SocketState> state_;
};

// A WebSocket over a stream (a connection of mcpplibs.os, plain or under TLS): the handshake, then
// messages; pings answered and closes completed as frames arrive. One thread may send while
// another receives.
class Socket {
public:
    // A client's: the upgrade asked for `target` on `host` and its answer within `patience`.
    [[nodiscard]] static std::expected<Socket, std::string>
    connect(std::unique_ptr<Stream> stream, std::string_view target, std::string_view host,
            std::chrono::milliseconds patience, SocketLimits limits = {},
            const Headers& headers = {});
    [[nodiscard]] static std::expected<Socket, std::string>
    connect(mcpplibs::os::ipc::connection connection, std::string_view target,
            std::string_view host, std::chrono::milliseconds patience, SocketLimits limits = {},
            const Headers& headers = {});
    // A server's: `request` (an upgrade a RequestReader read) answered with 101; `rest` is what
    // followed it (the reader's `rest()`). On a refusal the connection is answered 400 or 426.
    [[nodiscard]] static std::expected<Socket, std::string>
    accept(std::unique_ptr<Stream> stream, const Request& request, std::string rest,
           SocketLimits limits = {}, const Headers& headers = {});
    [[nodiscard]] static std::expected<Socket, std::string>
    accept(mcpplibs::os::ipc::connection connection, const Request& request, std::string rest,
           SocketLimits limits = {}, const Headers& headers = {});

    Socket(Socket&&) noexcept;
    Socket& operator=(Socket&&) noexcept;
    ~Socket();

    // The next message within `patience`; nothing when none came in time or the WebSocket closed
    // (`closed()` then); an error when the connection failed, the peer broke the protocol, went
    // silent or stopped reading (SocketLimits). A patience of 0 reads what has already arrived
    // without waiting.
    [[nodiscard]] std::expected<std::optional<Message>, std::string>
    receive(std::chrono::milliseconds patience);
    // Queued for the socket's writer, which writes in order; refused when it would put more than
    // SocketLimits::queued bytes in waiting (backpressure: the peer reads slower than this sends),
    // or once the connection failed.
    std::expected<void, std::string> send(std::string_view data, bool binary = false);
    std::expected<void, std::string> ping(std::string_view data = {});
    // Bytes not yet written: what is queued and what is being written.
    [[nodiscard]] std::size_t queued() const;
    // The close sent; the peer's answer is read by `receive`.
    std::expected<void, std::string> close(std::uint16_t code = 1000, std::string_view reason = {});
    [[nodiscard]] std::optional<Closing> closed() const;
    // Both directions ended at once (a thread in `receive` wakes with the end).
    void shutdown();
private:
    struct Shared;
    explicit Socket(std::unique_ptr<Shared> shared);
    std::unique_ptr<Shared> shared_;
};

// A WebSocket's address after its scheme, `HOST:PORT/PATH`: the endpoint (numbers: names are not looked up here), the
// host as written and the path ("/" where none is).
struct SocketAddress {
    mcpplibs::os::net::endpoint at;
    std::string                 host, target;
};
[[nodiscard]] std::expected<SocketAddress, std::string> socket_address(std::string_view rest);

// A client's WebSocket opened by address and not waited for: what is sent before it is open goes
// out then, and `receive` gives nothing until something comes. On a system it is a Socket over TCP
// (`ws://HOST:PORT/PATH`), connected on a thread of its own; in a page it is the page's WebSocket,
// `wss://` too, whose certificate the browser checks. A connection made another way (under TLS:
// mlibs.http.tls) is a Link as well.
class Link {
public:
    [[nodiscard]] static std::expected<Link, std::string> open(std::string_view address,
                                                               SocketLimits limits = {});
    explicit Link(Socket socket);
    // One whose socket `make` makes, on a thread of its own (under TLS: mlibs.http.tls's `open`).
    [[nodiscard]] static std::expected<Link, std::string>
    opening(std::function<std::expected<Socket, std::string>()> make);
    Link(Link&&) noexcept;
    Link& operator=(Link&&) noexcept;
    ~Link();

    // Open: messages go. Not open and not `closed`: being connected.
    [[nodiscard]] bool opened() const;
    // The next message within `patience` (in a page, which cannot wait, what has already arrived);
    // nothing when none came or it closed; an error when the connection failed or could not be
    // made, for good.
    [[nodiscard]] std::expected<std::optional<Message>, std::string>
    receive(std::chrono::milliseconds patience);
    std::expected<void, std::string> send(std::string_view data, bool binary = false);
    [[nodiscard]] std::size_t queued() const;
    std::expected<void, std::string> close(std::uint16_t code = 1000, std::string_view reason = {});
    [[nodiscard]] std::optional<Closing> closed() const;
    void shutdown();
private:
    struct State;
    explicit Link(std::shared_ptr<State> state);
    std::shared_ptr<State> state_;
};

// --- a server ---

struct Reply {
    int status = 200;
    std::string body;
    std::string type = "application/json";  // empty: no Content-Type
    Headers headers;
};

struct ServerOptions {
    // Where it listens: the loopback by default; the unspecified address (any_v4, any_v6) for
    // every address the machine has, so that other machines reach it. Port 0: the system's choice.
    mcpplibs::os::net::endpoint at{mcpplibs::os::net::address::loopback_v4(), 0};
    Limits limits;        // each request's (over them: 413, or 400 for one that is not HTTP)
    SocketLimits socket;  // each WebSocket's
    std::size_t connections = 256;          // at once; one more is answered 503 and closed
    std::chrono::milliseconds idle{30000};  // no whole request in this long: the connection closed
    // Each accepted connection made a stream: none, plain; under TLS, mlibs.http.tls's `server`.
    // An error closes the connection (a failed handshake).
    std::function<std::expected<std::unique_ptr<Stream>, std::string>(
        mcpplibs::os::ipc::connection)>
        secure;
};

// HTTP/1.1 and WebSocket served from a thread per connection: each request answered by `handler`
// (kept alive when the client asks), an upgrade to WebSocket handed to `upgrade` with its socket
// (on the connection's thread; the socket ends when it returns; none: 404).
class Server {
public:
    using Handler = std::function<Reply(const Request&)>;
    using Upgrade = std::function<void(Socket&, const Request&)>;

    [[nodiscard]] static std::expected<std::unique_ptr<Server>, std::string>
    start(ServerOptions options, Handler handler, Upgrade upgrade = {});
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // Where it listens (the port the system chose).
    [[nodiscard]] mcpplibs::os::net::endpoint local() const;
    // Connections being served now.
    [[nodiscard]] std::size_t open() const;
    // No more connections; those open shut and their threads joined.
    void close();

    struct State;
    explicit Server(std::unique_ptr<State> state);
private:
    std::unique_ptr<State> state_;
};

}  // namespace mlibs::http
