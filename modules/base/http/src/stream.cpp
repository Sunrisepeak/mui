// A connection of mcpplibs.os as a Stream: its bytes as they are.
module mlibs.http;

import std;
import mcpplibs.os;

namespace mlibs::http {

namespace {

class Plain final : public Stream {
public:
    explicit Plain(mcpplibs::os::ipc::connection connection) : connection_(std::move(connection)) {}

    std::expected<std::optional<std::string>, std::string>
    read_for(std::chrono::milliseconds timeout) override {
        auto chunk = connection_.read_for(timeout);
        if (!chunk)
            return std::unexpected(std::format("the connection: {}", chunk.error().message()));
        return std::move(*chunk);
    }

    std::expected<void, std::string> write(std::string_view bytes) override {
        if (auto written = connection_.write(bytes); !written)
            return std::unexpected(std::format("the connection: {}", written.error().message()));
        return {};
    }

    void shutdown_write() override {
        connection_.shutdown_write();
    }
    void shutdown() override {
        connection_.shutdown();
    }
private:
    mcpplibs::os::ipc::connection connection_;
};

}  // namespace

std::unique_ptr<Stream> plain(mcpplibs::os::ipc::connection connection) {
    return std::make_unique<Plain>(std::move(connection));
}

}  // namespace mlibs::http
