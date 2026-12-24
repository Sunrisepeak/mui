// A recording read for a film's sound (webm.cppm).
module meng.video.webm;

import std;
import meng.video;
import mlibs.signal;

namespace meng::video {

std::expected<Heard, std::string> read_sound(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::unexpected(std::string("cannot be read"));
    const std::string bytes{std::istreambuf_iterator<char>(in), {}};
    const auto view = std::as_bytes(std::span(bytes.data(), bytes.size()));
    if (bytes.starts_with("RIFF")) {
        auto read = mlibs::signal::read_wav(view);
        if (!read) return std::unexpected(read.error());
        return Heard{static_cast<std::int32_t>(read->rate), read->channels, std::move(read->samples)};
    }
    auto read = decode_webm(view);
    if (!read) return std::unexpected(std::format("neither a WAV nor a WebM: {}", read.error()));
    if (read->samples.empty()) return std::unexpected(std::string("it has no sound"));
    return Heard{read->rate, read->channels, std::move(read->samples)};
}

}  // namespace meng::video
