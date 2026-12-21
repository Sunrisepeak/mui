// mlibs.signal (signal.cppm): WAV files read and written — the samples a sound's analysis takes, as a file holds them.
module mlibs.signal;

import std;

namespace mlibs::signal {

std::expected<Pcm, std::string> read_wav(std::span<const std::byte> file) {
    const auto unsigned_at = [&](std::size_t at, int bytes) {
        std::uint32_t value = 0;
        for (int byte = 0; byte < bytes; ++byte) value |= static_cast<std::uint32_t>(file[at + static_cast<std::size_t>(byte)]) << (8 * byte);
        return value;
    };
    const auto tagged = [&](std::size_t at, std::string_view tag) {
        if (at + 4 > file.size()) return false;
        for (std::size_t index = 0; index < 4; ++index)
            if (static_cast<char>(file[at + index]) != tag[index]) return false;
        return true;
    };
    if (!tagged(0, "RIFF") || !tagged(8, "WAVE")) return std::unexpected(std::string("not a WAV file (no RIFF/WAVE header)"));
    std::uint32_t format = 0, channels = 0, rate = 0, bits = 0;
    std::span<const std::byte> data;
    for (std::size_t at = 12; at + 8 <= file.size();) {  // the chunks: fmt and data, the rest passed over
        const std::size_t size = unsigned_at(at + 4, 4), body = at + 8;
        if (body + size > file.size()) return std::unexpected(std::format("a chunk runs past the file's end (at byte {})", at));
        if (tagged(at, "fmt ") && size >= 16) {
            format = unsigned_at(body, 2), channels = unsigned_at(body + 2, 2), rate = unsigned_at(body + 4, 4), bits = unsigned_at(body + 14, 2);
            if (format == 0xfffe && size >= 26) format = unsigned_at(body + 24, 2);  // extensible: its sub-format's first two bytes
        } else if (tagged(at, "data")) {
            data = file.subspan(body, size);
        }
        at = body + size + (size & 1);
    }
    if (channels == 0 || rate == 0) return std::unexpected(std::string("no fmt chunk"));
    if (!((format == 1 && (bits == 8 || bits == 16 || bits == 24)) || (format == 3 && bits == 32)))
        return std::unexpected(std::format("format {} at {} bits: 8-, 16-, 24-bit PCM or 32-bit float is read", format, bits));
    const std::size_t width = bits / 8, frame = width * channels, frames = data.size() / frame;
    Pcm out{.samples = std::vector<float>(frames * channels), .rate = static_cast<std::int32_t>(rate), .channels = static_cast<int>(channels)};
    const std::size_t base = static_cast<std::size_t>(data.data() - file.data());
    for (std::size_t index = 0; index < frames * channels; ++index) {
        const std::size_t at = base + index * width;
        double value = 0;
        if (format == 3) value = std::bit_cast<float>(unsigned_at(at, 4));
        else if (bits == 8) value = (static_cast<double>(unsigned_at(at, 1)) - 128) / 128;
        else if (bits == 16) value = static_cast<std::int16_t>(unsigned_at(at, 2)) / 32768.0;
        else value = static_cast<double>(static_cast<std::int32_t>(unsigned_at(at, 3) << 8) >> 8) / 8388608.0;
        out.samples[index] = static_cast<float>(value);
    }
    return out;
}

std::vector<std::byte> write_wav(std::span<const float> interleaved, std::int32_t rate, int channels, bool float32) {
    std::vector<std::byte> out;
    const auto put = [&](std::uint32_t value, int bytes) {
        for (int byte = 0; byte < bytes; ++byte) out.push_back(static_cast<std::byte>((value >> (8 * byte)) & 0xff));
    };
    const auto tag = [&](std::string_view text) {
        for (const char letter : text) out.push_back(static_cast<std::byte>(letter));
    };
    const std::uint32_t bytes_each = float32 ? 4 : 2, data = static_cast<std::uint32_t>(interleaved.size()) * bytes_each;
    const auto count = static_cast<std::uint32_t>(std::max(1, channels));
    tag("RIFF");
    put(36 + data, 4);
    tag("WAVE");
    tag("fmt ");
    put(16, 4);
    put(float32 ? 3 : 1, 2);  // IEEE float, or PCM
    put(count, 2);
    put(static_cast<std::uint32_t>(rate), 4);
    put(static_cast<std::uint32_t>(rate) * count * bytes_each, 4);
    put(count * bytes_each, 2);
    put(bytes_each * 8, 2);
    tag("data");
    put(data, 4);
    for (const float sample : interleaved) {
        if (float32) {
            put(std::bit_cast<std::uint32_t>(sample), 4);
        } else {
            const auto value = static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767.0f));
            put(static_cast<std::uint16_t>(value), 2);
        }
    }
    return out;
}

}  // namespace mlibs::signal
