// mlibs.http's WebSocket server held to a subset of the Autobahn test suite's cases (its sections
// 1–7 and 9, the numbers given with each), run in process: the suite's client frames written by
// hand, masked, and what the server's framing answers read back. The suite itself (wstest, a
// Python 2 program) is not run here; these are its cases' inputs and its expectations.
import std;
import mcpplibs.mtest;
import mlibs.http;

using namespace mcpplibs::mtest;
namespace http = mlibs::http;

namespace {

std::string frame(std::uint8_t first, std::string_view payload) {
    std::string out(1, static_cast<char>(first));
    if (payload.size() < 126) {
        out += static_cast<char>(0x80 | payload.size());
    } else if (payload.size() < 65536) {
        out += static_cast<char>(0x80 | 126);
        out += static_cast<char>(payload.size() >> 8);
        out += static_cast<char>(payload.size() & 0xff);
    } else {
        out += static_cast<char>(0x80 | 127);
        for (int shift = 56; shift >= 0; shift -= 8)
            out += static_cast<char>((static_cast<std::uint64_t>(payload.size()) >> shift) & 0xff);
    }
    const std::array<std::uint8_t, 4> mask{0x37, 0xfa, 0x21, 0x3d};
    for (const auto byte : mask)
        out += static_cast<char>(byte);
    for (std::size_t index = 0; index < payload.size(); ++index)
        out += static_cast<char>(static_cast<std::uint8_t>(payload[index]) ^ mask[index % 4]);
    return out;
}

std::string close_payload(std::uint16_t code, std::string_view reason = {}) {
    std::string out{static_cast<char>(code >> 8), static_cast<char>(code & 0xff)};
    out += reason;
    return out;
}

struct Frame {
    std::uint8_t opcode = 0;
    bool fin = true;
    std::string payload;
};

// The server's frames (unmasked) read back.
std::vector<Frame> frames_of(std::string_view bytes) {
    std::vector<Frame> out;
    std::size_t at = 0;
    while (at + 2 <= bytes.size()) {
        Frame one;
        one.fin = (static_cast<std::uint8_t>(bytes[at]) & 0x80) != 0;
        one.opcode = static_cast<std::uint8_t>(bytes[at]) & 0x0f;
        std::uint64_t length = static_cast<std::uint8_t>(bytes[at + 1]) & 0x7f;
        at += 2;
        const int extra = length == 126 ? 2 : length == 127 ? 8 : 0;
        if (extra) {
            length = 0;
            for (int index = 0; index < extra; ++index)
                length = (length << 8) | static_cast<std::uint8_t>(bytes[at + index]);
            at += extra;
        }
        if (at + length > bytes.size())
            break;
        one.payload = std::string(bytes.substr(at, length));
        at += length;
        out.push_back(std::move(one));
    }
    return out;
}

// What a server answers: the messages it took and the frames it wrote.
struct Answer {
    std::vector<http::Message> messages;
    std::vector<Frame> frames;
    std::uint16_t close = 0;  // the code of the close it wrote (0: none)
};

Answer serve(std::string_view sent, http::SocketLimits limits = {}, bool echo = true) {
    http::Framing server(http::Role::server, limits);
    Answer answer;
    static_cast<void>(server.feed(sent));
    while (auto message = server.next()) {
        if (echo)
            static_cast<void>(server.send(message->data, message->binary));
        answer.messages.push_back(std::move(*message));
    }
    answer.frames = frames_of(server.outgoing());
    for (const auto& one : answer.frames)
        if (one.opcode == 8 && one.payload.size() >= 2)
            answer.close =
                static_cast<std::uint16_t>((static_cast<std::uint8_t>(one.payload[0]) << 8) |
                                           static_cast<std::uint8_t>(one.payload[1]));
    return answer;
}

}  // namespace

static UTest framing{
    "http.autobahn", [] {
        "1.1, 1.2: text and binary of 0 to 65536 bytes echoed whole"_test = [] {
            for (const std::size_t size : {0, 125, 126, 127, 128, 65535, 65536}) {
                const auto text = serve(frame(0x81, std::string(size, '*')));
                expect(text.messages.size() == 1 && text.messages[0].data.size() == size &&
                       text.frames.size() == 1 && text.frames[0].opcode == 1 &&
                       text.frames[0].payload.size() == size)
                    << std::format("1.1 text of {}", size);
                const auto binary = serve(frame(0x82, std::string(size, '\xfe')));
                expect(binary.messages.size() == 1 && binary.messages[0].binary &&
                       binary.frames.size() == 1 && binary.frames[0].opcode == 2)
                    << std::format("1.2 binary of {}", size);
            }
        };

        "2.1–2.10: pings answered with their payloads, a pong ignored, a ping of 126 bytes a protocol error"_test =
            [] {
                for (const std::size_t size : {0, 1, 125}) {
                    const auto pong = serve(frame(0x89, std::string(size, 'p')));
                    expect(pong.frames.size() == 1 && pong.frames[0].opcode == 10 &&
                           pong.frames[0].payload.size() == size)
                        << std::format("2.x ping of {}", size);
                }
                expect(eq(serve(frame(0x89, std::string(126, 'p'))).close, std::uint16_t{1002}))
                    << "2.5";
                expect(serve(frame(0x8a, "unsolicited")).frames.empty()) << "2.7, 2.8";
                std::string ten;
                for (int index = 0; index < 10; ++index)
                    ten += frame(0x89, std::format("ping {}", index));
                const auto pongs = serve(ten);
                expect(eq(pongs.frames.size(), std::size_t{10}) &&
                       pongs.frames.back().payload == "ping 9")
                    << "2.10";
            };

        "3.1–3.7: a reserved bit set closes with 1002, after what came before it"_test = [] {
            for (const std::uint8_t bits : {0x40, 0x20, 0x10, 0x60, 0x50, 0x30, 0x70}) {
                const auto answer = serve(frame(0x81, "before") +
                                          frame(static_cast<std::uint8_t>(0x81 | bits), "x"));
                expect(answer.messages.size() == 1 && answer.close == 1002)
                    << std::format("rsv {:#x}", bits);
            }
        };

        "4.1, 4.2: reserved opcodes, data and control, close with 1002"_test = [] {
            for (const std::uint8_t opcode : {3, 4, 5, 6, 7, 11, 12, 13, 14, 15})
                expect(eq(serve(frame(static_cast<std::uint8_t>(0x80 | opcode), "x")).close,
                          std::uint16_t{1002}))
                    << std::format("opcode {}", opcode);
        };

        "5.1–5.20: fragments joined; control frames between them; broken sequences close with 1002"_test =
            [] {
                expect(eq(serve(frame(0x09, "pi") + frame(0x80, "ng")).close, std::uint16_t{1002}))
                    << "5.1 a ping in pieces";
                expect(eq(serve(frame(0x0a, "po") + frame(0x80, "ng")).close, std::uint16_t{1002}))
                    << "5.2 a pong in pieces";
                const auto two = serve(frame(0x01, "frag") + frame(0x80, "ment"));
                expect(two.messages.size() == 1 && two.messages[0].data == "fragment") << "5.3";
                const auto between =
                    serve(frame(0x01, "frag") + frame(0x89, "") + frame(0x80, "ment"));
                expect(between.messages.size() == 1 && between.frames.size() == 2 &&
                       between.frames[0].opcode == 10)
                    << "5.6 a ping between fragments, answered first";
                expect(eq(serve(frame(0x80, "x")).close, std::uint16_t{1002}))
                    << "5.9 a continuation of nothing";
                expect(eq(serve(frame(0x00, "x") + frame(0x80, "y")).close, std::uint16_t{1002}))
                    << "5.12";
                expect(eq(serve(frame(0x01, "a") + frame(0x81, "b")).close, std::uint16_t{1002}))
                    << "5.18 a new message before the last ended";
                std::string many = frame(0x01, "0");
                for (int index = 1; index < 99; ++index)
                    many += frame(0x00, std::to_string(index % 10));
                many += frame(0x80, "9");
                const auto hundred = serve(many);
                expect(hundred.messages.size() == 1 && hundred.messages[0].data.size() == 100)
                    << "5.19, 5.20 a message in 100";
            };

        "6.x: UTF-8 held whole and across fragments; invalid text closes with 1007"_test = [] {
            const std::string kosme = "\xce\xba\xe1\xbd\xb9\xcf\x83\xce\xbc\xce\xb5";
            expect(serve(frame(0x81, kosme)).close == 0) << "6.2";
            expect(serve(frame(0x01, kosme.substr(0, 3)) + frame(0x80, kosme.substr(3))).close == 0)
                << "6.2.3 split inside a code point";
            for (const std::string bad :
                 {std::string("\xce\xba\xe1\xbd\xb9\xcf\x83\xce\xbc\xce\xb5\xed\xa0\x80"),
                  std::string("\xc0\xaf"),          // 6.8 overlong
                  std::string("\xf4\x90\x80\x80"),  // 6.5 past U+10FFFF
                  std::string("\xed\xbf\xbf"),      // 6.19 a lone surrogate
                  std::string("\x80"),              // 6.6 a stray continuation
                  std::string("\xce")})             // 6.4 cut short
                expect(eq(serve(frame(0x81, bad)).close, std::uint16_t{1007})) << "invalid UTF-8";
            expect(
                eq(serve(frame(0x01, kosme) + frame(0x00, "\xed\xa0\x80") + frame(0x80, "x")).close,
                   std::uint16_t{1007}))
                << "6.4.1 failing in a middle fragment";
            expect(serve(frame(0x82, "\xff\xfe")).close == 0) << "binary is not text";
        };

        "7.x: closes answered with their code; codes a close may not carry, and a 1-byte payload, close with 1002"_test =
            [] {
                expect(eq(serve(frame(0x88, "")).close, std::uint16_t{0}))
                    << "7.3.1 an empty close answered empty";
                expect(eq(serve(frame(0x88, "\x03")).close, std::uint16_t{1002})) << "7.3.2";
                for (const std::uint16_t code :
                     {1000, 1001, 1002, 1003, 1007, 1008, 1009, 1010, 1011, 3000, 3999, 4000, 4999})
                    expect(eq(serve(frame(0x88, close_payload(code))).close, code))
                        << std::format("7.7 code {}", code);
                for (const std::uint16_t code :
                     {0, 999, 1004, 1005, 1006, 1016, 1100, 2000, 2999, 5000, 65535})
                    expect(eq(serve(frame(0x88, close_payload(code))).close, std::uint16_t{1002}))
                        << std::format("7.9 code {}", code);
                expect(eq(serve(frame(0x88, close_payload(1000, "\xce\xba\xed\xa0\x80"))).close,
                          std::uint16_t{1007}))
                    << "7.5.1 a reason that is not UTF-8";
                const auto after = serve(frame(0x88, close_payload(1000)) + frame(0x81, "late"));
                expect(after.messages.empty() && after.close == 1000)
                    << "7.1.x nothing read after a close";
            };

        "9.1, 9.2: messages of 1 and 4 MiB, whole and in 64 KiB fragments"_test = [] {
            for (const std::size_t size : {std::size_t{1} << 20, std::size_t{4} << 20}) {
                const auto whole = serve(frame(0x82, std::string(size, 'b')), {}, false);
                expect(whole.messages.size() == 1 && whole.messages[0].data.size() == size)
                    << std::format("whole {}", size);
                std::string pieces;
                const std::size_t piece = 64 * 1024;
                for (std::size_t at = 0; at < size; at += piece) {
                    const bool first = at == 0, last = at + piece >= size;
                    pieces +=
                        frame(static_cast<std::uint8_t>((last ? 0x80 : 0) | (first ? 0x01 : 0x00)),
                              std::string(std::min(piece, size - at), 't'));
                }
                const auto joined = serve(pieces, {}, false);
                expect(joined.messages.size() == 1 && joined.messages[0].data.size() == size)
                    << std::format("in pieces {}", size);
            }
        };
    }};
