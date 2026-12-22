// mlibs.http's Link in a page: the page's own WebSocket (src/js/mlibs_link.js), read as the program asks.
module mlibs.http;

import std;

extern "C" {
int mlibs_link_open(const char* address, int length);
int mlibs_link_state(int link);
int mlibs_link_next(int link);
int mlibs_link_take(int link, void* into);
int mlibs_link_send(int link, const char* bytes, int length, int binary);
int mlibs_link_queued(int link);
int mlibs_link_code(int link);
int mlibs_link_reason(int link, char* into, int capacity);
void mlibs_link_close(int link, int code, const char* reason, int length);
void mlibs_link_drop(int link);
}

namespace mlibs::http {

struct Link::State {
    int link = 0;
    SocketLimits limits;
    std::vector<std::pair<std::string, bool>> waiting;  // sent before it was open
    ~State() { mlibs_link_drop(link); }

    [[nodiscard]] Closing ending() const {
        std::array<char, 512> reason{};
        const int length = mlibs_link_reason(link, reason.data(), static_cast<int>(reason.size()));
        return {.code = static_cast<std::uint16_t>(mlibs_link_code(link)), .reason = std::string(reason.data(), static_cast<std::size_t>(std::max(0, length)))};
    }
    void flush() {
        if (mlibs_link_state(link) != 1) return;
        for (const auto& [data, binary] : std::exchange(waiting, {})) (void)mlibs_link_send(link, data.data(), static_cast<int>(data.size()), binary);
    }
};

Link::Link(std::shared_ptr<State> state) : state_(std::move(state)) {}
Link::Link(Link&&) noexcept = default;
Link& Link::operator=(Link&&) noexcept = default;
Link::~Link() = default;

std::expected<Link, std::string> Link::open(std::string_view address, SocketLimits limits) {
    if (!address.starts_with("ws://") && !address.starts_with("wss://")) return std::unexpected(std::format("`{}` is no WebSocket's address: wss://HOST/PATH", address));
    auto state = std::make_shared<State>();
    state->limits = limits;
    state->link = mlibs_link_open(address.data(), static_cast<int>(address.size()));
    return Link(std::move(state));
}

std::expected<Link, std::string> Link::opening(std::function<std::expected<Socket, std::string>()>) {
    return std::unexpected(std::string("a page's connection is the page's own: open it by its address"));
}

bool Link::opened() const { return mlibs_link_state(state_->link) == 1; }

std::expected<std::optional<Message>, std::string> Link::receive(std::chrono::milliseconds) {
    state_->flush();
    if (const int length = mlibs_link_next(state_->link); length >= 0) {
        Message out;
        out.data.resize(static_cast<std::size_t>(length));
        out.binary = mlibs_link_take(state_->link, out.data.data()) != 0;
        if (out.data.size() > state_->limits.message) return std::unexpected(std::format("a message of {} bytes: at most {}", out.data.size(), state_->limits.message));
        return std::optional<Message>(std::move(out));
    }
    // Lost, or never made: an error; closed by either side: nothing more comes.
    if (mlibs_link_state(state_->link) == 2)
        if (const Closing how = state_->ending(); how.code == 1006) return std::unexpected(how.reason);
    return std::optional<Message>();
}

std::expected<void, std::string> Link::send(std::string_view data, bool binary) {
    state_->flush();
    const int now = mlibs_link_state(state_->link);
    if (now == 2) return std::unexpected(std::string("the connection has ended"));
    if (queued() + data.size() > state_->limits.queued) return std::unexpected(std::format("{} bytes wait to be written (at most {})", queued(), state_->limits.queued));
    if (now == 0) state_->waiting.emplace_back(std::string(data), binary);
    else (void)mlibs_link_send(state_->link, data.data(), static_cast<int>(data.size()), binary);
    return {};
}

std::size_t Link::queued() const {
    std::size_t bytes = static_cast<std::size_t>(std::max(0, mlibs_link_queued(state_->link)));
    for (const auto& [data, binary] : state_->waiting) bytes += data.size();
    return bytes;
}

std::expected<void, std::string> Link::close(std::uint16_t code, std::string_view reason) {
    mlibs_link_close(state_->link, code, reason.data(), static_cast<int>(reason.size()));
    return {};
}

std::optional<Closing> Link::closed() const { return mlibs_link_state(state_->link) == 2 ? std::optional(state_->ending()) : std::nullopt; }

void Link::shutdown() { mlibs_link_close(state_->link, 1000, "", 0); }

}  // namespace mlibs::http
