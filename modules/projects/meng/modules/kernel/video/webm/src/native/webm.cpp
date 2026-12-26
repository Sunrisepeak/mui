// The WebM encoder and decoder over libvpx, libopus and libwebm (imported as
// modules through mwrap, here only: D-83).
module meng.video.webm;

import std;
import mlibs.hash;
import meng.video;
import mcpplibs.mwrap.libvpx;
import mcpplibs.mwrap.opus;

namespace meng::video {

namespace {

namespace vm = mcpplibs::mwrap::libvpx::macros;
namespace vpx = mcpplibs::mwrap::libvpx;
namespace om = mcpplibs::mwrap::opus::macros;

constexpr std::int32_t opus_rate = 48000;
constexpr std::int32_t opus_frame = 960;  // 20 ms
constexpr std::int64_t ns = 1'000'000'000;

// mkvmuxer writes through this: an meng.video File (seekable: the sizes,
// cues and duration are written last).
class Writer final : public mkvmuxer::IMkvWriter {
public:
    explicit Writer(File& file) : file_(file) {}
    mkvmuxer::int32 Write(const void* buf, mkvmuxer::uint32 len) override {
        return file_.write(std::span(static_cast<const std::byte*>(buf), len)) ? 0 : -1;
    }
    mkvmuxer::int64 Position() const override { return file_.position(); }
    mkvmuxer::int32 Position(mkvmuxer::int64 position) override { return file_.seek(position) ? 0 : -1; }
    bool Seekable() const override { return true; }
    void ElementStartNotify(mkvmuxer::uint64, mkvmuxer::int64) override {}

private:
    File& file_;
};

struct Packet {
    std::vector<unsigned char> data;
    std::uint64_t              time = 0;  // ns
    bool                       key = false, audio = false;
    std::uint64_t              discard = 0;  // ns of padding at its end (the last sound packet)
    std::int64_t               pts = 0;      // a picture's frame
};

std::array<unsigned char, 19> opus_head(std::int32_t channels, std::int32_t pre_skip) {
    return {'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, static_cast<unsigned char>(channels), static_cast<unsigned char>(pre_skip & 0xff),
            static_cast<unsigned char>(pre_skip >> 8), opus_rate & 0xff, (opus_rate >> 8) & 0xff, (opus_rate >> 16) & 0xff, 0, 0, 0, 0};
}

// The columns a picture is cut into (as a power of two), each coded without the others, by a thread of its own where there
// is one: as many as VP9 lets a picture of this width have, 256 pixels being the least. The bytes are the picture's, not the
// threads' (libvpx's own test holds one thread and several to the same).
int columns_of(std::int32_t width) noexcept { return std::clamp(static_cast<int>(std::bit_width(static_cast<std::uint32_t>(width) / 256u)) - 1, 0, 6); }

// A run of pictures encoded on its own: the first a key frame, so that the run decodes on its own.
class Run {
public:
    // `threads`: of its encoder's own.
    static std::expected<std::unique_ptr<Run>, std::string> open(const Format& format, const WebmOptions& options, int threads) {
        std::unique_ptr<Run> made(new Run(format));
        vpx_codec_enc_cfg_t cfg;
        if (vpx_codec_enc_config_default(vpx_codec_vp9_cx(), &cfg, 0) != VPX_CODEC_OK) return std::unexpected("libvpx: no VP9 encoder");
        cfg.g_w = static_cast<unsigned>(format.width);
        cfg.g_h = static_cast<unsigned>(format.height);
        cfg.g_timebase = {static_cast<int>(format.timing.fps.den), static_cast<int>(format.timing.fps.num)};
        cfg.g_threads = static_cast<unsigned>(threads);
        if (options.realtime) cfg.g_lag_in_frames = 0;
        if (options.bitrate > 0) {
            cfg.rc_end_usage = VPX_VBR;
            cfg.rc_target_bitrate = static_cast<unsigned>(options.bitrate);
        } else cfg.rc_end_usage = VPX_Q;
        if (options.keyframes > 0) cfg.kf_max_dist = static_cast<unsigned>(options.keyframes);
        vpx_codec_ctx_t& vpx = made->vpx_;
        if (vm::vpx_codec_enc_init(&vpx, vpx_codec_vp9_cx(), &cfg, 0) != VPX_CODEC_OK) return std::unexpected(std::format("libvpx: {}", vpx_codec_error(&vpx)));
        made->open_ = true;
        vpx::vpx_codec_control_VP8E_SET_CPUUSED(&vpx, VP8E_SET_CPUUSED, std::clamp(options.speed, 0, 9));
        if (options.bitrate <= 0) vpx::vpx_codec_control_VP8E_SET_CQ_LEVEL(&vpx, VP8E_SET_CQ_LEVEL, static_cast<unsigned>(std::clamp(options.quality, 0, 63)));
        vpx::vpx_codec_control_VP9E_SET_COLOR_SPACE(&vpx, VP9E_SET_COLOR_SPACE, VPX_CS_BT_709);
        vpx::vpx_codec_control_VP9E_SET_COLOR_RANGE(&vpx, VP9E_SET_COLOR_RANGE, static_cast<int>(VPX_CR_STUDIO_RANGE));
        vpx::vpx_codec_control_VP9E_SET_TILE_COLUMNS(&vpx, VP9E_SET_TILE_COLUMNS, columns_of(format.width));
        if (options.lossless) vpx::vpx_codec_control_VP9E_SET_LOSSLESS(&vpx, VP9E_SET_LOSSLESS, 1u);
        made->deadline_ = options.realtime ? vm::VPX_DL_REALTIME : vm::VPX_DL_GOOD_QUALITY;
        return made;
    }
    ~Run() {
        if (open_) vpx_codec_destroy(&vpx_);
    }
    Run(const Run&) = delete;
    Run& operator=(const Run&) = delete;

    std::expected<void, std::string> picture(std::int64_t index, Yuv420& picture) {
        vpx_image_t img;
        vpx_img_wrap(&img, VPX_IMG_FMT_I420, static_cast<unsigned>(format_.width), static_cast<unsigned>(format_.height), 1, picture.y.data());
        img.planes[vm::VPX_PLANE_Y] = picture.y.data();
        img.planes[vm::VPX_PLANE_U] = picture.u.data();
        img.planes[vm::VPX_PLANE_V] = picture.v.data();
        img.stride[vm::VPX_PLANE_Y] = format_.width;
        img.stride[vm::VPX_PLANE_U] = img.stride[vm::VPX_PLANE_V] = picture.chroma_width();
        img.cs = VPX_CS_BT_709;
        img.range = VPX_CR_STUDIO_RANGE;
        if (vpx_codec_encode(&vpx_, &img, index, 1, packets_.empty() && !begun_ ? vm::VPX_EFLAG_FORCE_KF : 0, deadline_) != VPX_CODEC_OK)
            return std::unexpected(std::format("libvpx: {}", vpx_codec_error(&vpx_)));
        begun_ = true;
        drain();
        return {};
    }
    // Its packets, what libvpx's look-ahead still held among them.
    std::expected<std::vector<Packet>, std::string> finish() {
        for (std::size_t before = std::numeric_limits<std::size_t>::max(); before != packets_.size();) {
            before = packets_.size();
            if (vpx_codec_encode(&vpx_, nullptr, -1, 1, 0, deadline_) != VPX_CODEC_OK) return std::unexpected(std::format("libvpx: {}", vpx_codec_error(&vpx_)));
            drain();
        }
        return std::move(packets_);
    }

private:
    explicit Run(const Format& format) : format_(format) {}
    void drain() {
        vpx_codec_iter_t it = nullptr;
        while (const vpx_codec_cx_pkt_t* p = vpx_codec_get_cx_data(&vpx_, &it)) {
            if (p->kind != VPX_CODEC_CX_FRAME_PKT) continue;
            const auto* b = static_cast<const unsigned char*>(p->data.frame.buf);
            packets_.push_back({{b, b + p->data.frame.sz}, static_cast<std::uint64_t>(format_.timing.time_of(p->data.frame.pts, ns)),
                                (p->data.frame.flags & vm::VPX_FRAME_IS_KEY) != 0, false, 0, static_cast<std::int64_t>(p->data.frame.pts)});
        }
    }

    Format              format_;
    vpx_codec_ctx_t     vpx_{};
    bool                open_ = false, begun_ = false;
    vpx_enc_deadline_t  deadline_ = 0;
    std::vector<Packet> packets_;
};

// A film's pictures in runs, several encoded at once, each by a thread of its own: which pictures are a run's is the
// film's to say — its cuts, and so many frames —, so the packets are the same however many are encoded at once.
class Runs {
public:
    Runs(const Format& format, const WebmOptions& options) : format_(format), options_(options) {
        const auto cores = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
        const int threads = options.threads > 0 ? options.threads : std::max(1, cores * 9 / 10);
        of_each_ = std::min(threads, 1 << columns_of(format.width));
        at_once_ = static_cast<std::size_t>(std::max(1, threads / of_each_));
        // Pictures wait for their run's encoder, no more of them than a gigabyte.
        const std::size_t bytes = static_cast<std::size_t>(format.width) * static_cast<std::size_t>(format.height) * 3 / 2;
        room_ = std::clamp<std::size_t>((std::size_t{1} << 30) / std::max<std::size_t>(bytes, 1), 2, at_once_ * most_run);
        longest_ = options.keyframes > 0 ? std::max<std::int64_t>(options.keyframes, most_run / options.keyframes * options.keyframes) : most_run;
    }
    ~Runs() {
        {
            const std::scoped_lock lock(mutex_);
            given_up_ = true;
        }
        changed_.notify_all();
    }

    std::expected<void, std::string> picture(std::int64_t index, const mlibs::image::View& pixels) {
        if (runs_.empty() || begins(index)) {
            if (!runs_.empty()) end();
            // Opened here, one after another: libvpx makes its tables once, with the first.
            auto opened = Run::open(format_, options_, of_each_);
            if (!opened) return std::unexpected(opened.error());
            first_ = index;
            Taken& run = *runs_.emplace_back(std::make_unique<Taken>());
            run.vp9 = std::move(*opened);
            if (at_once_ > 1) {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [&] { return busy_ < at_once_; });
                ++busy_;
                run.worker = std::jthread([this, &run] { encode(run); });
            }
        }
        Taken& run = *runs_.back();
        if (at_once_ == 1) {
            to_yuv420(pixels, picture_);
            return run.vp9->picture(index, picture_);
        }
        Yuv420 picture;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [&] { return waiting_ < room_ || run.failure; });
            if (run.failure) return std::unexpected(*run.failure);
            if (!spare_.empty()) picture = std::move(spare_.back()), spare_.pop_back();
        }
        to_yuv420(pixels, picture);
        {
            const std::scoped_lock lock(mutex_);
            run.waiting.emplace_back(index, std::move(picture)), ++waiting_;
        }
        changed_.notify_all();
        return {};
    }
    // Every run's packets, in order.
    std::expected<std::vector<Packet>, std::string> finish() {
        std::vector<Packet> out;
        if (runs_.empty()) return out;
        end();
        for (const std::unique_ptr<Taken>& run : runs_) {
            if (run->worker.joinable()) run->worker.join();
            if (run->failure) return std::unexpected(*run->failure);
            std::ranges::move(run->packets, std::back_inserter(out));
        }
        runs_.clear();
        return out;
    }

private:
    // A run is a shot's, of as many frames as libvpx would go without a key frame at the most; one shorter than half a second
    // goes on into the next shot.
    static constexpr std::int64_t most_run = 128, least_run = 12;
    struct Taken {
        std::unique_ptr<Run>                          vp9;
        std::deque<std::pair<std::int64_t, Yuv420>>   waiting;
        bool                                          whole = false;  // its last picture is among them
        std::vector<Packet>                           packets;
        std::optional<std::string>                    failure;
        std::jthread                                  worker;
    };
    [[nodiscard]] bool begins(std::int64_t index) const noexcept {
        const std::int64_t gone = index - first_;
        return gone >= longest_ || (gone >= least_run && std::ranges::binary_search(format_.cuts, index));
    }
    void end() {
        Taken& run = *runs_.back();
        if (at_once_ == 1) {
            take(run, run.vp9->finish());
            return;
        }
        {
            const std::scoped_lock lock(mutex_);
            run.whole = true;
        }
        changed_.notify_all();
    }
    static void take(Taken& run, std::expected<std::vector<Packet>, std::string> packets) {
        if (packets) run.packets = std::move(*packets);
        else run.failure = std::move(packets.error());
        run.vp9.reset();
    }
    void encode(Taken& run) {
        std::optional<std::string> failure;
        while (!failure) {
            std::pair<std::int64_t, Yuv420> next;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [&] { return !run.waiting.empty() || run.whole || given_up_; });
                if (given_up_) return;
                if (run.waiting.empty()) break;
                next = std::move(run.waiting.front()), run.waiting.pop_front();
            }
            if (auto done = run.vp9->picture(next.first, next.second); !done) failure = done.error();
            {
                const std::scoped_lock lock(mutex_);
                spare_.push_back(std::move(next.second)), --waiting_;
            }
            changed_.notify_all();
        }
        auto packets = failure ? std::expected<std::vector<Packet>, std::string>(std::unexpected(std::move(*failure))) : run.vp9->finish();
        {
            const std::scoped_lock lock(mutex_);
            waiting_ -= run.waiting.size(), run.waiting.clear();
            take(run, std::move(packets));
            --busy_;
        }
        changed_.notify_all();
    }

    Format                              format_;
    WebmOptions                         options_;
    int                                 of_each_ = 1;  // threads, of a run's encoder
    std::size_t                         at_once_ = 1, room_ = 2;
    std::int64_t                        longest_ = most_run, first_ = 0;
    Yuv420                              picture_;
    std::mutex                          mutex_;
    std::condition_variable             changed_;
    std::size_t                         busy_ = 0, waiting_ = 0;  // runs being encoded, pictures not yet taken
    bool                                given_up_ = false;
    std::vector<Yuv420>                 spare_;  // the room of pictures taken
    std::vector<std::unique_ptr<Taken>> runs_;   // last: their threads end before what they use
};

class WebmEncoder final : public Encoder {
public:
    WebmEncoder(std::string name, WebmOptions options) : name_(std::move(name)), options_(options) {}
    ~WebmEncoder() override { release(); }
    std::string_view name() const noexcept override { return "webm"; }

    std::expected<void, std::string> begin(const Format& format, Output& out) override {
        format_ = format;
        out_ = &out;
        if (format.channels > 0 && (format.timing.rate != opus_rate || format.channels > 2))
            return std::unexpected(std::format("Opus takes 48 kHz mono or stereo sound, not {} Hz × {}", format.timing.rate, format.channels));
        if (options_.sound_only && format.channels <= 0) return std::unexpected("the sound alone, of a video without a sound track");
        runs_.reset();
        if (!options_.sound_only) runs_ = std::make_unique<Runs>(format, options_);
        if (format.channels > 0) {
            int error = 0;
            opus_ = opus_encoder_create(opus_rate, format.channels, om::OPUS_APPLICATION_AUDIO, &error);
            if (!opus_ || error != om::OPUS_OK) return std::unexpected(std::format("libopus: {}", opus_strerror(error)));
            opus_encoder_ctl(opus_, om::OPUS_SET_BITRATE(options_.audio_bitrate * 1000));
            opus_int32 lookahead = 0;
            opus_encoder_ctl(opus_, om::OPUS_GET_LOOKAHEAD(&lookahead));
            pre_skip_ = lookahead;
        }
        packets_.clear();
        pending_.clear();
        sound_packets_ = 0;
        samples_in_ = 0;
        return {};
    }

    std::expected<void, std::string> frame(std::int64_t index, const mlibs::image::View& pixels, std::span<const float> samples) override {
        if (options_.sound_only) return sound(samples);
        if (pixels.width != format_.width || pixels.height != format_.height)
            return std::unexpected(std::format("a frame of {} × {} in a video of {} × {}", pixels.width, pixels.height, format_.width, format_.height));
        if (auto taken = runs_->picture(index, pixels); !taken) return taken;
        return sound(samples);
    }

    // Pictures encoded already (a chunk's): as they were, at the format's times.
    void pictures(std::vector<Packet> encoded) {
        for (Packet& p : encoded) {
            p.time = static_cast<std::uint64_t>(format_.timing.time_of(p.pts, ns));
            packets_.push_back(std::move(p));
        }
    }
    std::expected<void, std::string> sound(std::span<const float> samples) {
        if (!opus_) return {};
        pending_.insert(pending_.end(), samples.begin(), samples.end());
        samples_in_ += static_cast<std::int64_t>(samples.size()) / format_.channels;
        return encode_sound(false);
    }

    std::expected<void, std::string> finish() override {
        if (runs_) {
            auto encoded = runs_->finish();
            if (!encoded) return std::unexpected(encoded.error());
            std::ranges::move(*encoded, std::back_inserter(packets_));
        }
        if (opus_) {
            // The look-ahead's worth of silence pushes the last samples out; the
            // last packet is filled to its 20 ms, and says how much of it to drop.
            pending_.insert(pending_.end(), static_cast<std::size_t>(pre_skip_ * format_.channels), 0.0f);
            const auto per = static_cast<std::size_t>(opus_frame * format_.channels);
            const std::size_t fill = (per - pending_.size() % per) % per;
            pending_.insert(pending_.end(), fill, 0.0f);
            if (auto r = encode_sound(true); !r) return r;
            if (!packets_.empty())
                for (auto it = packets_.rbegin(); it != packets_.rend(); ++it)
                    if (it->audio) {
                        it->discard = static_cast<std::uint64_t>(fill / static_cast<std::size_t>(format_.channels)) * ns / opus_rate;
                        break;
                    }
        }
        return write();
    }

private:
    std::expected<void, std::string> encode_sound(bool all) {
        const auto per = static_cast<std::size_t>(opus_frame * format_.channels);
        std::array<unsigned char, 4000> buffer{};
        std::size_t at = 0;
        while (pending_.size() - at >= per) {
            const opus_int32 n = opus_encode_float(opus_, pending_.data() + at, opus_frame, buffer.data(), static_cast<opus_int32>(buffer.size()));
            if (n < 0) return std::unexpected(std::format("libopus: {}", opus_strerror(n)));
            packets_.push_back({{buffer.begin(), buffer.begin() + n}, static_cast<std::uint64_t>(sound_packets_) * opus_frame * ns / opus_rate, true, true, 0});
            ++sound_packets_;
            at += per;
        }
        pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(at));
        if (all && !pending_.empty()) return std::unexpected("libopus: samples left over");
        return {};
    }

    std::expected<void, std::string> write() {
        auto file = out_->create(name_);
        if (!file) return std::unexpected(file.error());
        Writer writer(**file);
        mkvmuxer::Segment segment;
        if (!segment.Init(&writer)) return std::unexpected("libwebm: cannot start the file");
        segment.set_mode(mkvmuxer::Segment::kFile);
        segment.OutputCues(true);
        segment.GetSegmentInfo()->set_writing_app("openmui.video");
        mkvmuxer::uint64 video = 0;
        if (!options_.sound_only) {
            video = segment.AddVideoTrack(format_.width, format_.height, 1);
            auto* v = static_cast<mkvmuxer::VideoTrack*>(segment.GetTrackByNumber(video));
            if (!v) return std::unexpected("libwebm: no video track");
            v->set_codec_id(mkvmuxer::Tracks::kVp9CodecId);
            v->set_uid(options_.video_uid);
            v->set_frame_rate(format_.timing.fps.fps());
            mkvmuxer::Colour colour;
            colour.set_matrix_coefficients(mkvmuxer::Colour::kBt709);
            colour.set_range(mkvmuxer::Colour::kBroadcastRange);
            colour.set_transfer_characteristics(mkvmuxer::Colour::kIturBt709Tc);
            colour.set_primaries(mkvmuxer::Colour::kIturBt709P);
            colour.set_chroma_siting_horz(mkvmuxer::Colour::kHalfCsh);  // between its pixels: each 2 × 2 block's mean
            colour.set_chroma_siting_vert(mkvmuxer::Colour::kHalfCsv);
            v->SetColour(colour);
            segment.CuesTrack(video);
        }
        mkvmuxer::uint64 audio = 0;
        if (opus_) {
            audio = segment.AddAudioTrack(opus_rate, format_.channels, 2);
            auto* a = static_cast<mkvmuxer::AudioTrack*>(segment.GetTrackByNumber(audio));
            if (!a) return std::unexpected("libwebm: no audio track");
            a->set_codec_id(mkvmuxer::Tracks::kOpusCodecId);
            a->set_uid(options_.audio_uid);
            const auto head = opus_head(format_.channels, pre_skip_);
            a->SetCodecPrivate(head.data(), head.size());
            a->set_codec_delay(static_cast<std::uint64_t>(pre_skip_) * ns / opus_rate);
            a->set_seek_pre_roll(80'000'000);
            if (options_.sound_only) segment.CuesTrack(audio);  // a player seeks in the sound by its cues
        }
        // In time order (the sound before a picture at the same time).
        std::ranges::stable_sort(packets_, [](const Packet& a, const Packet& b) { return a.time != b.time ? a.time < b.time : a.audio > b.audio; });
        for (const Packet& p : packets_) {
            mkvmuxer::Frame f;
            if (!f.Init(p.data.data(), p.data.size())) return std::unexpected("libwebm: a frame");
            f.set_track_number(p.audio ? audio : video);
            f.set_timestamp(p.time);
            f.set_is_key(p.key);
            if (p.discard) f.set_discard_padding(static_cast<std::int64_t>(p.discard));
            if (!segment.AddGenericFrame(&f)) return std::unexpected("libwebm: cannot add a frame");
        }
        segment.set_duration(format_.seconds() * 1000.0);  // in the segment's timecode scale: milliseconds
        if (!segment.Finalize()) return std::unexpected("libwebm: cannot finish the file");
        release();
        return out_->close(*file);
    }

    void release() {
        runs_.reset();
        if (opus_) opus_encoder_destroy(opus_);
        opus_ = nullptr;
    }

    std::string         name_;
    WebmOptions         options_;
    Format              format_;
    Output*             out_ = nullptr;
    std::unique_ptr<Runs> runs_;
    OpusEncoder*        opus_ = nullptr;
    std::int32_t        pre_skip_ = 0;
    std::vector<float>  pending_;
    std::int64_t        sound_packets_ = 0, samples_in_ = 0;
    std::vector<Packet> packets_;
};

// A chunk's pictures in its file: "omui-vp9-chunk 1", then a packet a line's
// worth of header (its frame, whether a key frame, its size) and its bytes.
std::vector<char> chunk_bytes(std::span<const Packet> packets) {
    std::string head = std::format("omui-vp9-chunk 1 {}\n", packets.size());
    std::vector<char> out(head.begin(), head.end());
    for (const Packet& p : packets) {
        const std::string h = std::format("{} {} {}\n", p.pts, p.key ? 1 : 0, p.data.size());
        out.insert(out.end(), h.begin(), h.end());
        out.insert(out.end(), p.data.begin(), p.data.end());
    }
    return out;
}

std::optional<std::vector<Packet>> read_chunk(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string magic, version;
    std::size_t count = 0;
    if (!(in >> magic >> version >> count) || magic != "omui-vp9-chunk" || version != "1" || in.get() != '\n') return std::nullopt;
    std::vector<Packet> out(count);
    for (Packet& p : out) {
        int key = 0;
        std::size_t size = 0;
        if (!(in >> p.pts >> key >> size) || in.get() != '\n') return std::nullopt;
        p.key = key != 0;
        p.data.resize(size);
        if (!in.read(reinterpret_cast<char*>(p.data.data()), static_cast<std::streamsize>(size))) return std::nullopt;
    }
    return out;
}

class Reader final : public mkvparser::IMkvReader {
public:
    explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}
    int Read(long long pos, long len, unsigned char* buf) override {
        if (pos < 0 || len < 0 || static_cast<std::size_t>(pos + len) > bytes_.size()) return -1;
        std::memcpy(buf, bytes_.data() + pos, static_cast<std::size_t>(len));
        return 0;
    }
    int Length(long long* total, long long* available) override {
        if (total) *total = static_cast<long long>(bytes_.size());
        if (available) *available = static_cast<long long>(bytes_.size());
        return 0;
    }

private:
    std::span<const std::byte> bytes_;
};

}  // namespace

std::unique_ptr<Encoder> webm_encoder(std::string name, WebmOptions options) { return std::make_unique<WebmEncoder>(std::move(name), options); }

std::expected<Chunked, std::string> encode_webm_chunked(const Format& format, std::span<const float> track, const ChunkPlan& plan, Output& out,
                                                        std::string name, WebmOptions options) {
    if (format.width <= 0 || format.height <= 0 || format.frames <= 0 || !format.timing.valid()) return std::unexpected("a video has a size, a frame rate and frames");
    if (plan.frames <= 0 || !plan.key || !plan.draw) return std::unexpected("a chunk plan has a length, a key and a way to draw");
    // What a chunk's bytes depend on besides its frames: the format and the options.
    const std::uint64_t settings = mlibs::hash::fnv1a(std::format("{}x{} {}/{} q{} b{} s{} r{} l{} k{} chunk{}", format.width, format.height, format.timing.fps.num, format.timing.fps.den,
                                    options.quality, options.bitrate, options.speed, options.realtime, options.lossless, options.keyframes, plan.frames));
    std::error_code ec;
    if (!plan.directory.empty()) std::filesystem::create_directories(plan.directory, ec);
    // The chunks, and which are found.
    struct Chunk {
        std::int64_t                      first = 0, count = 0;
        std::filesystem::path             file;
        std::optional<std::vector<Packet>> pictures;
    };
    std::vector<Chunk> chunks;
    for (std::int64_t first = 0; first < format.frames; first += plan.frames) {
        Chunk c{first, std::min(plan.frames, format.frames - first), {}, std::nullopt};
        const std::uint64_t key = plan.key(c.first, c.count) ^ (settings * 0x9e3779b97f4a7c15ull);
        if (!plan.directory.empty()) {
            c.file = plan.directory / std::format("{:016x}.vp9chunk", key);
            // Found: as many pictures as frames, the first a key frame at the chunk's first.
            if (auto kept = read_chunk(c.file); kept && static_cast<std::int64_t>(kept->size()) == c.count && kept->front().key && kept->front().pts == c.first)
                c.pictures = std::move(*kept);
        }
        chunks.push_back(std::move(c));
    }
    Chunked done;
    done.chunks = static_cast<std::int64_t>(chunks.size());
    // The rest drawn and encoded, `at_once` at a time, each by a VP9 encoder of its own.
    std::vector<std::size_t> todo;
    for (std::size_t c = 0; c < chunks.size(); ++c)
        if (!chunks[c].pictures) todo.push_back(c);
        else ++done.reused;
    const auto drawing = std::min<std::size_t>(todo.size(), static_cast<std::size_t>(std::max(1, plan.at_once)));
    const int share = drawing == 0 ? 1 : std::max(1, plan.at_once / static_cast<int>(drawing));
    std::atomic<std::size_t> next{0};
    std::mutex failing;
    std::string failure;
    auto work = [&] {
        for (std::size_t t = next++; t < todo.size(); t = next++) {
            Chunk& c = chunks[todo[t]];
            auto fail = [&](std::string why) {
                std::scoped_lock g(failing);
                if (failure.empty()) failure = std::move(why);
            };
            {
                std::scoped_lock g(failing);
                if (!failure.empty()) return;
            }
            auto source = plan.draw(c.first, c.count, share);
            if (!source) return fail(std::format("frames {}–{}: {}", c.first, c.first + c.count - 1, source.error()));
            auto vp9 = [&] {
                const std::scoped_lock lock(failing);  // one after another: libvpx makes its tables once, with the first
                return Run::open(format, options, 1);
            }();
            if (!vp9) return fail(vp9.error());
            Yuv420 picture;
            for (std::int64_t k = 0; k < c.count; ++k) {
                auto pixels = (*source)->frame(k);
                if (!pixels) return fail(std::format("frame {}: {}", c.first + k, pixels.error()));
                if (pixels->width != format.width || pixels->height != format.height)
                    return fail(std::format("frame {}: {} × {} in a video of {} × {}", c.first + k, pixels->width, pixels->height, format.width, format.height));
                to_yuv420(*pixels, picture);
                if (auto r = (*vp9)->picture(c.first + k, picture); !r) return fail(std::format("frame {}: {}", c.first + k, r.error()));
            }
            auto pictures = (*vp9)->finish();
            if (!pictures) return fail(pictures.error());
            if (!c.file.empty()) {
                const auto bytes = chunk_bytes(*pictures);
                const auto part = std::filesystem::path(c.file).concat(".part");
                { std::ofstream(part, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size())); }
                std::error_code e;
                std::filesystem::rename(part, c.file, e);  // whole or not at all
            }
            c.pictures = std::move(*pictures);
        }
    };
    {
        std::vector<std::jthread> workers;
        for (std::size_t w = 1; w < drawing; ++w) workers.emplace_back(work);
        if (!todo.empty()) work();
    }
    if (!failure.empty()) return std::unexpected(failure);
    for (const std::size_t c : todo) done.drawn += chunks[c].count;
    // Put together in order: each chunk's pictures, the sound of its frames.
    WebmEncoder enc(std::move(name), options);
    if (auto r = enc.begin(format, out); !r) return std::unexpected(r.error());
    const auto channels = static_cast<std::size_t>(std::max(0, format.channels));
    std::vector<float> silence;
    auto samples_of = [&](std::int64_t i) {
        const auto first = static_cast<std::size_t>(format.timing.sample_of(i)) * channels;
        const auto count = static_cast<std::size_t>(format.timing.samples_in(i)) * channels;
        if (channels == 0) return std::span<const float>{};
        if (first + count <= track.size()) return track.subspan(first, count);
        silence.assign(count, 0.0f);
        if (first < track.size()) std::ranges::copy(track.subspan(first), silence.begin());
        return std::span<const float>(silence);
    };
    for (Chunk& c : chunks) {
        enc.pictures(std::move(*c.pictures));
        for (std::int64_t i = c.first; i < c.first + c.count; ++i)
            if (auto r = enc.sound(samples_of(i)); !r) return std::unexpected(r.error());
    }
    if (auto r = enc.finish(); !r) return std::unexpected(r.error());
    if (!out.written().empty()) done.file = out.written().back();
    return done;
}

namespace {

// A file's parts found: its segment (which reads through `reader`), its first picture track and its first sound track.
struct Opened {
    std::unique_ptr<mkvparser::Segment> segment;
    const mkvparser::VideoTrack*        video = nullptr;
    const mkvparser::AudioTrack*        audio = nullptr;
};
std::expected<Opened, std::string> open_webm(Reader& reader) {
    long long pos = 0;
    mkvparser::EBMLHeader header;
    if (header.Parse(&reader, pos) != 0) return std::unexpected("not a WebM file (no EBML header)");
    mkvparser::Segment* raw = nullptr;
    if (mkvparser::Segment::CreateInstance(&reader, pos, raw) != 0 || !raw) return std::unexpected("not a WebM file (no segment)");
    Opened out{.segment = std::unique_ptr<mkvparser::Segment>(raw)};
    if (out.segment->Load() < 0) return std::unexpected("the WebM file does not load");
    const mkvparser::Tracks* tracks = out.segment->GetTracks();
    for (unsigned long i = 0; tracks && i < tracks->GetTracksCount(); ++i) {
        const mkvparser::Track* t = tracks->GetTrackByIndex(i);
        if (t && t->GetType() == mkvparser::Track::kVideo && !out.video) out.video = static_cast<const mkvparser::VideoTrack*>(t);
        if (t && t->GetType() == mkvparser::Track::kAudio && !out.audio) out.audio = static_cast<const mkvparser::AudioTrack*>(t);
    }
    // A file of sound alone (a .weba) has no pictures to read: its sound is.
    if (!out.video && !out.audio) return std::unexpected("the WebM file has neither a video track nor a sound track");
    return out;
}

// Each block of the picture track, in the file's order: `each(block, its time, its cluster)`, until it says enough.
template <class Each>
void each_picture(const Opened& opened, Each each) {
    for (const mkvparser::Cluster* c = opened.segment->GetFirst(); c && !c->EOS(); c = opened.segment->GetNext(c)) {
        const mkvparser::BlockEntry* e = nullptr;
        if (c->GetFirst(e) != 0) return;
        while (e && !e->EOS()) {
            const mkvparser::Block* b = e->GetBlock();
            if (b->GetTrackNumber() == opened.video->GetNumber() && !each(*b, b->GetTime(c))) return;
            if (c->GetNext(e, e) != 0) return;
        }
    }
}

}  // namespace

std::expected<WebmFacts, std::string> webm_facts(std::span<const std::byte> file) {
    Reader reader(file);
    auto opened = open_webm(reader);
    if (!opened) return std::unexpected(opened.error());
    WebmFacts out;
    out.duration_ns = opened->segment->GetDuration();
    if (const auto* video = opened->video) {
        out.video_codec = video->GetCodecId() ? video->GetCodecId() : "";
        out.width = static_cast<std::int32_t>(video->GetWidth()), out.height = static_cast<std::int32_t>(video->GetHeight());
        each_picture(*opened, [&](const mkvparser::Block& block, std::int64_t) { return out.frames += block.GetFrameCount(), true; });
    }
    if (const auto* audio = opened->audio) {
        out.audio_codec = audio->GetCodecId() ? audio->GetCodecId() : "";
        out.rate = static_cast<std::int32_t>(audio->GetSamplingRate()), out.channels = static_cast<std::int32_t>(audio->GetChannels());
    }
    return out;
}

std::expected<DecodedWebm, std::string> decode_webm(std::span<const std::byte> file, const WebmReading& reading) {
    Reader reader(file);
    auto opened = open_webm(reader);
    if (!opened) return std::unexpected(opened.error());
    const auto& segment = opened->segment;
    const mkvparser::VideoTrack* const video = opened->video;
    const mkvparser::AudioTrack* const audio = reading.sound ? opened->audio : nullptr;
    DecodedWebm d;
    d.duration_ns = segment->GetDuration();
    // Where decoding begins: the last picture that needs none before it.
    std::int64_t begin_ns = 0;
    if (video && reading.from_ns > 0)
        each_picture(*opened, [&](const mkvparser::Block& block, std::int64_t at) {
            if (at > reading.from_ns) return false;
            if (block.IsKey()) begin_ns = at;
            return true;
        });
    if (video) {
        d.video_codec = video->GetCodecId() ? video->GetCodecId() : "";
        if (d.video_codec != "V_VP9") return std::unexpected(std::format("video `{}`: only VP9 is read", d.video_codec));
        d.width = static_cast<std::int32_t>(video->GetWidth());
        d.height = static_cast<std::int32_t>(video->GetHeight());
        if (const mkvparser::Colour* c = video->GetColour()) {
            d.bt709 = c->matrix_coefficients == mkvmuxer::Colour::kBt709;
            d.limited_range = c->range == mkvmuxer::Colour::kBroadcastRange;
        }
    }

    vpx_codec_dec_cfg_t vcfg{};
    vpx_codec_ctx_t vctx;
    if (vm::vpx_codec_dec_init(&vctx, vpx_codec_vp9_dx(), &vcfg, 0) != VPX_CODEC_OK) return std::unexpected("libvpx: no VP9 decoder");
    OpusDecoder* opus = nullptr;
    std::int64_t pre_skip = 0, discard = 0;
    if (audio) {
        d.audio_codec = audio->GetCodecId() ? audio->GetCodecId() : "";
        if (d.audio_codec != "A_OPUS") {
            vpx_codec_destroy(&vctx);
            return std::unexpected(std::format("audio `{}`: only Opus is read", d.audio_codec));
        }
        d.rate = opus_rate;
        d.channels = static_cast<std::int32_t>(audio->GetChannels());
        int error = 0;
        opus = opus_decoder_create(opus_rate, d.channels, &error);
        if (!opus) {
            vpx_codec_destroy(&vctx);
            return std::unexpected(std::format("libopus: {}", opus_strerror(error)));
        }
        pre_skip = static_cast<std::int64_t>((audio->GetCodecDelay() * opus_rate + ns / 2) / ns);
    }
    std::string problem;
    bool enough = false;
    std::vector<float> pcm(static_cast<std::size_t>(5760 * std::max(1, d.channels)));
    for (const mkvparser::Cluster* c = segment->GetFirst(); c && !c->EOS() && problem.empty() && !enough; c = segment->GetNext(c)) {
        const mkvparser::BlockEntry* e = nullptr;
        if (c->GetFirst(e) != 0) break;
        while (e && !e->EOS() && problem.empty() && !enough) {
            const mkvparser::Block* b = e->GetBlock();
            const bool is_video = video && b->GetTrackNumber() == video->GetNumber() && b->GetTime(c) >= begin_ns;
            const bool is_audio = audio && b->GetTrackNumber() == audio->GetNumber();
            for (int k = 0; k < b->GetFrameCount() && (is_video || is_audio); ++k) {
                const mkvparser::Block::Frame& f = b->GetFrame(k);
                std::vector<unsigned char> data(static_cast<std::size_t>(f.len));
                if (f.Read(&reader, data.data()) != 0) {
                    problem = "a frame cannot be read";
                    break;
                }
                if (is_video) {
                    if (vpx_codec_decode(&vctx, data.data(), static_cast<unsigned>(data.size()), nullptr, 0) != VPX_CODEC_OK) {
                        problem = std::format("libvpx: {}", vpx_codec_error(&vctx));
                        break;
                    }
                    vpx_codec_iter_t it = nullptr;
                    while (vpx_image_t* img = vpx_codec_get_frame(&vctx, &it)) {
                        Yuv420 y;
                        y.width = static_cast<std::int32_t>(img->d_w);
                        y.height = static_cast<std::int32_t>(img->d_h);
                        for (int plane = 0; plane < 3; ++plane) {
                            auto& dst = plane == 0 ? y.y : plane == 1 ? y.u : y.v;
                            const std::int32_t w = plane ? y.chroma_width() : y.width, h = plane ? y.chroma_height() : y.height;
                            dst.resize(static_cast<std::size_t>(w) * h);
                            for (std::int32_t r = 0; r < h; ++r)
                                std::memcpy(dst.data() + static_cast<std::size_t>(r) * w, img->planes[plane] + static_cast<std::ptrdiff_t>(r) * img->stride[plane], static_cast<std::size_t>(w));
                        }
                        if (reading.each) {
                            enough = enough || !reading.each(std::move(y), b->GetTime(c));
                            continue;
                        }
                        d.frames.push_back(std::move(y));
                        d.frame_ns.push_back(b->GetTime(c));
                    }
                } else {
                    const int n = opus_decode_float(opus, data.data(), static_cast<opus_int32>(data.size()), pcm.data(), 5760, 0);
                    if (n < 0) {
                        problem = std::format("libopus: {}", opus_strerror(n));
                        break;
                    }
                    d.samples.insert(d.samples.end(), pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(n) * d.channels);
                    if (const long long pad = b->GetDiscardPadding(); pad > 0) discard = (pad * opus_rate + ns / 2) / ns;
                }
            }
            if (c->GetNext(e, e) != 0) break;
        }
    }
    vpx_codec_destroy(&vctx);
    if (opus) opus_decoder_destroy(opus);
    if (!problem.empty()) return std::unexpected(problem);
    if (audio) {
        const auto ch = static_cast<std::size_t>(d.channels);
        const auto total = d.samples.size() / ch;
        const auto keep = static_cast<std::size_t>(std::max<std::int64_t>(0, static_cast<std::int64_t>(total) - pre_skip - discard));
        d.samples.erase(d.samples.begin(), d.samples.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(total, static_cast<std::size_t>(pre_skip)) * ch));
        d.samples.resize(keep * ch);
    }
    return d;
}

}  // namespace meng::video
