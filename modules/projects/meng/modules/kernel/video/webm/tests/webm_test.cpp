// meng.video.webm: the sync card encoded into WebM (VP9 and Opus) and
// decoded back — every frame at its time and within a PSNR, the colour
// signalled, the sound exactly the samples that went in (the codec delay and
// the padding taken off), each second's beep still on its flash frame; a
// video-only file's bytes pinned (one thread: libvpx's portable C writes the
// same bytes everywhere), the same bytes twice; what Opus cannot take refused.
import std;
import hanim.core;
import meng.video;
import meng.video.webm;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace video = meng::video;

namespace {

std::string hex(std::uint64_t h) { return std::format("{:016x}", h); }

struct Encoded {
    std::vector<std::byte> bytes;
    std::uint64_t          hash = 0;
};

Encoded encode(const video::Format& f, video::WebmOptions o = {}) {
    video::Card card(f);
    const auto track = video::card_track(f);
    video::MemoryOutput out;
    auto webm = video::webm_encoder("card.webm", o);
    std::array<video::Encoder*, 1> enc{webm.get()};
    const auto done = video::encode(f, card, track, enc, out);
    expect(done.has_value()) << (done ? "" : done.error());
    if (!done) return {};
    const auto b = out.bytes("card.webm");
    return {{b.begin(), b.end()}, done->files.at(0).hash};
}

double worst_psnr(const video::Format& f, const video::DecodedWebm& d) {
    video::Card card(f);
    double worst = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < d.frames.size(); ++i) worst = std::min(worst, video::psnr(video::to_yuv420(*card.frame(static_cast<std::int64_t>(i))), d.frames[i]).y);
    return worst;
}

// The card's frames from `first` on, asked for from 0 (a chunk's), or their
// negative (a chunk changed by an edit).
class Part final : public video::FrameSource {
public:
    Part(const video::Format& f, std::int64_t first, bool inverted) : card_(f), first_(first), inverted_(inverted) {}
    std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
        auto v = card_.frame(first_ + index);
        if (!v || !inverted_) return v;
        pixels_.assign(v->rgba, v->rgba + static_cast<std::size_t>(v->stride) * static_cast<std::size_t>(v->height));
        for (std::size_t i = 0; i < pixels_.size(); i += 4)
            for (std::size_t c = 0; c < 3; ++c) pixels_[i + c] = static_cast<std::uint8_t>(255 - pixels_[i + c]);
        mlibs::image::View out = *v;
        out.rgba = pixels_.data();
        return out;
    }

private:
    video::Card               card_;
    std::int64_t              first_;
    bool                      inverted_;
    std::vector<std::uint8_t> pixels_;
};

struct ChunkRun {
    video::Chunked         done;
    std::vector<std::byte> bytes;
    std::int64_t           draws = 0;
};

// The card in chunks of 30 frames, kept in `dir`; chunk `edited` (−1: none) drawn inverted, its key changed.
ChunkRun chunked(const video::Format& f, const std::filesystem::path& dir, std::int64_t edited = -1, int at_once = 1) {
    ChunkRun run;
    std::mutex counting;
    video::ChunkPlan plan;
    plan.frames = 30;
    plan.at_once = at_once;
    plan.directory = dir;
    plan.key = [&](std::int64_t first, std::int64_t count) {
        return static_cast<std::uint64_t>(first) * 1000003u + static_cast<std::uint64_t>(count) + (first / 30 == edited ? 77u : 0u);
    };
    plan.draw = [&](std::int64_t first, std::int64_t, int) -> std::expected<std::unique_ptr<video::FrameSource>, std::string> {
        std::scoped_lock g(counting);
        ++run.draws;
        return std::make_unique<Part>(f, first, first / 30 == edited);
    };
    video::MemoryOutput out;
    auto done = video::encode_webm_chunked(f, video::card_track(f), plan, out, "chunks.webm");
    expect(done.has_value()) << (done ? "" : done.error());
    if (!done) return run;
    run.done = *done;
    const auto b = out.bytes("chunks.webm");
    run.bytes.assign(b.begin(), b.end());
    return run;
}

}  // namespace

UTest cases{"meng.video.webm", [] {

    "chunks (D-54's fourth cache layer): drawn and encoded once, found after and never drawn again — the same file; an edited chunk alone drawn again; several at once the same"_test = [] {
        const video::Format f{.width = 160, .height = 90, .timing = {{30, 1}, 48000}, .frames = 90, .channels = 2};
        const auto dir = scratch_dir("webm-chunks");
        const ChunkRun first = chunked(f, dir);
        expect(first.done.chunks == 3 && first.done.reused == 0 && first.done.drawn == 90 && first.draws == 3) << "every chunk drawn the first time";
        const auto d = video::decode_webm(first.bytes);
        expect(d.has_value()) << (d ? "" : d.error());
        if (!d) return;
        expect(eq(d->frames.size(), std::size_t{90}));
        expect(worst_psnr(f, *d) > 38) << std::format("every frame within 38 dB (worst {:.1f})", worst_psnr(f, *d));
        const auto track = video::card_track(f);
        expect(eq(d->samples.size(), track.size()));
        const ChunkRun again = chunked(f, dir);
        expect(again.done.reused == 3 && again.done.drawn == 0 && again.draws == 0) << "the second time, every chunk found: no frame drawn";
        expect(again.bytes == first.bytes) << "the same file";
        // An edit to the middle chunk's frames: that chunk alone drawn, the file what a run from nothing writes.
        const ChunkRun edited = chunked(f, dir, 1);
        expect(edited.done.reused == 2 && edited.done.drawn == 30 && edited.draws == 1) << std::format("one chunk drawn again ({} reused)", edited.done.reused);
        const ChunkRun fresh = chunked(f, scratch_dir("webm-chunks-fresh"), 1);
        expect(fresh.done.reused == 0 && fresh.bytes == edited.bytes) << "the same file as one encoded from nothing";
        expect(fresh.bytes != first.bytes) << "and not the unedited one";
        // Three chunks at once, each its own encoder: the same bytes.
        const ChunkRun parallel = chunked(f, scratch_dir("webm-chunks-parallel"), -1, 3);
        expect(parallel.done.drawn == 90 && parallel.draws == 3 && parallel.bytes == first.bytes) << "three at once: the same file";
    };

    "in runs: a film's cuts begin them, and none is longer than libvpx goes without a key frame; the same bytes however many are encoded at once"_test = [] {
        video::Format f{.width = 160, .height = 90, .timing = {{30, 1}, 48000}, .frames = 200, .channels = 0};
        f.cuts = {25, 30, 170};  // the shot of five frames goes on into the next
        const Encoded one = encode(f, {.threads = 1}), several = encode(f, {.threads = 5}), all = encode(f);
        expect(!one.bytes.empty() && one.bytes == several.bytes && one.bytes == all.bytes);
        const auto d = video::decode_webm(one.bytes);
        expect(fatal(d.has_value())) << (d ? "" : d.error());
        expect(eq(d->frames.size(), std::size_t{200}) && worst_psnr(f, *d) > 38);
        // From a key frame on a film can be read: from each run's first.
        for (const std::size_t first : {0uz, 25uz, 153uz, 170uz}) {
            std::size_t decoded = 0;
            const auto read = video::decode_webm(one.bytes, {.each = [&](video::Yuv420&&, std::int64_t at) { return ++decoded, at < d->frame_ns[first]; }, .from_ns = d->frame_ns[first], .sound = false});
            expect(read.has_value() && eq(decoded, 1uz)) << first << ": " << decoded << " decoded to have it";
        }
        // A wide picture is cut into columns, a thread each: the same bytes as one thread's.
        const video::Format wide{.width = 1040, .height = 96, .timing = {{30, 1}, 48000}, .frames = 24, .channels = 0};
        const Encoded alone = encode(wide, {.threads = 1});
        expect(!alone.bytes.empty() && alone.bytes == encode(wide, {.threads = 4}).bytes && alone.bytes == encode(wide, {.threads = 11}).bytes);
        // One that cannot be encoded says so, and nothing is waited for.
        video::Card card(f);
        video::MemoryOutput out;
        auto webm = video::webm_encoder("card.webm");
        expect(webm->begin(f, out).has_value() && webm->frame(0, *card.frame(0), {}).has_value());
        webm.reset();
    };

    "pictures only: every frame back at its time, BT.709 limited range said, the bytes pinned and the same twice"_test = [] {
        const video::Format f{.width = 160, .height = 90, .timing = {{30, 1}, 48000}, .frames = 30, .channels = 0};
        const Encoded a = encode(f);
        expect(!a.bytes.empty());
        const auto d = video::decode_webm(a.bytes);
        expect(d.has_value()) << (d ? "" : d.error());
        if (!d) return;
        expect(eq(d->frames.size(), std::size_t{30}));
        expect(d->width == 160 && d->height == 90 && d->video_codec == "V_VP9" && d->audio_codec.empty() && d->bt709 && d->limited_range);
        bool times = d->frame_ns.size() == 30;
        for (std::size_t i = 0; times && i < 30; ++i) times = d->frame_ns[i] == f.timing.time_of(static_cast<std::int64_t>(i), 1'000'000'000) / 1'000'000 * 1'000'000;
        expect(times) << "each frame at its time (WebM keeps milliseconds)";
        const double psnr = worst_psnr(f, *d);
        std::println("    {} bytes, worst PSNR {:.2f} dB, {}", a.bytes.size(), psnr, hex(a.hash));
        expect(psnr > 38) << std::format("PSNR {:.2f}", psnr);
        expect(encode(f).hash == a.hash) << "the same bytes twice";
        expect(eq(hex(a.hash), std::string("821cfb7347162cd1")));  // libvpx 1.17.0 and libwebm 1.0.0.32, one thread: every platform
    };

    "read a picture at a time: what it says of itself with nothing decoded; from any moment, the pictures the whole reading gives; stopped when enough"_test = [] {
        const video::Format f{.width = 160, .height = 90, .timing = {{30, 1}, 48000}, .frames = 75, .channels = 2};
        const Encoded a = encode(f, {.keyframes = 30});
        const auto facts = video::webm_facts(a.bytes);
        expect(fatal(facts.has_value())) << (facts ? "" : facts.error());
        expect(facts->width == 160 && facts->height == 90 && facts->frames == 75 && facts->video_codec == "V_VP9" && facts->audio_codec == "A_OPUS" && facts->channels == 2);
        expect(std::abs(static_cast<double>(facts->duration_ns) / 1e9 - 2.5) < 0.05) << facts->duration_ns;
        const auto whole = video::decode_webm(a.bytes);
        expect(fatal(whole.has_value() && whole->frames.size() == 75u));
        for (const std::size_t wanted : {std::size_t{0}, std::size_t{40}, std::size_t{74}}) {
            std::size_t decoded = 0;
            std::optional<video::Yuv420> found;
            const auto read = video::decode_webm(a.bytes, {.each =
                                                               [&](video::Yuv420&& picture, std::int64_t at) {
                                                                   ++decoded;
                                                                   if (at == whole->frame_ns[wanted]) found = std::move(picture);
                                                                   return !found;
                                                               },
                                                           .from_ns = whole->frame_ns[wanted],
                                                           .sound = false});
            expect(read.has_value() && read->frames.empty() && read->samples.empty());
            expect(found && *found == whole->frames[wanted]) << wanted;
            expect(decoded <= 31u) << decoded << " decoded for picture " << wanted;
        }
        expect(!video::webm_facts(std::as_bytes(std::span(std::string_view("RIFF")))).has_value());
    };

    "lossless: every Y'CbCr sample back"_test = [] {
        const video::Format f{.width = 64, .height = 36, .timing = {{24, 1}, 48000}, .frames = 6, .channels = 0};
        const auto d = video::decode_webm(encode(f, {.lossless = true}).bytes);
        expect(d.has_value() && d->frames.size() == 6) << (d ? std::format("{} frames", d->frames.size()) : d.error());
        if (d) expect(std::isinf(worst_psnr(f, *d))) << std::format("PSNR {}", worst_psnr(f, *d));
    };

    "with sound: exactly the samples that went in, each second's beep still on its flash frame"_test = [] {
        for (const mlibs::time::Rate fps : {mlibs::time::Rate{30, 1}, mlibs::time::Rate{30000, 1001}}) {
            const video::Timing t{fps, 48000};
            const video::Format f{.width = 96, .height = 54, .timing = t, .frames = t.frames_in(2.0), .channels = 2};
            const Encoded e = encode(f);
            const auto d = video::decode_webm(e.bytes);
            expect(d.has_value()) << (d ? "" : d.error());
            if (!d) continue;
            expect(d->audio_codec == "A_OPUS" && d->rate == 48000 && d->channels == 2);
            expect(eq(d->samples.size(), static_cast<std::size_t>(f.samples() * 2)));
            expect(eq(d->frames.size(), static_cast<std::size_t>(f.frames)));
            // Each beep begins within a millisecond of its flash frame's first sample.
            for (std::int64_t i = 0; i < f.frames; ++i) {
                if (!video::card_flash(t, i)) continue;
                const std::int64_t at = t.sample_of(i);
                std::int64_t onset = -1;
                for (std::int64_t k = std::max<std::int64_t>(0, at - 480); k < std::min<std::int64_t>(f.samples(), at + 480) && onset < 0; ++k)
                    if (std::abs(d->samples[static_cast<std::size_t>(2 * k)]) > 0.1f) onset = k;
                expect(onset >= at - 48 && onset <= at + 48) << std::format("{} fps: the beep of frame {} at sample {}, its frame from {}", video::rate_text(fps), i, onset, at);
            }
            // The tone itself, within what a 128 kb/s Opus keeps.
            const auto original = video::card_track(f);
            double signal = 0, noise = 0;
            for (std::size_t k = 0; k < original.size(); ++k) {
                signal += double(original[k]) * original[k];
                noise += double(original[k] - d->samples[k]) * (original[k] - d->samples[k]);
            }
            const double snr = 10 * std::log10(signal / std::max(noise, 1e-12));
            std::println("    {} fps: {} bytes, sound SNR {:.1f} dB", video::rate_text(fps), e.bytes.size(), snr);
            expect(snr > 15) << std::format("SNR {:.1f}", snr);
        }
    };

    "the sound alone (.weba, what a page plays beside its own pictures): no video track, the samples that went in, no picture's bytes"_test = [] {
        const video::Timing t{{60, 1}, 48000};
        const video::Format f{.width = 96, .height = 54, .timing = t, .frames = t.frames_in(2.0), .channels = 2};
        const Encoded both = encode(f), alone = encode(f, {.sound_only = true});
        const auto d = video::decode_webm(alone.bytes);
        expect(fatal(d.has_value())) << (d ? "" : d.error());
        expect(d->audio_codec == "A_OPUS" && d->video_codec.empty() && d->frames.empty()) << d->video_codec;
        expect(eq(d->samples.size(), static_cast<std::size_t>(f.samples() * 2)));
        const auto with = video::decode_webm(both.bytes);
        expect(fatal(with.has_value()));
        expect(d->samples == with->samples) << "the same sound as beside the pictures";
        std::println("    the sound alone: {} bytes (with its pictures {})", alone.bytes.size(), both.bytes.size());
        expect(alone.bytes.size() < both.bytes.size());
        expect(eq(encode(f, {.sound_only = true}).hash, alone.hash)) << "the same bytes again";
        // A video without a sound track has no sound to give alone.
        video::Format silent = f;
        silent.channels = 0;
        video::Card card(silent);
        video::MemoryOutput out;
        auto webm = video::webm_encoder("x.weba", {.sound_only = true});
        std::array<video::Encoder*, 1> enc{webm.get()};
        expect(!video::encode(silent, card, {}, enc, out).has_value());
    };

    "what Opus cannot take is refused"_test = [] {
        const video::Format f{.width = 32, .height = 32, .timing = {{30, 1}, 44100}, .frames = 2, .channels = 2};
        video::Card card(f);
        video::MemoryOutput out;
        auto webm = video::webm_encoder("x.webm");
        std::array<video::Encoder*, 1> enc{webm.get()};
        const auto r = video::encode(f, card, {}, enc, out);
        expect(!r && r.error().find("48 kHz") != std::string::npos);
        expect(!video::decode_webm(std::as_bytes(std::span("not a webm", 10))).has_value());
    };
}};
