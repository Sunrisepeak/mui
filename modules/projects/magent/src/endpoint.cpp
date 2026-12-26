module meng.agent;

import std;
import mlibs.log;
import mlibs.hash;
import mlibs.json;
import mcpplibs.os;

namespace meng::agent {

namespace ipc = mcpplibs::os::ipc;

namespace {

constexpr std::string_view descriptor_suffix = ".endpoint.xdef.json";

// A path as UTF-8 text (never through the code page: a Chinese folder on an English system).
std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

// A shared connection: its reader thread and the replies of the serving thread both use it.
struct Link {
    ipc::connection   conn;
    std::atomic<bool> open{true};
    bool              proven = true;  // a loopback connection: proven by its first line, the secret
};

struct Incoming {
    std::shared_ptr<Link> link;
    std::string           line;
};

// The listener, shared with its accept thread. Once a stop is asked for, that thread touches nothing but this: a
// listener whose name was removed while it ran — or removed and taken by another — can be reached by no connection of
// ours, so its accept never returns, and stop() lets the thread go holding it (red 146) instead of waiting for it forever.
struct Accepting {
    ipc::listener      listener;
    std::mutex         handing;  // held while an accepted connection is handed over
    std::promise<void> left;     // kept as the thread ends
};

}  // namespace

std::filesystem::path default_directory() {
    if (auto base = mcpplibs::os::dirs::runtime()) return *base / "openmui";
    // Every user's in one place there: a name of this user's own (their home's).
    const auto home = mcpplibs::os::dirs::home();
    return mcpplibs::os::dirs::temp() / std::format("openmui-{}", mlibs::hash::sha256_hex(home ? utf8(*home) : std::string()).substr(0, 12));
}

bool anothers(const std::filesystem::path& directory) { return mcpplibs::os::fs::owner_of(directory) == mcpplibs::os::fs::owner::another_user; }

std::expected<void, std::string> own_directory(const std::filesystem::path& directory) {
    std::error_code error;
    const bool made = std::filesystem::create_directories(directory, error);
    if (anothers(directory)) return std::unexpected(std::format("{} is another user's: give a directory of your own", utf8(directory)));
    if (made) std::filesystem::permissions(directory, std::filesystem::perms::owner_all, error);
    return {};
}

std::vector<EndpointInfo> list(const std::filesystem::path& directory) {
    std::vector<EndpointInfo> out;
    if (anothers(directory)) return out;
    std::error_code ec;
    for (auto each = std::filesystem::directory_iterator(directory, ec); !ec && each != std::default_sentinel; each.increment(ec)) {
        const auto& entry = *each;
        const std::string file = utf8(entry.path().filename());
        if (!file.ends_with(descriptor_suffix)) continue;
        auto text = mcpplibs::os::fs::read(entry.path());
        if (!text) continue;
        auto document = mlibs::json::Document::parse(*text, file);
        if (!document) continue;
        const auto root = document->root();
        EndpointInfo info;
        info.name = root["name"].text().value_or("");
        info.app = root["app"].text().value_or("");
        info.interface_name = root["interface"].text().value_or("");
        info.directory = directory;
        if (!info.name.empty()) out.push_back(std::move(info));
    }
    std::ranges::sort(out, {}, &EndpointInfo::name);
    return out;
}

struct Endpoint::Impl {
    EndpointOptions                                     options;
    std::filesystem::path                               directory;
    std::shared_ptr<Accepting>                          accepting;
    std::jthread                                        acceptor;
    std::optional<mcpplibs::os::net::loopback_listener> loopback;
    std::jthread                                        loopback_acceptor;
    std::string                                         secret;
    mutable std::mutex                                  lock;
    std::vector<std::jthread>                           readers;
    std::vector<std::shared_ptr<Link>>                  links;
    std::deque<Incoming>                                inbox;
    std::map<const Link*, std::unique_ptr<Session>>     sessions;
    bool                                                running = false;

    explicit Impl(EndpointOptions given) : options(std::move(given)) {}

    void read_loop(std::stop_token stop, std::shared_ptr<Link> link) {
        std::string buffer;
        // Its read blocks until there is something (no wake-ups at rest): stop() and a dropped link shut it down.
        while (!stop.stop_requested() && link->open) {
            auto got = link->conn.read();
            if (!got) break;            // closed or failed
            if (got->empty()) break;    // end of stream, or shut down
            buffer += *got;
            for (auto nl = buffer.find('\n'); nl != std::string::npos; nl = buffer.find('\n')) {
                std::string line = buffer.substr(0, nl);
                buffer.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) continue;
                if (!link->proven) {
                    // A loopback connection's first line: the secret, or it goes.
                    if (line != secret) {
                        link->open = false;
                        break;
                    }
                    link->proven = true;
                    continue;
                }
                {
                    std::scoped_lock guard(lock);
                    inbox.push_back({link, std::move(line)});
                }
                if (options.wake) options.wake();
            }
        }
        link->open = false;
    }

    void take(ipc::connection connection, bool proven) {
        auto link = std::make_shared<Link>();
        link->conn = std::move(connection);
        link->proven = proven;
        std::scoped_lock guard(lock);
        links.push_back(link);
        readers.emplace_back([this, link](std::stop_token stop) { read_loop(stop, link); });
    }

    void accept_loopback(std::stop_token stop) {
        while (!stop.stop_requested()) {
            auto connection = loopback->accept();
            if (stop.stop_requested()) break;  // the connection stop() made to wake this
            if (!connection) continue;
            take(std::move(*connection), false);
        }
    }

    // Its accept blocks (no wake-ups at rest): a connection of its own wakes it to see it is asked to stop. A stop
    // asked for is seen under `handing` before anything of this endpoint is touched.
    void accept_loop(std::stop_token stop, std::shared_ptr<Accepting> held) {
        while (!stop.stop_requested()) {
            auto connection = held->listener.accept();
            std::scoped_lock guard(held->handing);
            if (stop.stop_requested()) break;
            if (!connection) break;
            take(std::move(*connection), true);
        }
        held->left.set_value();
    }
};

Endpoint::Endpoint(EndpointOptions options) : impl_(std::make_unique<Impl>(std::move(options))) {
    Impl& d = *impl_;
    if (d.options.name.empty()) d.options.name = !d.options.app.empty() ? d.options.app : "openmui-app";
    d.directory = d.options.directory.empty() ? default_directory() : d.options.directory;
}

Endpoint::~Endpoint() { stop(); }

std::expected<void, std::string> Endpoint::start() {
    Impl& d = *impl_;
    if (d.running) return {};
    std::error_code ec;
    if (auto own = own_directory(d.directory); !own) return own;
    auto listening = ipc::listener::listen(d.directory, d.options.name);
    if (!listening) {
        // A local socket's address is the directory's whole path with the name on a system that binds by path
        // (Windows): 108 bytes, and beyond them the system's refusal says nothing of why.
        const std::size_t length = utf8(std::filesystem::absolute(d.directory, ec)).size() + 1 + d.options.name.size();
        const std::string why = length + 1 > 108 ? std::format(" (the directory's path and the name are {} bytes; where a local socket is bound by its path, its address holds 108: "
                                                               "give a shorter directory)", length)
                                                 : std::string();
        return std::unexpected(std::format("listening as '{}' in {}: {}{}", d.options.name, utf8(d.directory), listening.error().message(), why));
    }
    d.accepting = std::make_shared<Accepting>();
    d.accepting->listener = std::move(*listening);
    std::string descriptor = std::format("{{\"name\":{},\"app\":{},\"interface\":{},\"spec\":{}", json_text(d.options.name), json_text(d.options.app),
                                         json_text(d.options.interface_name), json_text(d.options.spec));
    if (d.options.loopback) {
        auto secret = mcpplibs::os::random::hex(16);
        if (!secret) return std::unexpected(std::format("a secret for the loopback: {}", secret.error().message()));
        auto opened = mcpplibs::os::net::loopback_listener::listen(*d.options.loopback);
        if (!opened) return std::unexpected(std::format("listening on the loopback: {}", opened.error().message()));
        d.secret = *secret;
        d.loopback.emplace(std::move(*opened));
        if (auto written = mcpplibs::os::fs::write_atomic(d.directory / (d.options.name + ".secret"), d.secret); !written)
            return std::unexpected(std::format("the loopback's secret was not written: {}", written.error().message()));
        descriptor += std::format(",\"port\":{}", d.loopback->port());
        d.loopback_acceptor = std::jthread([&d](std::stop_token stop) { d.accept_loopback(stop); });
    }
    descriptor += '}';
    if (auto written = mcpplibs::os::fs::write_atomic(d.directory / (d.options.name + std::string(descriptor_suffix)), descriptor); !written)
        mlibs::log::warn("the endpoint descriptor was not written: {}", written.error().message());
    d.acceptor = std::jthread([&d, held = d.accepting](std::stop_token stop) { d.accept_loop(stop, held); });
    d.running = true;
    return {};
}

void Endpoint::stop() {
    Impl& d = *impl_;
    if (!d.running) return;
    d.acceptor.request_stop();
    // Reached by its name, the thread sees the stop at once; what answers at the name may be another's by now, and then
    // it never does.
    constexpr std::chrono::seconds at_once{1};
    const auto left = d.accepting->left.get_future();
    if (ipc::connection::connect(d.directory, d.options.name) && left.wait_for(at_once) == std::future_status::ready) {
        d.acceptor.join();
        d.accepting->listener.close();
    } else {
        // Its name is gone (the directory removed while it ran), or another's: no connection can wake the accept. Once
        // `handing` is passed the thread can touch nothing of this endpoint, so it is let go with the listener it holds.
        { std::scoped_lock guard(d.accepting->handing); }
        d.acceptor.detach();
        mlibs::log::warn("the endpoint '{}' in {} was no longer reachable by its name: its listener is let go", d.options.name, utf8(d.directory));
    }
    d.accepting.reset();
    if (d.loopback) {
        // Its accept blocks: a connection of its own wakes it to see it is asked to stop.
        d.loopback_acceptor.request_stop();
        (void)mcpplibs::os::net::connect_loopback(d.loopback->port());
        if (d.loopback_acceptor.joinable()) d.loopback_acceptor.join();
        d.loopback->close();
        d.loopback.reset();
    }
    std::vector<std::jthread> readers;
    {
        std::scoped_lock guard(d.lock);
        for (auto& link : d.links) {
            link->open = false;
            link->conn.shutdown();  // a reader blocked in its read wakes with the end
        }
        readers = std::move(d.readers);
    }
    for (auto& reader : readers) reader.request_stop();
    readers.clear();  // joins
    for (auto& link : d.links) link->conn.close();
    d.links.clear();
    d.sessions.clear();
    d.inbox.clear();
    std::error_code ec;
    std::filesystem::remove(d.directory / (d.options.name + std::string(descriptor_suffix)), ec);
    std::filesystem::remove(d.directory / (d.options.name + ".secret"), ec);
    d.running = false;
}

bool Endpoint::listening() const noexcept { return impl_->running; }
const std::string& Endpoint::name() const noexcept { return impl_->options.name; }
const std::filesystem::path& Endpoint::directory() const noexcept { return impl_->directory; }
std::optional<std::uint16_t> Endpoint::loopback_port() const noexcept {
    return impl_->loopback ? std::optional<std::uint16_t>(impl_->loopback->port()) : std::nullopt;
}
const std::string& Endpoint::secret() const noexcept { return impl_->secret; }

std::size_t Endpoint::connections() const {
    std::scoped_lock guard(impl_->lock);
    return static_cast<std::size_t>(std::ranges::count_if(impl_->links, [](const auto& link) { return link->open.load(); }));
}

void Endpoint::each_session(const std::function<void(Session&)>& visit) {
    for (auto& [link, session] : impl_->sessions)
        if (session) visit(*session);
}

std::size_t Endpoint::pump() {
    Impl& d = *impl_;
    std::deque<Incoming> work;
    {
        std::scoped_lock guard(d.lock);
        if (d.options.per_connection == 0) work.swap(d.inbox);
        else {
            // Fair and bounded: each connection's first requests, in arrival order; the rest wait, in order.
            std::map<const Link*, std::size_t> taken;
            std::deque<Incoming> left;
            for (Incoming& incoming : d.inbox) {
                std::size_t& count = taken[incoming.link.get()];
                if (count++ < d.options.per_connection) work.push_back(std::move(incoming));
                else left.push_back(std::move(incoming));
            }
            d.inbox.swap(left);
        }
    }
    for (Incoming& incoming : work) {
        auto& session = d.sessions[incoming.link.get()];
        if (!session && d.options.session) session = d.options.session();
        if (!session) continue;  // an endpoint nobody answers at
        std::weak_ptr<Link> weak = incoming.link;
        session->request(incoming.line, [weak](std::string_view line) {
            auto link = weak.lock();
            if (!link || !link->open) return;
            std::string out(line);
            out += '\n';
            if (!link->conn.write(out)) link->open = false;
        });
    }
    for (auto& [link, session] : d.sessions)
        if (session) session->poll();
    // Forget connections that closed.
    {
        std::scoped_lock guard(d.lock);
        for (auto it = d.links.begin(); it != d.links.end();) {
            if (!(*it)->open && !std::ranges::any_of(d.inbox, [&](const Incoming& waiting) { return waiting.link == *it; })) {
                (*it)->conn.shutdown();  // its reader, if still in a read, ends
                d.sessions.erase(it->get());
                it = d.links.erase(it);
            } else {
                ++it;
            }
        }
    }
    return work.size();
}

// ── a connection to an endpoint ──────────────────────────────────────────

struct Connection::Impl {
    ipc::connection conn;
    std::string     buffer;
};

Connection::Connection(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Connection::Connection(Connection&&) noexcept = default;
Connection& Connection::operator=(Connection&&) noexcept = default;
Connection::~Connection() = default;

std::expected<Connection, std::string> Connection::connect(std::string_view name, const std::filesystem::path& directory) {
    if (anothers(directory)) return std::unexpected(std::format("{} is another user's: no endpoint there is this user's", utf8(directory)));
    auto opened = ipc::connection::connect(directory, name);
    if (!opened) return std::unexpected(std::format("no endpoint '{}' in {}: {}", name, utf8(directory), opened.error().message()));
    auto impl = std::make_unique<Impl>();
    impl->conn = std::move(*opened);
    return Connection(std::move(impl));
}

std::expected<Connection, std::string> Connection::connect_loopback(std::uint16_t port, std::string_view secret) {
    auto opened = mcpplibs::os::net::connect_loopback(port);
    if (!opened) return std::unexpected(std::format("no endpoint on the loopback at {}: {}", port, opened.error().message()));
    if (auto written = opened->write(std::format("{}\n", secret)); !written)
        return std::unexpected(std::format("the endpoint at {}: {}", port, written.error().message()));
    auto impl = std::make_unique<Impl>();
    impl->conn = std::move(*opened);
    return Connection(std::move(impl));
}

std::expected<void, std::string> Connection::send(std::string_view line) {
    std::string out(line);
    out += '\n';
    if (auto written = impl_->conn.write(out); !written) return std::unexpected(written.error().message());
    return {};
}

std::expected<std::optional<std::string>, std::string> Connection::receive(std::chrono::milliseconds timeout) {
    Impl& d = *impl_;
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (true) {
        if (const auto nl = d.buffer.find('\n'); nl != std::string::npos) {
            std::string line = d.buffer.substr(0, nl);
            d.buffer.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return line;
        }
        // Rounded up: a part of a millisecond left is still time to read in.
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0) return std::optional<std::string>{};
        auto got = d.conn.read_for(std::min(left, std::chrono::milliseconds(200)));
        if (!got) return std::unexpected(got.error().message());
        if (*got) {
            if ((*got)->empty()) return std::unexpected(std::string("the endpoint closed the connection"));
            d.buffer += **got;
        }
    }
}

}  // namespace meng::agent
