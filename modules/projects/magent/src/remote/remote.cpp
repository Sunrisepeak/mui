// meng.agent.remote (remote.cppm): the authority's server and a participant's session over a Noise channel.
module meng.agent.remote;

import std;
import meng.agent;
import meng.agent.control;
import mlibs.http;
import mlibs.crypto;
import mlibs.crypto.noise;
import mlibs.json;
import mlibs.log;
import mcpplibs.os;

namespace meng::agent::remote {

namespace noise = mlibs::crypto::noise;
using namespace std::chrono_literals;

namespace {

constexpr mlibs::log::Log remote_log{"agent.remote"};

std::span<const std::uint8_t> bytes_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }
std::string_view text_of(std::span<const std::uint8_t> bytes) { return {reinterpret_cast<const char*>(bytes.data()), bytes.size()}; }

// One handshake message received, binary, within `patience`.
std::expected<std::string, std::string> receive_binary(mlibs::http::Socket& socket, std::chrono::milliseconds patience) {
    auto got = socket.receive(patience);
    if (!got) return std::unexpected(got.error());
    if (!*got) {
        if (const auto closed = socket.closed()) return std::unexpected(closed->reason.empty() ? std::format("closed ({})", closed->code) : closed->reason);
        return std::unexpected(std::string("no answer in time"));
    }
    return std::move((*got)->data);
}

// A record that ends an answer: its `result`.
bool ends_answer(std::string_view record) { return record.starts_with(R"({"kind":"result")") || record.contains(R"("kind":"result")"); }

}  // namespace

// --- the authority ---

// One participant's connection: what it asked, waiting for the owner, and what the owner answered, waiting to be sealed
// and sent by the connection's thread (the channel's cipher states are that thread's alone).
struct Connection {
    Participant participant;
    std::mutex mutex;
    std::deque<std::string> asked, answered;
    bool closed = false;
    std::unique_ptr<SubjectSession> session;  // made and used on the owner's thread
};

struct Authority::State {
    std::vector<Subject*> subjects;
    AuthorityOptions options;
    std::unique_ptr<mlibs::http::Server> server;
    mutable std::mutex mutex;
    std::vector<std::shared_ptr<Connection>> connections;

    // On a connection's thread: the handshake as the responder, the peer admitted by its key, then its requests passed
    // to the owner and its answers sent back, until either side ends.
    void serve(mlibs::http::Socket& socket) {
        auto handshake = noise::Handshake::responder(options.key);
        if (!handshake) return (void)socket.close(1011, "the authority could not begin a handshake");
        while (handshake->next() == noise::Handshake::Next::read || handshake->next() == noise::Handshake::Next::write) {
            if (handshake->next() == noise::Handshake::Next::read) {
                auto message = receive_binary(socket, options.wait);
                if (!message || !handshake->read(bytes_of(*message))) return (void)socket.close(1008, "the handshake failed");
            } else {
                auto message = handshake->write();
                if (!message || !socket.send(text_of(*message), true)) return;
            }
        }
        const auto peer = handshake->remote_key();
        if (handshake->next() != noise::Handshake::Next::split || !peer) return (void)socket.close(1008, "the handshake failed");
        std::expected<Participant, std::string> admitted = std::unexpected(std::string("this authority admits no one"));
        if (options.admit) admitted = options.admit(*peer);
        if (!admitted) {
            remote_log.info("a peer was refused: {}", admitted.error());
            return (void)socket.close(1008, std::format("not admitted: {}", admitted.error()));
        }
        auto transport = handshake->split();
        if (!transport) return (void)socket.close(1011, "the channel could not be made");
        auto connection = std::make_shared<Connection>();
        connection->participant = std::move(*admitted);
        {
            std::scoped_lock lock(mutex);
            connections.push_back(connection);
        }
        remote_log.info("{} joined", openas::format(connection->participant.actor));
        while (true) {
            // What the owner answered, sealed and sent in order.
            {
                std::unique_lock lock(connection->mutex);
                while (!connection->answered.empty()) {
                    const std::string record = std::move(connection->answered.front());
                    connection->answered.pop_front();
                    lock.unlock();
                    auto sealed = transport->seal(bytes_of(record));
                    if (!sealed || !socket.send(text_of(*sealed), true)) {
                        lock.lock();
                        connection->closed = true;
                        break;
                    }
                    lock.lock();
                }
                if (connection->closed) break;
            }
            auto got = socket.receive(10ms);
            if (!got) break;
            if (!*got) {
                if (socket.closed()) break;
                continue;
            }
            auto opened = transport->open(bytes_of((*got)->data));
            if (!opened) {
                (void)socket.close(1008, "a message was not authentic");
                break;
            }
            std::scoped_lock lock(connection->mutex);
            connection->asked.emplace_back(text_of(*opened));
        }
        {
            std::scoped_lock lock(connection->mutex);
            connection->closed = true;
        }
        remote_log.info("{} left", openas::format(connection->participant.actor));
    }
};

Authority::Authority(std::unique_ptr<State> state) : state_(std::move(state)) {}
Authority::~Authority() { close(); }

std::expected<std::unique_ptr<Authority>, std::string> Authority::start(std::vector<Subject*> subjects, AuthorityOptions options) {
    auto state = std::make_unique<State>();
    state->subjects = std::move(subjects);
    state->options = std::move(options);
    if (!state->options.facts) state->options.facts = std::make_shared<Facts>();
    if (!state->options.changes) state->options.changes = std::make_shared<Changes>();
    State* held = state.get();
    mlibs::http::ServerOptions server{.at = state->options.at, .limits = {}, .socket = {}, .connections = 64, .idle = std::chrono::milliseconds(30000), .secure = {}};
    const std::string target = state->options.target;
    auto started = mlibs::http::Server::start(
        std::move(server),
        [](const mlibs::http::Request&) { return mlibs::http::Reply{.status = 404, .body = R"({"error":"a workspace's authority speaks WebSocket"})", .type = "application/json", .headers = {}}; },
        [held, target](mlibs::http::Socket& socket, const mlibs::http::Request& request) {
            if (request.path != target) return (void)socket.close(1008, std::format("the authority is at {}", target));
            held->serve(socket);
        });
    if (!started) return std::unexpected(started.error());
    state->server = std::move(*started);
    return std::make_unique<Authority>(std::move(state));
}

mcpplibs::os::net::endpoint Authority::local() const { return state_->server->local(); }
const noise::Key& Authority::public_key() const noexcept { return state_->options.key.public_key(); }

std::size_t Authority::poll() {
    std::vector<std::shared_ptr<Connection>> connections;
    {
        std::scoped_lock lock(state_->mutex);
        std::erase_if(state_->connections, [](const std::shared_ptr<Connection>& one) {
            std::scoped_lock inner(one->mutex);
            return one->closed && one->asked.empty();
        });
        connections = state_->connections;
    }
    std::size_t served = 0;
    for (const auto& connection : connections) {
        std::deque<std::string> asked;
        {
            std::scoped_lock lock(connection->mutex);
            asked.swap(connection->asked);
        }
        if (asked.empty()) continue;
        if (!connection->session) {
            const AuthorityOptions& options = state_->options;
            connection->session = std::make_unique<SubjectSession>(
                state_->subjects, SessionOptions{.carried = {},
                                                 .access = options.access,
                                                 .session = options.access ? options.access->open_session(connection->participant.restrictions) : nullptr,
                                                 .actor = connection->participant.actor,
                                                 .facts = options.facts,
                                                 .changes = options.changes,
                                                 .claims = options.claims,
                                                 .clock = options.clock,
                                                 .wake = {},
                                                 .approvals = options.approvals,
                                                 .levels = options.levels,
                                                 .last = {},
                                                 .command_line = false});
        }
        for (const std::string& line : asked) {
            std::vector<std::string> records;
            connection->session->request(line, [&](std::string_view record) { records.emplace_back(record); });
            ++served;
            std::scoped_lock lock(connection->mutex);
            for (std::string& record : records) connection->answered.push_back(std::move(record));
        }
    }
    for (Subject* subject : state_->subjects) subject->poll();
    return served;
}

std::size_t Authority::connected() const {
    std::scoped_lock lock(state_->mutex);
    return static_cast<std::size_t>(std::ranges::count_if(state_->connections, [](const std::shared_ptr<Connection>& one) {
        std::scoped_lock inner(one->mutex);
        return !one->closed;
    }));
}

void Authority::close() {
    if (state_ && state_->server) state_->server->close();
}

// --- a participant ---

struct RemoteSession::State {
    std::optional<mlibs::http::Socket> socket;
    std::optional<noise::Transport> transport;
    std::vector<std::uint8_t> binding;
    std::chrono::milliseconds wait{5000};
};

RemoteSession::RemoteSession(std::unique_ptr<State> state) : state_(std::move(state)) {}
RemoteSession::~RemoteSession() {
    if (state_ && state_->socket) {
        (void)state_->socket->close();
        state_->socket->shutdown();
    }
}

std::expected<std::unique_ptr<RemoteSession>, std::string> RemoteSession::connect(mcpplibs::os::net::endpoint at, std::string_view target, const noise::StaticKey& key,
                                                                                  const noise::Key& authority, std::chrono::milliseconds patience) {
    auto connection = mcpplibs::os::net::connect(at);
    if (!connection) return std::unexpected(std::format("no authority at {}: {}", at.to_string(), connection.error().message()));
    auto socket = mlibs::http::Socket::connect(std::move(*connection), target, at.to_string(), patience);
    if (!socket) return std::unexpected(std::format("the authority at {} did not take a WebSocket: {}", at.to_string(), socket.error()));
    auto handshake = noise::Handshake::initiator(key);
    if (!handshake) return std::unexpected(std::string("a handshake could not begin"));
    while (handshake->next() == noise::Handshake::Next::read || handshake->next() == noise::Handshake::Next::write) {
        if (handshake->next() == noise::Handshake::Next::write) {
            auto message = handshake->write();
            if (!message || !socket->send(text_of(*message), true)) return std::unexpected(std::string("the handshake could not be sent"));
        } else {
            auto message = receive_binary(*socket, patience);
            if (!message) return std::unexpected(std::format("the handshake ended: {}", message.error()));
            if (!handshake->read(bytes_of(*message))) return std::unexpected(std::string("the authority's handshake was not authentic"));
            // The authority's key, as soon as it is shown: another one is not the authority meant.
            if (const auto shown = handshake->remote_key(); shown && *shown != authority) {
                (void)socket->close(1008, "not the authority expected");
                return std::unexpected(std::string("the peer's key is not the authority's expected: the connection is ended"));
            }
        }
    }
    auto state = std::make_unique<State>();
    state->binding = handshake->hash();
    auto transport = handshake->split();
    if (!transport) return std::unexpected(std::string("the channel could not be made"));
    // The authority decides once the handshake is through: a refusal closes at once.
    auto first = socket->receive(std::chrono::milliseconds(100));
    if (first && !*first && socket->closed()) return std::unexpected(std::format("the authority refused this key: {}", socket->closed()->reason));
    state->transport.emplace(std::move(*transport));
    state->socket.emplace(std::move(*socket));
    state->wait = patience;
    if (first && *first) {
        // Nothing is sent before a request: a message now is the authority's mistake.
        return std::unexpected(std::string("the authority spoke before it was asked"));
    }
    return std::make_unique<RemoteSession>(std::move(state));
}

void RemoteSession::request(std::string_view line, const Reply& reply) {
    const auto fail = [&](std::string_view why) {
        if (!reply) return;
        reply(std::format(R"({{"kind":"error","code":"unavailable","text":{}}})", json_text(why)));
        reply(R"({"kind":"result","exitCode":1})");
    };
    if (!state_->socket || !state_->transport) return fail("the session with the authority is closed");
    auto sealed = state_->transport->seal(bytes_of(line));
    if (!sealed || !state_->socket->send(text_of(*sealed), true)) return fail("the request could not be sent to the authority");
    // The answer's records, until its result: the authority answers when its owner polls.
    const auto deadline = std::chrono::steady_clock::now() + std::max(state_->wait, std::chrono::milliseconds(30000));
    while (std::chrono::steady_clock::now() < deadline) {
        auto got = state_->socket->receive(std::chrono::milliseconds(50));
        if (!got) return fail(std::format("the connection to the authority was lost: {}", got.error()));
        if (!*got) {
            if (const auto closed = state_->socket->closed()) return fail(std::format("the authority closed the session: {}", closed->reason));
            continue;
        }
        auto opened = state_->transport->open(bytes_of((*got)->data));
        if (!opened) return fail("an answer was not authentic");
        const std::string_view record = text_of(*opened);
        if (reply) reply(record);
        if (ends_answer(record)) return;
    }
    fail("the authority did not answer in time");
}

const std::vector<std::uint8_t>& RemoteSession::binding() const noexcept { return state_->binding; }

}  // namespace meng::agent::remote
