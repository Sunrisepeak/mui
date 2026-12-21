// A server: a listener of mcpplibs.os at any endpoint, a thread per connection, HTTP/1.1 kept
// alive as clients ask, an upgrade handed over as a WebSocket; limits on connections, requests and
// idle time, so that what a network sends cannot hold the server.
module mlibs.http;

import std;
import mcpplibs.os;

namespace mlibs::http {

namespace os = mcpplibs::os;

struct Server::State {
    ServerOptions options;
    Handler handler;
    Upgrade upgrade;
    os::ipc::listener listener;
    os::net::endpoint local;
    mutable std::mutex lock;
    std::map<std::size_t, std::function<void()>> open;  // each connection's shutdown, while served
    std::list<std::pair<std::jthread, std::shared_ptr<std::atomic<bool>>>> workers;
    std::size_t next = 0;
    std::atomic<bool> stopping{false};
    std::jthread accepting;
    bool closed = false;

    // A worker's connection known while it is served, so that `close` can end it.
    std::size_t enter(std::function<void()> shutdown) {
        const std::scoped_lock hold(lock);
        open[next] = std::move(shutdown);
        return next++;
    }
    void change(std::size_t key, std::function<void()> shutdown) {
        const std::scoped_lock hold(lock);
        open[key] = std::move(shutdown);
    }
    void leave(std::size_t key) {
        const std::scoped_lock hold(lock);
        open.erase(key);
    }

    void serve(os::ipc::connection connection) {
        // Under TLS, the handshake first (its own patience); a failed one closes the connection.
        std::unique_ptr<Stream> stream;
        if (options.secure) {
            auto made = options.secure(std::move(connection));
            if (!made)
                return;
            stream = std::move(*made);
        } else {
            stream = plain(std::move(connection));
        }
        Stream& served_stream = *stream;
        const std::size_t key = enter([&served_stream] { served_stream.shutdown(); });
        RequestReader reader(options.limits);
        while (!stopping) {
            auto request = receive(*stream, reader, options.idle);
            if (!request) {
                // Not HTTP, or over a limit: said, then the connection closed.
                static_cast<void>(stream->write(response(reader.too_large() ? 413 : 400,
                                                         request.error(), {.type = "text/plain"})));
                stream->shutdown_write();
                break;
            }
            if (!*request)
                break;  // idle, or the connection's end
            Request& asked = **request;
            if (asked.upgrade && lists_websocket(asked)) {
                if (!upgrade) {
                    static_cast<void>(
                        stream->write(response(404, "no WebSocket here", {.type = "text/plain"})));
                    stream->shutdown_write();
                    break;
                }
                change(key, [] {});
                auto socket =
                    Socket::accept(std::move(stream), asked, reader.rest(), options.socket);
                if (socket) {
                    Socket& served = *socket;
                    change(key, [&served] { served.shutdown(); });
                    upgrade(served, asked);
                    change(key, [] {});
                }
                break;
            }
            const Reply reply =
                handler ? handler(asked)
                        : Reply{.status = 404, .body = "nothing here", .type = "text/plain"};
            if (!stream->write(response(reply.status, reply.body,
                                        {.type = reply.type,
                                         .headers = reply.headers,
                                         .keep_alive = asked.keep_alive})))
                break;
            if (!asked.keep_alive) {
                stream->shutdown_write();
                break;
            }
        }
        leave(key);
    }

    static bool lists_websocket(const Request& asked) {
        std::string upgrade_header(asked.header("upgrade"));
        for (char& letter : upgrade_header)
            letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
        return upgrade_header.contains("websocket");
    }

    void accept_all() {
        while (!stopping) {
            auto accepted = listener.accept_for(std::chrono::milliseconds(200));
            if (!accepted)
                break;
            // Workers that ended, joined (each joins at once: its thread is done).
            {
                const std::scoped_lock hold(lock);
                workers.remove_if([](const auto& worker) { return worker.second->load(); });
            }
            if (!*accepted)
                continue;
            os::ipc::connection connection = std::move(**accepted);
            // Connections being served, a TLS handshake under way included.
            std::size_t serving = 0;
            {
                const std::scoped_lock hold(lock);
                serving = workers.size();
            }
            if (serving >= options.connections) {
                // Said in plain HTTP; under TLS a plain answer is noise, so the connection only
                // ends.
                if (!options.secure)
                    static_cast<void>(connection.write(
                        response(503, std::format("{} connections are served already", serving),
                                 {.type = "text/plain", .headers = {{"Retry-After", "1"}}})));
                connection.shutdown_write();
                continue;
            }
            auto done = std::make_shared<std::atomic<bool>>(false);
            const std::scoped_lock hold(lock);
            workers.emplace_back(std::jthread(
                                     [this, done](os::ipc::connection given) {
                                         serve(std::move(given));
                                         done->store(true);
                                     },
                                     std::move(connection)),
                                 done);
        }
    }
};

Server::Server(std::unique_ptr<State> state) : state_(std::move(state)) {}

std::expected<std::unique_ptr<Server>, std::string>
Server::start(ServerOptions options, Handler handler, Upgrade upgrade) {
    auto listener = os::net::listen(options.at);
    if (!listener)
        return std::unexpected(std::format("no listener at {}: {}", options.at.to_string(),
                                           listener.error().message()));
    auto state = std::make_unique<State>();
    state->listener = std::move(*listener);
    const auto local = os::net::local(state->listener);
    state->local = local ? *local : options.at;
    state->options = std::move(options);
    state->handler = std::move(handler);
    state->upgrade = std::move(upgrade);
    State* shared = state.get();
    state->accepting = std::jthread([shared] { shared->accept_all(); });
    return std::make_unique<Server>(std::move(state));
}

Server::~Server() {
    close();
}

os::net::endpoint Server::local() const {
    return state_->local;
}

std::size_t Server::open() const {
    const std::scoped_lock hold(state_->lock);
    return state_->open.size();
}

void Server::close() {
    if (!state_ || state_->closed)
        return;
    state_->closed = true;
    state_->stopping = true;
    if (state_->accepting.joinable())
        state_->accepting.join();
    {
        const std::scoped_lock hold(state_->lock);
        for (auto& [_, shutdown] : state_->open)
            shutdown();
    }
    std::list<std::pair<std::jthread, std::shared_ptr<std::atomic<bool>>>> workers;
    {
        const std::scoped_lock hold(state_->lock);
        workers = std::move(state_->workers);
    }
    workers.clear();  // each joined
    state_->listener.close();
}

}  // namespace mlibs::http
