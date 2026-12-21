// Messages read with llhttp: its callbacks put the line, the headers and the body together, each
// limit checked as the bytes come; whole messages wait in a queue until taken.
module mlibs.http;

import std;
import mcpplibs.os;
import mcpplibs.mwrap.llhttp;

namespace mlibs::http {

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    for (char& letter : out)
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return out;
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
        text.remove_suffix(1);
    return text;
}

// A header's framing on the wire (": " and the line's end), counted against the head's limit with
// its name and value: what is kept stays within the limit however the head is cut into headers.
constexpr std::size_t header_framing = 4;

}  // namespace

std::string_view header(const Headers& headers, std::string_view name) {
    for (const auto& [key, value] : headers)
        if (key == name)
            return value;
    return {};
}

std::string_view Request::header(std::string_view name) const {
    return http::header(headers, name);
}

std::string_view Response::header(std::string_view name) const {
    return http::header(headers, name);
}

struct Parser {
    llhttp_t parser{};
    llhttp_settings_t settings{};
    Limits limits;
    bool reads_responses = false;

    Request request;  // the message being read
    Response response;
    std::string target, field, value;
    std::size_t head_bytes = 0;
    std::deque<Request> requests;  // whole, not yet taken
    std::deque<Response> responses;

    bool begun = false, ended = false, failed = false, large = false, skip_body = false;
    std::string error, rest;

    Parser(Limits given, bool responses_read) : limits(given), reads_responses(responses_read) {
        llhttp_settings_init(&settings);
        settings.on_message_begin = [](llhttp_t* state) { return of(state).begin(); };
        settings.on_url = [](llhttp_t* state, const char* at, std::size_t length) {
            return of(state).keep(of(state).target, at, length);
        };
        settings.on_status = [](llhttp_t* state, const char* at, std::size_t length) {
            return of(state).keep(of(state).response.reason, at, length);
        };
        settings.on_header_field = [](llhttp_t* state, const char* at, std::size_t length) {
            return of(state).keep(of(state).field, at, length);
        };
        settings.on_header_value = [](llhttp_t* state, const char* at, std::size_t length) {
            return of(state).keep(of(state).value, at, length);
        };
        settings.on_header_value_complete = [](llhttp_t* state) { return of(state).header(); };
        settings.on_headers_complete = [](llhttp_t* state) { return of(state).head(); };
        settings.on_body = [](llhttp_t* state, const char* at, std::size_t length) {
            return of(state).body(at, length);
        };
        settings.on_message_complete = [](llhttp_t* state) { return of(state).complete(); };
        llhttp_init(&parser, responses_read ? HTTP_RESPONSE : HTTP_REQUEST, &settings);
        parser.data = this;
    }
    Parser(const Parser&) = delete;
    Parser& operator=(const Parser&) = delete;

    static Parser& of(llhttp_t* state) {
        return *static_cast<Parser*>(state->data);
    }

    int refuse(std::string why, bool too_large = false) {
        error = std::move(why);
        large = too_large;
        return -1;  // HPE_USER: the parse stops here
    }

    int begin() {
        begun = true;
        head_bytes = 0;
        request = {};
        response = {};
        target.clear();
        return 0;
    }

    int keep(std::string& into, const char* at, std::size_t length) {
        head_bytes += length;
        if (head_bytes > limits.head)
            return refuse(std::format("the head is larger than {} bytes", limits.head), true);
        into.append(at, length);
        return 0;
    }

    int header() {
        head_bytes += header_framing;
        if (head_bytes > limits.head)
            return refuse(std::format("the head is larger than {} bytes", limits.head), true);
        auto& headers = reads_responses ? response.headers : request.headers;
        headers.emplace_back(lower(trimmed(field)), std::string(trimmed(value)));
        field.clear();
        value.clear();
        return 0;
    }

    int head() {
        if ((parser.flags & F_CONTENT_LENGTH) != 0 && parser.content_length > limits.body)
            return refuse(std::format("a body of {} bytes (at most {})", parser.content_length,
                                      limits.body),
                          true);
        if (reads_responses) {
            response.status = static_cast<int>(llhttp_get_status_code(&parser));
            if (skip_body) {
                skip_body = false;
                return 1;  // a HEAD request's answer: no body follows
            }
            return 0;
        }
        request.method =
            llhttp_method_name(static_cast<llhttp_method_t>(llhttp_get_method(&parser)));
        const std::size_t question = target.find('?');
        request.path = target.substr(0, question);
        if (question != std::string::npos)
            request.query = target.substr(question + 1);
        return 0;
    }

    int body(const char* at, std::size_t length) {
        std::string& into = reads_responses ? response.body : request.body;
        if (into.size() + length > limits.body)
            return refuse(std::format("a body over {} bytes", limits.body), true);
        into.append(at, length);
        return 0;
    }

    int complete() {
        const bool keep_alive = llhttp_should_keep_alive(&parser) != 0;
        const bool upgrade = llhttp_get_upgrade(&parser) != 0;
        if (reads_responses) {
            response.keep_alive = keep_alive;
            response.upgrade = upgrade;
            responses.push_back(std::move(response));
        } else {
            request.keep_alive = keep_alive;
            request.upgrade = upgrade;
            requests.push_back(std::move(request));
        }
        begun = false;
        return 0;
    }

    std::string failure(llhttp_errno_t code) {
        if (!error.empty())
            return error;
        const char* why = llhttp_get_error_reason(&parser);
        return std::format("not HTTP/1.x: {} ({})", why ? why : "", llhttp_errno_name(code));
    }

    std::expected<void, std::string> feed(std::string_view arrived) {
        if (failed)
            return std::unexpected(error);
        if (ended) {
            rest.append(arrived);  // past an upgrade: the new protocol's
            return {};
        }
        const llhttp_errno_t code = llhttp_execute(&parser, arrived.data(), arrived.size());
        if (code == HPE_OK)
            return {};
        if (code == HPE_PAUSED_UPGRADE) {
            ended = true;
            const char* at = llhttp_get_error_pos(&parser);
            const std::size_t used =
                at ? static_cast<std::size_t>(at - arrived.data()) : arrived.size();
            rest.append(arrived.substr(std::min(used, arrived.size())));
            return {};
        }
        failed = true;
        error = failure(code);
        return std::unexpected(error);
    }

    std::expected<void, std::string> end() {
        if (failed)
            return std::unexpected(error);
        if (ended)
            return {};
        ended = true;
        if (const llhttp_errno_t code = llhttp_finish(&parser); code != HPE_OK) {
            failed = true;
            error = begun ? std::string("the connection ended inside a message") : failure(code);
            return std::unexpected(error);
        }
        return {};
    }

    std::string take_rest() {
        return std::exchange(rest, {});
    }
};

RequestReader::RequestReader(Limits limits) : parser_(std::make_unique<Parser>(limits, false)) {}
RequestReader::RequestReader(RequestReader&&) noexcept = default;
RequestReader& RequestReader::operator=(RequestReader&&) noexcept = default;
RequestReader::~RequestReader() = default;

std::expected<void, std::string> RequestReader::feed(std::string_view arrived) {
    return parser_->feed(arrived);
}
std::expected<void, std::string> RequestReader::end() {
    return parser_->end();
}
std::optional<Request> RequestReader::next() {
    if (parser_->requests.empty())
        return std::nullopt;
    Request out = std::move(parser_->requests.front());
    parser_->requests.pop_front();
    return out;
}
bool RequestReader::inside() const noexcept {
    return parser_->begun;
}
bool RequestReader::ended() const noexcept {
    return parser_->ended;
}
std::string RequestReader::rest() {
    return parser_->take_rest();
}
bool RequestReader::too_large() const noexcept {
    return parser_->large;
}

ResponseReader::ResponseReader(Limits limits) : parser_(std::make_unique<Parser>(limits, true)) {}
ResponseReader::ResponseReader(ResponseReader&&) noexcept = default;
ResponseReader& ResponseReader::operator=(ResponseReader&&) noexcept = default;
ResponseReader::~ResponseReader() = default;

std::expected<void, std::string> ResponseReader::feed(std::string_view arrived) {
    return parser_->feed(arrived);
}
std::expected<void, std::string> ResponseReader::end() {
    return parser_->end();
}
std::optional<Response> ResponseReader::next() {
    if (parser_->responses.empty())
        return std::nullopt;
    Response out = std::move(parser_->responses.front());
    parser_->responses.pop_front();
    return out;
}
bool ResponseReader::inside() const noexcept {
    return parser_->begun;
}
bool ResponseReader::ended() const noexcept {
    return parser_->ended;
}
std::string ResponseReader::rest() {
    return parser_->take_rest();
}
void ResponseReader::expect_head() {
    parser_->skip_body = true;
}

namespace {

// One whole message into `reader` from what `read` gives (a chunk within a timeout: nothing when
// none came, empty at the end, or why the connection failed).
template <class Reader, class Read>
auto received(Reader& reader, std::chrono::milliseconds patience, Read read)
    -> std::expected<decltype(reader.next()), std::string> {
    using Clock = std::chrono::steady_clock;
    if (auto message = reader.next())
        return message;
    const auto deadline = Clock::now() + patience;
    while (!reader.ended()) {
        const auto left =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        if (left.count() <= 0)
            break;
        std::expected<std::optional<std::string>, std::string> chunk = read(left);
        if (!chunk)
            return std::unexpected(chunk.error());
        if (!*chunk)
            continue;  // nothing within the time left
        if ((*chunk)->empty()) {
            if (const auto ending = reader.end(); !ending)
                return std::unexpected(ending.error());
        } else if (const auto fed = reader.feed(**chunk); !fed) {
            return std::unexpected(fed.error());
        }
        if (auto message = reader.next())
            return message;
    }
    return decltype(reader.next()){};
}

auto from_stream(Stream& stream) {
    return [&stream](std::chrono::milliseconds left) { return stream.read_for(left); };
}

auto from_connection(mcpplibs::os::ipc::connection& connection) {
    return [&connection](std::chrono::milliseconds left)
               -> std::expected<std::optional<std::string>, std::string> {
        auto chunk = connection.read_for(left);
        if (!chunk)
            return std::unexpected(std::format("the connection: {}", chunk.error().message()));
        return std::move(*chunk);
    };
}

}  // namespace

std::expected<std::optional<Request>, std::string> receive(Stream& stream, RequestReader& reader,
                                                           std::chrono::milliseconds patience) {
    return received(reader, patience, from_stream(stream));
}

std::expected<std::optional<Response>, std::string> receive(Stream& stream, ResponseReader& reader,
                                                            std::chrono::milliseconds patience) {
    return received(reader, patience, from_stream(stream));
}

std::expected<std::optional<Request>, std::string>
receive(mcpplibs::os::ipc::connection& connection, RequestReader& reader,
        std::chrono::milliseconds patience) {
    return received(reader, patience, from_connection(connection));
}

std::expected<std::optional<Response>, std::string>
receive(mcpplibs::os::ipc::connection& connection, ResponseReader& reader,
        std::chrono::milliseconds patience) {
    return received(reader, patience, from_connection(connection));
}

}  // namespace mlibs::http
