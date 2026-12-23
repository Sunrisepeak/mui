// mlibs.http's Link on a system: a Socket over TCP, connected and upgraded on a thread of its own.
module mlibs.http;

import std;
import mcpplibs.os;

namespace mlibs::http {

struct Link::State {
    mutable std::mutex lock;
    std::condition_variable changed;  // connected, or not
    std::optional<Socket> socket;
    std::string failure;  // why it could not be made
    std::vector<std::pair<std::string, bool>> waiting;  // sent before it was open
    bool ending = false;
};

Link::Link(std::shared_ptr<State> state) : state_(std::move(state)) {}
Link::Link(Socket socket) : state_(std::make_shared<State>()) { state_->socket.emplace(std::move(socket)); }
Link::Link(Link&&) noexcept = default;
Link& Link::operator=(Link&&) noexcept = default;
Link::~Link() {
    if (state_) shutdown();
}

std::expected<SocketAddress, std::string> socket_address(std::string_view rest) {
    const auto slash = rest.find('/');
    const std::string host(rest.substr(0, slash)), target(slash == std::string_view::npos ? std::string_view("/") : rest.substr(slash));
    // An address of numbers: names are not looked up here.
    const auto at = mcpplibs::os::net::endpoint::parse(host);
    if (!at) return std::unexpected(std::format("`{}` is no `HOST:PORT` of numbers ({})", host, at.error().message()));
    return SocketAddress{*at, host, target};
}

std::expected<Link, std::string> Link::open(std::string_view address, SocketLimits limits) {
    if (address.starts_with("wss://"))
        return std::unexpected(std::format("`{}`: under TLS a connection is made by "
                                           "mlibs.http.tls, and given as a Link",
                                           address));
    constexpr std::string_view scheme = "ws://";
    if (!address.starts_with(scheme))
        return std::unexpected(
            std::format("`{}` is no WebSocket's address: ws://HOST:PORT/PATH", address));
    const auto where = socket_address(address.substr(scheme.size()));
    if (!where)
        return std::unexpected(where.error());
    return opening([at = where->at, host = where->host, target = where->target,
                    limits]() -> std::expected<Socket, std::string> {
        auto connection = mcpplibs::os::net::connect(at);
        if (!connection)
            return std::unexpected(
                std::format("no connection to {}: {}", host, connection.error().message()));
        auto made = Socket::connect(std::move(*connection), target, host, std::chrono::seconds(10), limits);
        if (!made)
            return std::unexpected(
                std::format("no WebSocket at {}{}: {}", host, target, made.error()));
        return made;
    });
}

std::expected<Link, std::string> Link::opening(std::function<std::expected<Socket, std::string>()> make) {
    // Connecting ends when the system says so — minutes, where nothing answers — and no one waits for it: a link let go
    // meanwhile is the thread's alone.
    auto state = std::make_shared<State>();
    std::thread([state, make = std::move(make)] {
        auto made = make();
        const std::scoped_lock hold(state->lock);
        if (!made) state->failure = std::move(made.error());
        else if (!state->ending) {
            for (const auto& [data, binary] : state->waiting) (void)made->send(data, binary);
            state->socket.emplace(std::move(*made));
        }
        state->waiting.clear();
        state->changed.notify_all();
    }).detach();
    return Link(std::move(state));
}

bool Link::opened() const {
    const std::scoped_lock hold(state_->lock);
    return state_->socket && !state_->socket->closed();
}

std::expected<std::optional<Message>, std::string> Link::receive(std::chrono::milliseconds patience) {
    {
        std::unique_lock hold(state_->lock);
        const auto until = std::chrono::steady_clock::now() + patience;
        if (!state_->changed.wait_until(hold, until, [&] { return state_->socket || !state_->failure.empty(); })) return std::optional<Message>();
        if (!state_->failure.empty()) return std::unexpected(state_->failure);
        patience = std::max(std::chrono::milliseconds(0), std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()));
    }
    // (Made once and never replaced: read without the lock, as a Socket may be while another sends.)
    return state_->socket->receive(patience);
}

std::expected<void, std::string> Link::send(std::string_view data, bool binary) {
    const std::scoped_lock hold(state_->lock);
    if (!state_->failure.empty()) return std::unexpected(state_->failure);
    if (state_->socket) return state_->socket->send(data, binary);
    state_->waiting.emplace_back(std::string(data), binary);
    return {};
}

std::size_t Link::queued() const {
    const std::scoped_lock hold(state_->lock);
    std::size_t bytes = state_->socket ? state_->socket->queued() : 0;
    for (const auto& [data, binary] : state_->waiting) bytes += data.size();
    return bytes;
}

std::expected<void, std::string> Link::close(std::uint16_t code, std::string_view reason) {
    const std::scoped_lock hold(state_->lock);
    state_->ending = true;
    return state_->socket ? state_->socket->close(code, reason) : std::expected<void, std::string>{};
}

std::optional<Closing> Link::closed() const {
    const std::scoped_lock hold(state_->lock);
    if (!state_->failure.empty()) return Closing{.code = 1006, .reason = state_->failure};
    return state_->socket ? state_->socket->closed() : std::nullopt;
}

void Link::shutdown() {
    const std::scoped_lock hold(state_->lock);
    state_->ending = true;
    if (state_->socket) state_->socket->shutdown();
}

}  // namespace mlibs::http
