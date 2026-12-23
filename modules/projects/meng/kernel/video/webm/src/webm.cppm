// meng.video.webm — WebM for meng.video: VP9 video and Opus sound in
// the container every browser plays, as an encoder plugin, and a decoder
// that reads such a file back (round trips, tools, tests).
//
//     auto webm = video::webm_encoder("intro.webm", {.quality = 24, .speed = 5});
//     std::array<video::Encoder*, 1> encoders{webm.get()};
//     auto done = video::encode(format, frames, track, encoders, out);
//
// Pictures go in as meng.video converts them (Y'CbCr 4:2:0, BT.709,
// limited range) and the file says so (VP9's colour space and range, WebM's
// Colour element: BT.709 matrix, primaries and transfer, broadcast range,
// chroma sited between its pixels). Frame i is stamped at ⌊i·den/num⌋ s in
// nanoseconds; the sound is Opus at 48 kHz in 20 ms packets, its encoder's
// look-ahead given as the track's codec delay and the last packet's padding
// as its discard padding, so a player hears exactly the samples that went in,
// from the first frame's time. The pictures are encoded in runs, several at
// once: the same video bytes on every platform and any number of threads
// (libvpx's portable C, a thread an encoder); Opus is floating point, so the
// sound is compared within a tolerance rather than to the bit.
export module meng.video.webm;

import std;
export import meng.video;

export namespace meng::video {

struct WebmOptions {
    int  quality = 24;           // VP9 at constant quality: its level, 0 (best, largest) … 63
    int  bitrate = 0;            // kb/s: a target (variable bit rate) instead of a quality; 0: none
    int  speed = 5;              // libvpx's cpu-used: 0 (slowest, smallest) … 9 (fastest)
    bool realtime = false;       // libvpx's real-time mode (with speed 5–9: the fastest encodes)
    bool lossless = false;       // every pixel of the Y'CbCr picture kept
    int  keyframes = 0;          // at most this many frames between key frames (0: libvpx's default)
    // How many threads encode the pictures (0: nine cores in ten): runs of them at once, each by a VP9 encoder of its own,
    // and in each the picture's columns. A run is a shot's (`Format::cuts`), of 128 frames at the most, and the columns are
    // the picture's: the bytes are the same however many.
    int  threads = 0;
    int  audio_bitrate = 128;    // Opus, kb/s
    // The sound alone (a `.weba`: what a page plays beside its own pictures): no VP9, no video track; the frames
    // given are not looked at, their samples are encoded.
    bool sound_only = false;
    // The WebM's track UIDs (mkvmuxer's are random unless given): fixed, so
    // the same video gives the same file.
    std::uint64_t video_uid = 1, audio_uid = 2;
};

// A WebM encoder: VP9 for the pictures, Opus for the sound track (when the
// format has one: 48 kHz, one or two channels).
[[nodiscard]] std::unique_ptr<Encoder> webm_encoder(std::string name = "video.webm", WebmOptions options = {});

// A WebM put together from chunks (D-54's fourth cache layer): runs of
// `frames` frames, each begun with a key frame and encoded on its own, kept
// in `directory` by their key — what their frames depend on, as the caller
// knows it (key(first, count)), with the format and the options. A chunk
// found there is copied and its frames are never drawn; the rest are drawn
// (draw(first, count, threads): a source of their frames, asked for from 0 in
// order, which may draw with `threads` threads — at_once shared among the
// chunks drawn, so a few changed chunks are drawn with all of them), encoded
// and kept. The file is the same whichever chunks were found.
struct ChunkPlan {
    std::int64_t          frames = 120;  // a chunk's: 2 s at 60 fps
    std::filesystem::path directory;
    std::function<std::uint64_t(std::int64_t first, std::int64_t count)> key;
    std::function<std::expected<std::unique_ptr<FrameSource>, std::string>(std::int64_t first, std::int64_t count, int threads)> draw;
    // Chunks drawn and encoded at the same time, each by its own VP9 encoder
    // (draw() is then called from that many threads): the same bytes however
    // many.
    int at_once = 1;
};
struct Chunked {
    std::int64_t chunks = 0, reused = 0;  // reused: found in the directory
    std::int64_t drawn = 0;               // frames drawn and encoded
    Written      file;
};
[[nodiscard]] std::expected<Chunked, std::string> encode_webm_chunked(const Format& format, std::span<const float> track, const ChunkPlan& plan,
                                                                      Output& out, std::string name = "video.webm", WebmOptions options = {});

// A WebM file read back: its pictures (VP9, 8-bit 4:2:0), each one's time,
// and its sound (Opus, interleaved, the codec delay and the discard padding
// taken off: the samples that went in). A file of sound alone has no pictures.
struct DecodedWebm {
    std::int32_t              width = 0, height = 0;
    std::vector<Yuv420>       frames;
    std::vector<std::int64_t> frame_ns;
    std::int32_t              rate = 0, channels = 0;
    std::vector<float>        samples;
    std::int64_t              duration_ns = 0;
    std::string               video_codec, audio_codec;
    bool                      bt709 = false, limited_range = false;  // what the Colour element says
};
// What of a file is read back, for a film longer than its frames fit in memory: the pictures handed on one by one as
// they are decoded (`each`; false: enough) instead of kept, from the last whole picture at or before `from_ns`; and
// whether the sound is.
struct WebmReading {
    std::function<bool(Yuv420&& picture, std::int64_t at_ns)> each;
    std::int64_t from_ns = 0;
    bool         sound = true;
};
[[nodiscard]] std::expected<DecodedWebm, std::string> decode_webm(std::span<const std::byte> file, const WebmReading& reading = {});
// A recording to lay under a film (soundtrack's SoundReader): a WAV, or the sound of a WebM (Opus).
[[nodiscard]] std::expected<Heard, std::string> read_sound(const std::filesystem::path& file);
// What a file says of itself, nothing decoded: its size, its codecs, its length, its sound's rate and channels, and
// how many pictures it holds.
struct WebmFacts {
    std::int32_t width = 0, height = 0, rate = 0, channels = 0;
    std::int64_t frames = 0, duration_ns = 0;
    std::string  video_codec, audio_codec;
};
[[nodiscard]] std::expected<WebmFacts, std::string> webm_facts(std::span<const std::byte> file);

}  // namespace meng::video
