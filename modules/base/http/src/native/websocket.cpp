// WebSocket (RFC 6455): the handshake's keys and answers, the framing by wslay's event API with
// the bytes in and out held here (wslay reads from what arrived and writes into what is to go
// out, so no call blocks), and a socket over a connection of mcpplibs.os.
module mlibs.http;

import std;
import mcpplibs.os;
import mcpplibs.mwrap.wslay;
import mlibs.base64;
import mlibs.hash;

namespace mlibs::http {

namespace {

constexpr std::string_view guid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";  // RFC 6455 §1.3

std::string lower(std::string_view text) {
    std::string out(text);
    for (char& letter : out)
        letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return out;
}

// Whether a comma-separated header names `token` (case aside): Connection: keep-alive, Upgrade.
bool lists(std::string_view header, std::string_view token) {
    const std::string wanted = lower(token);
    for (std::size_t at = 0; at <= header.size();) {
        const std::size_t end = std::min(header.find(',', at), header.size());
        std::string_view item = header.substr(at, end - at);
        while (!item.empty() && (item.front() == ' ' || item.front() == '\t'))
            item.remove_prefix(1);
        while (!item.empty() && (item.back() == ' ' || item.back() == '\t'))
            item.remove_suffix(1);
        if (lower(item) == wanted)
            return true;
        at = end + 1;
    }
    return false;
}

void random_bytes(std::span<std::uint8_t> into) {
    thread_local std::mt19937_64 generator{[] {
        std::random_device device;
        return (static_cast<std::uint64_t>(device()) << 32) ^ device();
    }()};
    for (auto& byte : into)
        byte = static_cast<std::uint8_t>(generator());
}

// wslay's callbacks return its signed size (ssize_t where the platform has it).
using Signed = std::invoke_result_t<wslay_event_recv_callback, wslay_event_context_ptr,
                                    std::uint8_t*, std::size_t, int, void*>;

}  // namespace

std::string websocket_key() {
    std::array<std::uint8_t, 16> bytes{};
    random_bytes(bytes);
    return mlibs::base64::encode(bytes);
}

std::string websocket_accept(std::string_view key) {
    const auto digest = mlibs::hash::sha1(std::string(key) + std::string(guid));
    return mlibs::base64::encode(digest);
}

std::string websocket_request(std::string_view target, std::string_view host, std::string_view key,
                              const Headers& headers) {
    Headers all{{"Upgrade", "websocket"},
                {"Connection", "Upgrade"},
                {"Sec-WebSocket-Key", std::string(key)},
                {"Sec-WebSocket-Version", "13"}};
    all.insert(all.end(), headers.begin(), headers.end());
    return request("GET", target, host, all);
}

std::expected<std::string, std::string> websocket_response(const Request& asked,
                                                           const Headers& headers) {
    if (asked.method != "GET")
        return std::unexpected(std::format("a WebSocket is asked with GET, not {}", asked.method));
    if (!lists(asked.header("upgrade"), "websocket") ||
        !lists(asked.header("connection"), "upgrade"))
        return std::unexpected("not a WebSocket upgrade (Upgrade: websocket, Connection: Upgrade)");
    if (asked.header("sec-websocket-version") != "13")
        return std::unexpected(std::format("WebSocket version {} (this server speaks 13)",
                                           asked.header("sec-websocket-version")));
    const std::string_view key = asked.header("sec-websocket-key");
    const auto decoded_key = mlibs::base64::decode(key);
    if (!decoded_key || decoded_key->size() != 16)
        return std::unexpected("Sec-WebSocket-Key is not 16 bytes in base64");
    std::string out = std::format("HTTP/1.1 101 {}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                  "Sec-WebSocket-Accept: {}\r\n",
                                  reason(101), websocket_accept(key));
    for (const auto& [name, value] : headers)
        out += std::format("{}: {}\r\n", name, value);
    out += "\r\n";
    return out;
}

std::expected<void, std::string> websocket_accepted(const Response& answer, std::string_view key) {
    if (answer.status != 101)
        return std::unexpected(
            std::format("the server answered {} {}, not 101", answer.status, answer.reason));
    if (!lists(answer.header("upgrade"), "websocket") ||
        !lists(answer.header("connection"), "upgrade"))
        return std::unexpected("the server's 101 does not switch to websocket");
    if (answer.header("sec-websocket-accept") != websocket_accept(key))
        return std::unexpected("the server's Sec-WebSocket-Accept does not answer the key");
    return {};
}

// --- the framing ---

struct SocketState {
    wslay_event_context_ptr context = nullptr;
    wslay_event_callbacks callbacks{};
    SocketLimits limits;
    std::string in, out;  // what arrived and is not read yet; what is to be written
    std::size_t read_at = 0;
    std::deque<Message> messages;
    std::optional<Closing> peer;
    bool failed = false;
    bool one_byte_close = false;  // wslay reads it as a close without a code
    std::string error;

    bool client = false;

    SocketState(Role role, SocketLimits given) : limits(given), client(role == Role::client) {
        callbacks.recv_callback = [](wslay_event_context_ptr context, std::uint8_t* buffer,
                                     std::size_t length, int, void* user) -> Signed {
            auto& state = *static_cast<SocketState*>(user);
            const std::size_t left = state.in.size() - state.read_at;
            if (left == 0) {
                wslay_event_set_error(context, WSLAY_ERR_WOULDBLOCK);
                return -1;
            }
            const std::size_t count = std::min(left, length);
            std::memcpy(buffer, state.in.data() + state.read_at, count);
            state.read_at += count;
            return static_cast<Signed>(count);
        };
        callbacks.send_callback = [](wslay_event_context_ptr, const std::uint8_t* data,
                                     std::size_t length, int, void* user) -> Signed {
            static_cast<SocketState*>(user)->out.append(reinterpret_cast<const char*>(data),
                                                        length);
            return static_cast<Signed>(length);
        };
        callbacks.genmask_callback = [](wslay_event_context_ptr, std::uint8_t* buffer,
                                        std::size_t length, void*) -> int {
            random_bytes(std::span(buffer, length));
            return 0;
        };
        callbacks.on_msg_recv_callback = [](wslay_event_context_ptr,
                                            const wslay_event_on_msg_recv_arg* arg, void* user) {
            auto& state = *static_cast<SocketState*>(user);
            const std::string_view bytes(reinterpret_cast<const char*>(arg->msg), arg->msg_length);
            if (arg->opcode == WSLAY_TEXT_FRAME || arg->opcode == WSLAY_BINARY_FRAME)
                state.messages.push_back({arg->opcode == WSLAY_BINARY_FRAME, std::string(bytes)});
            else if (arg->opcode == WSLAY_CONNECTION_CLOSE && bytes.size() == 1)
                state.one_byte_close = true;  // a body must start with a code (RFC 6455 §5.5.1)
            else if (arg->opcode == WSLAY_CONNECTION_CLOSE)
                state.peer =
                    Closing{arg->status_code == 0 ? std::uint16_t{1005} : arg->status_code,
                            std::string(bytes.size() > 2 ? bytes.substr(2) : std::string_view{})};
        };
        const int made = role == Role::client
                             ? wslay_event_context_client_init(&context, &callbacks, this)
                             : wslay_event_context_server_init(&context, &callbacks, this);
        if (made != 0) {
            failed = true;
            error = "no memory for the WebSocket's state";
            context = nullptr;
            return;
        }
        wslay_event_config_set_max_recv_msg_length(context, limits.message);
    }
    SocketState(const SocketState&) = delete;
    SocketState& operator=(const SocketState&) = delete;
    ~SocketState() {
        if (context)
            wslay_event_context_free(context);
    }

    std::expected<void, std::string> flush() {
        if (failed)
            return std::unexpected(error);
        if (wslay_event_want_write(context) && wslay_event_send(context) != 0) {
            failed = true;
            error = "the WebSocket's frames could not be written";
            return std::unexpected(error);
        }
        return {};
    }

    // A close with 1002 (the protocol broken) written by hand: wslay fails a frame it cannot read
    // (a control frame over 125 bytes or in pieces, a length not in its shortest form) with a
    // close that carries no code, where RFC 6455 §7.1.7 asks for one.
    void protocol_error() {
        constexpr std::array<std::uint8_t, 2> code{0x03, 0xea};
        out += static_cast<char>(0x88);
        if (!client) {
            out += static_cast<char>(code.size());
            out.append(reinterpret_cast<const char*>(code.data()), code.size());
            return;
        }
        std::array<std::uint8_t, 4> mask{};
        random_bytes(mask);
        out += static_cast<char>(0x80 | code.size());
        out.append(reinterpret_cast<const char*>(mask.data()), mask.size());
        for (std::size_t index = 0; index < code.size(); ++index)
            out += static_cast<char>(code[index] ^ mask[index]);
    }

    std::expected<void, std::string> feed(std::string_view arrived) {
        if (failed)
            return std::unexpected(error);
        in.append(arrived);
        if (wslay_event_get_read_enabled(context) && wslay_event_recv(context) != 0) {
            failed = true;
            error = "the peer broke the WebSocket protocol (a frame that cannot be read)";
            protocol_error();
        }
        // wslay answers a close of one byte with a close of none; the protocol asks for 1002.
        // Its answer is never sent: the framing writes the 1002 and stops.
        if (one_byte_close && !failed) {
            failed = true;
            error = "the peer broke the WebSocket protocol (a close of one byte)";
            protocol_error();
        }
        in.erase(0, read_at);
        read_at = 0;
        if (failed)
            return std::unexpected(error);
        return flush();  // pongs and the answer to a close
    }

    std::expected<void, std::string> queue(std::uint8_t opcode, std::string_view data) {
        if (failed)
            return std::unexpected(error);
        if (waiting() + data.size() > limits.queued)
            return std::unexpected(
                std::format("{} bytes wait to be written already (at most {}): write them first",
                            waiting(), limits.queued));
        const wslay_event_msg message{opcode, reinterpret_cast<const std::uint8_t*>(data.data()),
                                      data.size()};
        if (const int queued = wslay_event_queue_msg(context, &message); queued != 0)
            return std::unexpected(queued == WSLAY_ERR_NO_MORE_MSG
                                       ? "the WebSocket is closing: nothing more is sent"
                                       : "the message is not one the WebSocket can send");
        return flush();
    }

    std::size_t waiting() const {
        return out.size() + (context ? wslay_event_get_queued_msg_length(context) : 0);
    }
};

Framing::Framing(Role role, SocketLimits limits)
    : state_(std::make_unique<SocketState>(role, limits)) {}
Framing::Framing(Framing&&) noexcept = default;
Framing& Framing::operator=(Framing&&) noexcept = default;
Framing::~Framing() = default;

std::expected<void, std::string> Framing::feed(std::string_view arrived) {
    return state_->feed(arrived);
}

std::optional<Message> Framing::next() {
    if (state_->messages.empty())
        return std::nullopt;
    Message out = std::move(state_->messages.front());
    state_->messages.pop_front();
    return out;
}

std::expected<void, std::string> Framing::send(std::string_view data, bool binary) {
    return state_->queue(binary ? WSLAY_BINARY_FRAME : WSLAY_TEXT_FRAME, data);
}

std::expected<void, std::string> Framing::ping(std::string_view data) {
    if (data.size() > 125)
        return std::unexpected("a ping carries at most 125 bytes");
    return state_->queue(WSLAY_PING, data);
}

std::expected<void, std::string> Framing::close(std::uint16_t code, std::string_view reason) {
    if (state_->failed)
        return std::unexpected(state_->error);
    if (reason.size() > 123)
        return std::unexpected("a close's reason is at most 123 bytes");
    if (wslay_event_get_close_sent(state_->context))
        return {};
    if (wslay_event_queue_close(state_->context, code,
                                reinterpret_cast<const std::uint8_t*>(reason.data()),
                                reason.size()) != 0)
        return std::unexpected(std::format("{} is not a code a close may carry", code));
    return state_->flush();
}

std::string Framing::outgoing() {
    return std::exchange(state_->out, {});
}

std::size_t Framing::queued() const {
    return state_->waiting();
}

std::optional<Closing> Framing::closed() const {
    return state_->peer;
}

bool Framing::finished() const {
    if (state_->failed || !state_->context)
        return true;
    return (wslay_event_get_close_sent(state_->context) &&
            wslay_event_get_close_received(state_->context)) ||
           (!wslay_event_want_read(state_->context) && !wslay_event_want_write(state_->context));
}

}  // namespace mlibs::http

// --- over a connection ---

namespace mlibs::http {

using Clock = std::chrono::steady_clock;

// The socket's state, shared by the thread that receives, those that send, and its writer: the
// framing under `lock`; the writer takes what the framing has to write and writes it with the lock
// released, so a peer that reads slowly holds back only the writer, and sends are refused once
// SocketLimits::queued bytes wait.
struct Socket::Shared {
    std::unique_ptr<Stream> stream;
    Framing framing;
    SocketLimits limits;
    mutable std::mutex lock;
    std::condition_variable wake;  // the writer's: bytes to write, or the end
    std::size_t in_flight = 0;     // bytes the writer is writing now
    Clock::time_point writing_since{};
    Clock::time_point heard = Clock::now();
    Clock::time_point pinged{};
    std::string failure;  // why the connection is given up (the writer's or the watch's)
    bool stopping = false, written_all = false;
    std::jthread writer;

    Shared(std::unique_ptr<Stream> given, Role role, SocketLimits given_limits)
        : stream(std::move(given)), framing(role, given_limits), limits(given_limits) {
        writer = std::jthread([this] { write_all(); });
    }
    Shared(const Shared&) = delete;
    Shared& operator=(const Shared&) = delete;

    ~Shared() {
        {
            std::unique_lock hold(lock);
            stopping = true;
            wake.notify_all();
            // What waits (a close) gets a moment to go; a writer held by a peer that reads
            // nothing is released by ending the connection.
            if (!wake.wait_for(hold, std::chrono::seconds(2), [&] { return written_all; })) {
                hold.unlock();
                stream->shutdown();
            }
        }
        if (writer.joinable())
            writer.join();
    }

    void write_all() {
        std::unique_lock hold(lock);
        for (;;) {
            wake.wait(hold, [&] { return stopping || !failure.empty() || framing.queued() > 0; });
            if (!failure.empty())
                break;
            std::string bytes = framing.outgoing();
            if (bytes.empty()) {
                if (stopping)
                    break;
                continue;
            }
            in_flight = bytes.size();
            writing_since = Clock::now();
            hold.unlock();
            auto written = stream->write(bytes);
            hold.lock();
            in_flight = 0;
            if (!written) {
                failure = written.error();
                break;
            }
            wake.notify_all();  // a close waiting to be written out
        }
        written_all = true;
        wake.notify_all();
    }

    // Under `lock`: bytes not yet written.
    std::size_t waiting() const {
        return framing.queued() + in_flight;
    }

    // Under `lock`: the watch on the peer (SocketLimits), at `now`. An error gives the peer up.
    std::expected<void, std::string> watch(Clock::time_point now) {
        if (!failure.empty())
            return std::unexpected(failure);
        if (limits.stall.count() > 0 && in_flight > 0 && now - writing_since > limits.stall)
            failure =
                std::format("the peer read nothing for {} ms: given up", limits.stall.count());
        else if (limits.silence.count() > 0 && now - heard > limits.silence)
            failure = std::format("nothing heard from the peer in {} ms: given up",
                                  limits.silence.count());
        if (!failure.empty())
            return std::unexpected(failure);
        if (limits.heartbeat.count() > 0 && now - heard > limits.heartbeat &&
            now - pinged > limits.heartbeat) {
            pinged = now;
            if (framing.ping().has_value())
                wake.notify_all();
        }
        return {};
    }

    // The wait for the next read: what is left of the patience, cut to the watch's step.
    std::chrono::milliseconds step(std::chrono::milliseconds left) const {
        std::chrono::milliseconds out = left;
        for (const auto limit : {limits.heartbeat, limits.silence, limits.stall})
            if (limit.count() > 0)
                out = std::min(out, std::max(std::chrono::milliseconds(10), limit / 4));
        return out;
    }

    void give_up() {
        stream->shutdown();
    }

    // A message queued for the writer, unless `size` more bytes would wait past the limit.
    template <class Queue>
    std::expected<void, std::string> queue(std::size_t size, Queue enqueue) {
        const std::scoped_lock hold(lock);
        if (!failure.empty())
            return std::unexpected(failure);
        if (waiting() + size > limits.queued)
            return std::unexpected(std::format("{} bytes wait to be written (at most {}): the peer "
                                               "reads slower than this sends",
                                               waiting(), limits.queued));
        if (auto queued = enqueue(framing); !queued)
            return queued;
        wake.notify_all();
        return {};
    }
};

Socket::Socket(std::unique_ptr<Shared> shared) : shared_(std::move(shared)) {}
Socket::Socket(Socket&&) noexcept = default;
Socket& Socket::operator=(Socket&&) noexcept = default;
Socket::~Socket() = default;

std::expected<Socket, std::string> Socket::connect(std::unique_ptr<Stream> stream,
                                                   std::string_view target, std::string_view host,
                                                   std::chrono::milliseconds patience,
                                                   SocketLimits limits, const Headers& headers) {
    const std::string key = websocket_key();
    if (auto sent = stream->write(websocket_request(target, host, key, headers)); !sent)
        return std::unexpected(sent.error());
    ResponseReader reader;
    auto answer = mlibs::http::receive(*stream, reader, patience);
    if (!answer)
        return std::unexpected(answer.error());
    if (!*answer)
        return std::unexpected(
            std::format("no answer to the WebSocket's upgrade in {} ms", patience.count()));
    if (auto accepted = websocket_accepted(**answer, key); !accepted)
        return std::unexpected(accepted.error());
    auto shared = std::make_unique<Shared>(std::move(stream), Role::client, limits);
    if (const std::string rest = reader.rest(); !rest.empty()) {
        const std::scoped_lock hold(shared->lock);
        if (auto fed = shared->framing.feed(rest); !fed)
            return std::unexpected(fed.error());
        shared->wake.notify_all();
    }
    return Socket(std::move(shared));
}

std::expected<Socket, std::string> Socket::connect(mcpplibs::os::ipc::connection connection,
                                                   std::string_view target, std::string_view host,
                                                   std::chrono::milliseconds patience,
                                                   SocketLimits limits, const Headers& headers) {
    return connect(plain(std::move(connection)), target, host, patience, limits, headers);
}

std::expected<Socket, std::string> Socket::accept(std::unique_ptr<Stream> stream,
                                                  const Request& asked, std::string rest,
                                                  SocketLimits limits, const Headers& headers) {
    auto answer = websocket_response(asked, headers);
    if (!answer) {
        const bool version = asked.header("sec-websocket-version") != "13" &&
                             !asked.header("sec-websocket-version").empty();
        static_cast<void>(stream->write(
            version ? response(426, answer.error(),
                               {.type = "text/plain", .headers = {{"Sec-WebSocket-Version", "13"}}})
                    : response(400, answer.error(), {.type = "text/plain"})));
        stream->shutdown_write();
        return std::unexpected(answer.error());
    }
    if (auto sent = stream->write(*answer); !sent)
        return std::unexpected(sent.error());
    auto shared = std::make_unique<Shared>(std::move(stream), Role::server, limits);
    if (!rest.empty()) {
        const std::scoped_lock hold(shared->lock);
        if (auto fed = shared->framing.feed(rest); !fed)
            return std::unexpected(fed.error());
        shared->wake.notify_all();
    }
    return Socket(std::move(shared));
}

std::expected<Socket, std::string> Socket::accept(mcpplibs::os::ipc::connection connection,
                                                  const Request& asked, std::string rest,
                                                  SocketLimits limits, const Headers& headers) {
    return accept(plain(std::move(connection)), asked, std::move(rest), limits, headers);
}

std::expected<std::optional<Message>, std::string>
Socket::receive(std::chrono::milliseconds patience) {
    auto& shared = *shared_;
    const auto deadline = Clock::now() + patience;
    bool read_once = false;  // what has arrived is read even at no patience left
    for (;;) {
        {
            const std::scoped_lock hold(shared.lock);
            if (auto message = shared.framing.next())
                return message;
            if (shared.framing.finished())
                break;
            if (auto watched = shared.watch(Clock::now()); !watched) {
                shared.give_up();
                return std::unexpected(watched.error());
            }
        }
        const auto left = std::max(std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()),
                                   std::chrono::milliseconds(0));
        if (left.count() <= 0 && read_once)
            return std::optional<Message>{};
        read_once = true;
        auto chunk = shared.stream->read_for(shared.step(left));
        if (!chunk) {
            const std::scoped_lock hold(shared.lock);
            return std::unexpected(!shared.failure.empty() ? shared.failure : chunk.error());
        }
        if (!*chunk)
            continue;
        if ((*chunk)->empty()) {  // the connection's end
            const std::scoped_lock hold(shared.lock);
            if (!shared.failure.empty())
                return std::unexpected(shared.failure);
            if (!shared.framing.closed())
                return std::unexpected("the connection ended with no close");
            break;
        }
        const std::scoped_lock hold(shared.lock);
        shared.heard = Clock::now();
        const auto fed = shared.framing.feed(**chunk);
        shared.wake.notify_all();  // pongs, a close; for a broken frame its close
        if (!fed)
            return std::unexpected(fed.error());
    }
    // Closed both ways: the close answered goes out, then the connection's end.
    {
        std::unique_lock hold(shared.lock);
        shared.wake.wait_for(hold, std::chrono::seconds(2),
                             [&] { return shared.waiting() == 0 || !shared.failure.empty(); });
    }
    shared.stream->shutdown_write();
    return std::optional<Message>{};
}

std::expected<void, std::string> Socket::send(std::string_view data, bool binary) {
    return shared_->queue(data.size(),
                          [&](Framing& framing) { return framing.send(data, binary); });
}

std::expected<void, std::string> Socket::ping(std::string_view data) {
    return shared_->queue(data.size(), [&](Framing& framing) { return framing.ping(data); });
}

std::expected<void, std::string> Socket::close(std::uint16_t code, std::string_view reason) {
    const std::scoped_lock hold(shared_->lock);
    if (auto queued = shared_->framing.close(code, reason); !queued)
        return queued;
    shared_->wake.notify_all();
    return {};
}

std::size_t Socket::queued() const {
    const std::scoped_lock hold(shared_->lock);
    return shared_->waiting();
}

std::optional<Closing> Socket::closed() const {
    const std::scoped_lock hold(shared_->lock);
    return shared_->framing.closed();
}

void Socket::shutdown() {
    shared_->stream->shutdown();
}

}  // namespace mlibs::http
