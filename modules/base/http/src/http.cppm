// mlibs.http — HTTP/1.1 for a program's own servers and clients. A reader takes what has arrived
// on a connection, in pieces of any size, and gives back whole messages: llhttp parses them
// (strict: no lenient flag is set), bodies come by Content-Length, in chunks or, for a response,
// to the connection's end; several messages may follow one another on one connection; a message
// that upgrades the connection ends the reading and leaves what follows it to the new protocol.
// Every limit holds before a byte is kept. Writers frame a request or a response; `receive`
// reads one whole message from a connection of mcpplibs.os.
//
//     mlibs::http::RequestReader reader;
//     auto request = mlibs::http::receive(connection, reader, std::chrono::seconds(10));
//     if (request && *request) connection.write(mlibs::http::response(200, (*request)->body));
export module mlibs.http;

import std;
import mcpplibs.os;

namespace mlibs::http {
struct Parser;  // llhttp's state and what it has read (the implementation's)
}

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

// One whole message from `connection` into `reader`, within `patience` in all: one the reader
// already holds first. Nothing when none is whole by then (the reader keeps what arrived; after
// the connection's end `reader.ended()`); an error for a malformed message, one over the limits,
// one cut short, or a connection that failed.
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

}  // namespace mlibs::http
