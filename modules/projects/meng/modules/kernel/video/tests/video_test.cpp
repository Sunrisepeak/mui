// meng.video: frames and samples on exact counts (24, 30, 60 and
// 30000/1001 fps at 48 kHz, for ten minutes); the integer RGB → Y'CbCr
// conversion (black, white, greys, the primaries, a round trip); the sync
// card's flash and beep on the same frame, to the sample; the built-in
// encoders — Y4M read back as what went in, a PNG sequence, a WAV the frames'
// length — with their bytes pinned on every platform; a description read,
// its problems located, written back as itself; and a sound track whose cues
// land on their frames' first samples.
import std;
import hanim.core;
import mlibs.image;
import meng.audio;
import meng.video;
import mlibs.signal;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace video = meng::video;
namespace imageio = mlibs::image;

namespace {

std::string hex(std::uint64_t h) { return std::format("{:016x}", h); }

// Every file an encode wrote, hashed together (names and bytes).
std::uint64_t all_files(const video::Encoded& e) {
    Hash h;
    for (const auto& f : e.files) {
        h.str(f.name);
        h.u64(f.hash);
    }
    return h.value();
}

imageio::Image solid(int w, int h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) {
    imageio::Image img;
    img.width = w;
    img.height = h;
    img.rgba.resize(static_cast<std::size_t>(w) * h * 4);
    for (std::size_t i = 0; i < img.rgba.size(); i += 4) img.rgba[i] = r, img.rgba[i + 1] = g, img.rgba[i + 2] = b, img.rgba[i + 3] = a;
    return img;
}

constexpr std::string_view sounds_file = R"({"$format": "sound@1", "sound": {"click": {"layers": [
  {"wave": "square", "length": 0.02, "pitch": [2000, 2000], "envelope": {"attack": 0, "hold": 0.01, "decay": 0.01, "sustain": 0, "release": 0}}
]}}})";

}  // namespace

UTest cases{"meng.video", [] {

    "timing: 24, 30 and 60 fps at 48 kHz, every frame its exact samples for ten minutes"_test = [] {
        for (const auto [fps, per] : {std::pair{24, 2000}, std::pair{30, 1600}, std::pair{60, 800}}) {
            const video::Timing t{{fps, 1}, 48000};
            const std::int64_t frames = 600LL * fps;
            bool exact = true;
            for (std::int64_t i = 0; i < frames; ++i) exact = exact && t.samples_in(i) == per && t.sample_of(i) == i * per && t.frame_of_sample(i * per + per - 1) == i;
            expect(exact) << std::format("{} fps", fps);
            expect(eq(t.sample_of(frames), 600LL * 48000));
            expect(eq(t.frames_in(3.0), 3LL * fps));
            expect(eq(t.time_of(fps, 1'000'000'000), std::int64_t{1'000'000'000}));
            expect(eq(t.frame_at(1.0), static_cast<std::int64_t>(fps)));
        }
    };

    "timing: 30000/1001 — five frames in exactly 8008 samples, never drifting; a sample's frame is the one it plays under"_test = [] {
        const video::Timing t{{30000, 1001}, 48000};
        expect(eq(t.sample_of(5), std::int64_t{8008}));
        std::int64_t sum = 0;
        bool sizes = true;
        for (std::int64_t i = 0; i < 30000; ++i) {
            const auto n = t.samples_in(i);
            sizes = sizes && (n == 1601 || n == 1602);
            sum += n;
        }
        expect(sizes);
        expect(eq(sum, std::int64_t{30000} * 8008 / 5));  // 1001 seconds of 30000 frames: 48048000 samples
        expect(eq(t.sample_of(30000), std::int64_t{48'048'000}));
        bool inverse = true;
        for (std::int64_t sample = 0; sample < 200000; sample += 7) {
            const auto f = t.frame_of_sample(sample);
            inverse = inverse && t.sample_of(f) <= sample && sample < t.sample_of(f + 1);
        }
        expect(inverse);
        expect(eq(t.frames_in(3.0), std::int64_t{90}));  // the 90th starts at 2.97 s
        expect(eq(t.time_of(1, 1'000'000'000), std::int64_t{33'366'666}));
        expect(eq(t.time_of(30000, 1000), std::int64_t{1'001'000}));
        expect(video::parse_rate("29.97") == mlibs::time::Rate{30000, 1001});
        expect(video::parse_rate("24000/1001") == mlibs::time::Rate{24000, 1001});
        expect(!video::parse_rate("0/1") && !video::parse_rate("x"));
        expect(eq(video::rate_text({60000, 1001}), std::string("60000/1001")));
    };

    "Y'CbCr: black 16, white 235, greys colourless, the primaries where BT.709 puts them; a round trip within 2"_test = [] {
        auto px = [](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
            const auto img = solid(2, 2, r, g, b);
            const auto y = video::to_yuv420(imageio::view(img));
            return std::array<int, 3>{y.y[0], y.u[0], y.v[0]};
        };
        expect(px(0, 0, 0) == std::array{16, 128, 128});
        expect(px(255, 255, 255) == std::array{235, 128, 128});
        bool grey = true;
        for (int v = 0; v < 256; ++v) {
            const auto c = px(static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v));
            grey = grey && c[1] == 128 && c[2] == 128 && std::abs(c[0] - (16 + (219 * v + 127) / 255)) <= 1;
        }
        expect(grey);
        // BT.709 limited range: red (63, 102, 240), green (173, 42, 26), blue (32, 240, 118).
        expect(px(255, 0, 0) == std::array{63, 102, 240}) << std::format("red {}", px(255, 0, 0));
        expect(px(0, 255, 0) == std::array{173, 42, 26}) << std::format("green {}", px(0, 255, 0));
        expect(px(0, 0, 255) == std::array{32, 240, 118}) << std::format("blue {}", px(0, 0, 255));
        int worst = 0;
        for (int r = 0; r < 256; r += 15)
            for (int g = 0; g < 256; g += 15)
                for (int b = 0; b < 256; b += 15) {
                    const auto img = solid(4, 4, static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b));
                    const auto back = video::to_rgba(video::to_yuv420(imageio::view(img)));
                    for (int k = 0; k < 3; ++k) worst = std::max(worst, std::abs(back.rgba[static_cast<std::size_t>(k)] - img.rgba[static_cast<std::size_t>(k)]));
                }
        expect(worst <= 2) << std::format("worst {}", worst);
        // Not opaque counts as over black, straight or premultiplied alike.
        const auto half = solid(2, 2, 255, 255, 255, 128);
        auto pre = half;
        pre.alpha = imageio::Alpha::premultiplied;
        for (std::size_t i = 0; i < pre.rgba.size(); i += 4) pre.rgba[i] = pre.rgba[i + 1] = pre.rgba[i + 2] = 128;
        expect(video::to_yuv420(imageio::view(half)) == video::to_yuv420(imageio::view(pre)));
        // Odd sizes: the edge blocks are their own pixels.
        const auto odd = solid(5, 3, 10, 200, 30);
        const auto y = video::to_yuv420(imageio::view(odd));
        expect(y.chroma_width() == 3 && y.chroma_height() == 2 && y.u.size() == 6 && y.u[5] == y.u[0]);
    };

    "the card: the flash and the beep on the frame each second begins in, to the sample"_test = [] {
        for (const mlibs::time::Rate fps : {mlibs::time::Rate{24, 1}, mlibs::time::Rate{30, 1}, mlibs::time::Rate{60, 1}, mlibs::time::Rate{30000, 1001}}) {
            const video::Format f{.width = 96, .height = 54, .timing = {fps, 48000}, .frames = video::Timing{fps, 48000}.frames_in(4.0)};
            const auto track = video::card_track(f);
            expect(eq(track.size(), static_cast<std::size_t>(f.samples() * 2)));
            std::vector<std::int64_t> flashes;
            for (std::int64_t i = 0; i < f.frames; ++i)
                if (video::card_flash(f.timing, i)) flashes.push_back(i);
            // One a second begun within the video (4 s at 30000/1001 is 120 frames: 4.004 s, five).
            expect(eq(flashes.size(), static_cast<std::size_t>((f.samples() + 47999) / 48000)));
            for (std::size_t k = 0; k < flashes.size(); ++k) {
                const auto i = flashes[k];
                expect(f.timing.sample_of(i) <= static_cast<std::int64_t>(k) * 48000 && static_cast<std::int64_t>(k) * 48000 < f.timing.sample_of(i + 1));
                // The beep sounds from the flash frame's first sample to its last, and not a sample beyond.
                const auto first = f.timing.sample_of(i), last = f.timing.sample_of(i + 1) - 1;
                expect(track[static_cast<std::size_t>(first * 2 + 2)] != 0.0f && track[static_cast<std::size_t>(last * 2)] != 0.0f);
                if (first > 0) expect(track[static_cast<std::size_t>(first * 2 - 2)] == 0.0f);
                expect(static_cast<std::size_t>(last * 2 + 2) >= track.size() || track[static_cast<std::size_t>(last * 2 + 2)] == 0.0f);
            }
            // Every frame of a second is a different picture (the sweep and the counter move).
            video::Card card(f);
            std::set<std::uint64_t> seen;
            const auto n = std::min<std::int64_t>(f.frames, (fps.num + fps.den - 1) / fps.den);
            for (std::int64_t i = 0; i < n; ++i) {
                const auto v = card.frame(i);
                seen.insert(video::hash(std::span(v->rgba, static_cast<std::size_t>(v->stride) * v->height)));
            }
            expect(eq(seen.size(), static_cast<std::size_t>(n)));
        }
    };

    "Y4M: read back as the frames that went in; the bytes pinned"_test = [] {
        const video::Format f{.width = 64, .height = 36, .timing = {{30, 1}, 48000}, .frames = 45};
        video::Card card(f);
        video::MemoryOutput out;
        auto y4m = video::y4m_encoder("card.y4m");
        std::array<video::Encoder*, 1> enc{y4m.get()};
        const auto done = video::encode(f, card, {}, enc, out);
        expect(done.has_value());
        if (!done) return;
        const auto bytes = out.bytes("card.y4m");
        const auto header = video::y4m_header(64, 36, {30, 1});
        expect(eq(bytes.size(), header.size() + 45 * (6 + 64 * 36 * 3 / 2)));
        const auto back = video::read_y4m(bytes);
        expect(back.has_value());
        if (!back) return;
        expect(back->width == 64 && back->height == 36 && back->fps == mlibs::time::Rate{30, 1} && back->frames.size() == 45);
        video::Card again(f);
        bool same = true;
        for (std::int64_t i = 0; i < 45; ++i) same = same && back->frames[static_cast<std::size_t>(i)] == video::to_yuv420(*again.frame(i));
        expect(same);
        expect(std::isinf(video::psnr(back->frames[3], back->frames[3]).y));
        std::println("    y4m {}", hex(done->files[0].hash));
        expect(eq(hex(done->files[0].hash), std::string("9292219e7b9abdbf")));  // integers only: every compiler, every platform
    };

    "a PNG sequence and a WAV the frames' length; the same bytes in memory and on disk, every time"_test = [] {
        const video::Format f{.width = 64, .height = 36, .timing = {{24, 1}, 48000}, .frames = 30};
        const auto track = video::card_track(f);
        auto run = [&](video::Output& out) {
            video::Card card(f);
            auto png = video::png_encoder("png/{:04}.png");
            auto wav = video::wav_encoder("card.wav");
            std::array<video::Encoder*, 2> enc{png.get(), wav.get()};
            return video::encode(f, card, track, enc, out);
        };
        video::MemoryOutput mem;
        const auto a = run(mem);
        expect(a.has_value());
        if (!a) return;
        expect(eq(a->files.size(), std::size_t{31}));
        expect(eq(a->files[0].name, std::string("png/0000.png")));
        expect(eq(a->samples, std::int64_t{60000}));  // 30 frames at 24 fps: 1.25 s
        const auto wav = meng::audio::read_wav(mem.bytes("card.wav"));
        expect(wav.has_value() && wav->samples.size() == 60000 && wav->rate == 48000);
        expect(eq(mem.bytes("card.wav").size(), std::size_t{44 + 60000 * 2 * 2}));  // 16-bit stereo
        video::DirectoryOutput disk(scratch_dir("video-png"));
        const auto b = run(disk);
        expect(b.has_value() && all_files(*a) == all_files(*b));
        video::MemoryOutput again;
        expect(all_files(*run(again)) == all_files(*a));
        std::println("    png+wav {}", hex(all_files(*a)));
        expect(eq(hex(all_files(*a)), std::string("fad8b6d45c90a492")));  // libpng and zlib as mcpp.lock pins them
    };

    "a track shorter than the frames is filled with silence; a longer one is cut"_test = [] {
        const video::Format f{.width = 16, .height = 16, .timing = {{60, 1}, 48000}, .frames = 6};
        std::vector<float> shorter(2 * 1000, 0.25f), longer(2 * 9000, 0.25f);
        for (const auto* track : {&shorter, &longer}) {
            video::Card card(f);
            video::MemoryOutput out;
            auto wav = video::wav_encoder("a.wav", true);
            std::array<video::Encoder*, 1> enc{wav.get()};
            expect(video::encode(f, card, *track, enc, out).has_value());
            const auto r = meng::audio::read_wav(out.bytes("a.wav"));
            expect(r.has_value() && r->samples.size() == 4800);
            if (r) expect(r->samples[999] == 0.25f && (track == &longer ? r->samples[4799] == 0.25f : r->samples[1000] == 0.0f));
        }
    };

    "a description: read, its problems at their place, written back as itself"_test = [] {
        // As write_description writes it: an entry a line where it reads best.
        constexpr std::string_view text = R"({"$format": "video@1", "video": {
  "doc": "A test.",
  "width": 320, "height": 180, "fps": "30000/1001", "seconds": 3,
  "from": {"png": "shots/{:05}.png"},
  "audio": {"music": "theme.ts", "intensity": [{"at": 0, "value": 0.3}, {"at": 2, "value": 1}], "sounds": "ui.ts", "recordings": {"voice": "voice.wav"}, "cues": [
    {"sound": "click", "frame": 30},
    {"sound": "whoosh", "at": 1.25, "gain": 0.8, "pan": -0.5}
  ], "beeps": true}
}}
)";
        const auto d = video::read_description(text, "t.video.xdef.json");
        expect(d.has_value());
        if (!d) {
            for (const auto& p : d.error()) std::println("    {}", p.text());
            return;
        }
        expect(d->fps == mlibs::time::Rate{30000, 1001} && d->frames == 90 && d->from == video::FramesFrom::png && d->cues.size() == 2 && d->intensity.size() == 2);
        expect(d->format().samples() == video::Timing{{30000, 1001}, 48000}.sample_of(90) && d->format().channels == 2);
        const std::string written = video::write_description(*d);
        expect(eq(written, std::string(text)));
        const auto back = video::read_description(written, "t");
        expect(back.has_value() && *back == *d);

        const auto bad = video::read_description("{\"$format\": \"video@1\", \"video\": {\n  \"widht\": 3,\n  \"fps\": 0,\n  \"seconds\": 1,\n  \"from\": {\"card\": \"synk\"},\n  \"audio\": {\"cues\": [{\"sound\": \"x\", \"at\": 1, \"frame\": 2}]}\n}}", "bad.video.xdef.json");
        expect(!bad.has_value());
        if (bad) return;
        std::vector<std::string> texts;
        for (const auto& p : bad.error()) texts.push_back(p.text());
        auto has = [&](std::string_view s) { return std::ranges::any_of(texts, [&](const std::string& t) { return t.find(s) != std::string::npos; }); };
        expect(has("bad.video.xdef.json:2:12: /video/widht: a video description has no key `widht` (did you mean `width`?)")) << std::format("{}", texts);
        expect(has("bad.video.xdef.json:3:10: /video/fps: `fps`")) << std::format("{}", texts);
        expect(has("no card `synk` (did you mean `sync`?)")) << std::format("{}", texts);
        expect(has("a cue has `at` or `frame`, not both")) << std::format("{}", texts);
        expect(!video::read_description("{\"$format\": \"video@1\", \"video\": {\n", "x").has_value());
    };

    "a sound track: each cue on its frame's first sample, through the mixer; the bits pinned"_test = [] {
        const auto dir = scratch_dir("video-soundtrack");
        std::ofstream(dir / "ui.sound.xdef.json") << sounds_file;
        const auto d = video::read_description(R"({"$format": "video@1", "video": {
  "width": 64, "height": 36, "fps": 30, "seconds": 2,
  "audio": {"sounds": "ui.sound.xdef.json", "cues": [{"sound": "click", "frame": 30}, {"sound": "click", "at": 0.5, "pan": -1}]}
}})",
                                               "t");
        expect(d.has_value());
        if (!d) return;
        const auto track = video::soundtrack(*d, dir);
        expect(track.has_value());
        if (!track) {
            for (const auto& p : track.error()) std::println("    {}", p.text());
            return;
        }
        expect(eq(track->size(), std::size_t{2 * 96000}));
        auto first_sound = [&](std::size_t from) {
            for (std::size_t i = from; i < track->size() / 2; ++i)
                if ((*track)[2 * i] != 0.0f || (*track)[2 * i + 1] != 0.0f) return i;
            return track->size();
        };
        // The panned cue at 0.5 s: from sample 24000 (its first sample may be the envelope's zero).
        const auto a = first_sound(0);
        expect(a >= 24000 && a <= 24001) << std::format("first sound at {}", a);
        const auto b = first_sound(24000 + 2400);
        expect(b >= 48000 && b <= 48001) << std::format("frame 30's cue at {}", b);
        // Unknown sounds and missing files are problems.
        auto no = *d;
        no.cues.push_back({.sound = "boom"});
        no.music = "missing.music.xdef.json";
        const auto bad = video::soundtrack(no, dir);
        expect(!bad.has_value() && bad.error().size() == 2);
        std::println("    soundtrack {}", hex(meng::audio::hash(*track)));
        expect(eq(hex(meng::audio::hash(*track)), std::string("0a7543c6a083a995")));
    };

    "a timeline's sound (a show's): its score and its `sound:` clips — the same samples as written out by hand; as long as it"_test = [] {
        const auto dir = scratch_dir("video-timeline-sound");
        std::ofstream(dir / "ui.sound.xdef.json") << sounds_file;
        std::filesystem::create_directories(dir / "show");
        std::ofstream(dir / "show" / "score.music.xdef.json") << R"({"$format": "music@1", "music": {"name": "score", "tempo": 120, "meter": [4, 4],
  "instruments": {"bell": {"patch": "bell", "gain": 0.4}},
  "patterns": {"a": {"instrument": "bell", "step": "1/4", "notes": "C5 E5 G5 C6 |"}},
  "sections": {"s": {"bars": 1, "layers": [{"pattern": "a"}]}, "rest": {"bars": 1, "layers": []}},
  "arrangement": {"intro": ["s"], "loop": ["rest"]}}})";
        // A director's timeline: the score under it, a cue at two beats (its files named from where it is).
        std::ofstream(dir / "show" / "main.show.timeline.xdef.json") << R"({"$format": "timeline@1", "timeline": {"name": "show", "rate": 30, "sample_rate": 48000,
  "tracks": [
    {"name": "states", "kind": "video", "clips": [{"name": "one", "source": "design:main#1", "at": "0f", "length": "30f"}, {"name": "two", "source": "design:main#2", "at": "30f", "length": "45f"}]},
    {"name": "music", "kind": "audio", "clips": [{"name": "score", "source": "score.music.xdef.json", "at": "0f", "length": "75f"}]},
    {"name": "sfx", "kind": "events", "clips": [{"name": "beat 1", "source": "sound:click", "at": "0f", "length": "1f"}, {"name": "beat 2", "source": "sound:click", "at": "30f", "length": "1f"}]}
  ]}})";
        const auto by_timeline = video::read_description(R"({"$format": "video@1", "video": {
  "width": 64, "height": 36, "fps": 30, "from": {"card": "sync"},
  "audio": {"timeline": "show/main.show.timeline.xdef.json", "sounds": "ui.sound.xdef.json"}
}})",
                                                         "t");
        expect(fatal(by_timeline.has_value())) << (by_timeline ? std::string() : by_timeline.error().front().text());
        expect(eq(by_timeline->frames, std::int64_t{0})) << "no length of its own";
        const auto written = video::with_timeline(*by_timeline, dir);
        expect(fatal(written.has_value())) << (written ? std::string() : written.error().front().text());
        expect(eq(written->frames, std::int64_t{75}) && eq(written->music, std::string("show/score.music.xdef.json")) && eq(written->cues.size(), std::size_t{2}))
            << std::format("{} frames, music {}", written->frames, written->music);
        // The same sound, written out by hand.
        const auto by_hand = video::read_description(R"({"$format": "video@1", "video": {
  "width": 64, "height": 36, "fps": 30, "frames": 75, "from": {"card": "sync"},
  "audio": {"music": "show/score.music.xdef.json", "sounds": "ui.sound.xdef.json", "cues": [{"sound": "click", "at": 0}, {"sound": "click", "at": 1}]}
}})",
                                                     "t");
        expect(fatal(by_hand.has_value()));
        const auto a = video::soundtrack(*written, dir), b = video::soundtrack(*by_hand, dir), c = video::soundtrack(*by_timeline, dir);
        expect(fatal(a.has_value() && b.has_value())) << (a ? (b ? std::string() : b.error().front().text()) : a.error().front().text());
        expect(eq(a->size(), std::size_t{2 * 120000}) && *a == *b) << "the timeline's sound is the one written out";
        expect(!c.has_value() || *c == *a) << "the description itself takes the same way";
        // Written back, it says its timeline and no length.
        const std::string text = video::write_description(*by_timeline);
        expect(text.contains("\"timeline\": \"show/main.show.timeline.xdef.json\"") && !text.contains("\"frames\"")) << text;
        // The score begun half a second in: laid, and heard from its sample on as it is heard from the start.
        std::ofstream(dir / "show" / "later.show.timeline.xdef.json") << R"({"$format": "timeline@1", "timeline": {"name": "show", "rate": 30, "sample_rate": 48000,
  "tracks": [{"name": "music", "kind": "audio", "clips": [{"name": "score", "source": "score.music.xdef.json", "at": "15f", "length": "60f"}]}]}})";
        auto later = *by_timeline;
        later.timeline = "show/later.show.timeline.xdef.json";
        const auto placed = video::with_timeline(later, dir);
        expect(fatal(placed.has_value())) << (placed ? std::string() : placed.error().front().text());
        expect(placed->music.empty() && placed->laid.size() == 1 && placed->laid[0].at == 0.5 && placed->laid[0].from == 0 && placed->laid[0].to == 2);
        const auto heard = video::soundtrack(later, dir);
        const auto alone = video::read_description(R"({"$format": "video@1", "video": {"width": 64, "height": 36, "fps": 30, "frames": 75, "from": {"card": "sync"},
  "audio": {"music": "show/score.music.xdef.json"}}})", "t");
        const auto from_the_start = video::soundtrack(*alone, dir);
        expect(fatal(heard.has_value() && from_the_start.has_value())) << (heard ? std::string() : heard.error().front().text());
        const std::size_t half = 2 * 24000;
        expect(std::ranges::all_of(std::span(*heard).first(half), [](float sample) { return sample == 0; })) << "nothing before it begins";
        expect(std::ranges::any_of(std::span(*from_the_start).first(2 * 48000), [](float sample) { return sample != 0; }));
        expect(std::ranges::equal(std::span(*heard).subspan(half), std::span(*from_the_start).first(heard->size() - half))) << "the same samples, half a second on";
    };

    "a recording a timeline lays is heard from its exact sample, from its point in the piece, at its level, faded as it says; another speed is refused at its clip"_test = [] {
        const auto dir = scratch_dir("video-clip");
        // Three seconds, every sample its own value: which sample is heard where is read off the value.
        std::vector<float> samples(2 * 3 * 48000);
        for (std::size_t at = 0; at < samples.size(); ++at) samples[at] = 0.25f + 0.25f * static_cast<float>(at / 2) / static_cast<float>(3 * 48000);
        const auto bytes = mlibs::signal::write_wav(samples, 48000, 2, true);
        std::ofstream(dir / "piece.wav", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        const auto track_of = [&](std::string_view clip) {
            std::ofstream(dir / "cut.timeline.xdef.json") << std::format(R"({{"$format": "timeline@1", "timeline": {{"name": "cut", "rate": 30, "sample_rate": 48000,
  "tracks": [{{"name": "music", "kind": "audio", "clips": [{}]}}]}}}})", clip);
            const auto read = video::read_description(R"({"$format": "video@1", "video": {"width": 64, "height": 36, "fps": 30, "frames": 90, "from": {"card": "sync"},
  "audio": {"timeline": "cut.timeline.xdef.json"}}})", "t");
            expect(fatal(read.has_value())) << (read ? std::string() : read.error().front().text());
            return video::soundtrack(*read, dir);
        };
        // 45 frames (1.5 s) in, from 0.5 s of the piece, a second of it, at half the level, faded in and out over 6 frames.
        const auto heard = track_of(R"({"name": "a", "source": "piece.wav", "at": "45f", "in": "15f", "length": "30f", "level": 0.5, "fade": {"in": "6f", "out": "6f"}})");
        expect(fatal(heard.has_value())) << (heard ? std::string() : heard.error().front().text());
        const auto left = [&](std::size_t sample) { return (*heard)[2 * sample]; };
        const auto piece = [&](std::size_t sample) { return samples[2 * sample]; };
        expect(left(71999) == 0 && left(72000 + 48000) == 0) << "from sample 72000, for a second";
        expect(eq(left(72000 + 24000), 0.5f * piece(24000 + 24000))) << "its middle: the piece's sample 0.5 s on, at half";
        expect(std::abs(left(72000 + 4800) - 0.5f * piece(24000 + 4800) * 0.5f) < 1e-6f) << "half way through the fade in: " << left(72000 + 4800);
        expect(std::abs(left(72000 + 48000 - 1 - 4800) - 0.5f * piece(24000 + 48000 - 1 - 4800) * 0.5f) < 1e-6f) << "half way through the fade out";
        const auto quick = track_of(R"({"name": "a", "source": "piece.wav", "at": "0f", "length": "30f", "speed": 2})");
        expect(fatal(!quick.has_value()));
        expect(quick.error().front().at == "/timeline/tracks/0/clips/0/speed" && quick.error().front().message.contains("own speed")) << quick.error().front().text();
    };

    "what is laid is never read outside itself, and a score is rendered to the film's end, not its clip's"_test = [] {
        const auto dir = scratch_dir("video-edges");
        std::vector<float> samples(2 * 48000, 0.5f);
        const auto bytes = mlibs::signal::write_wav(samples, 48000, 2, true);
        std::ofstream(dir / "piece.wav", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        std::ofstream(dir / "score.music.xdef.json") << R"({"$format": "music@1", "music": {"name": "score", "tempo": 120, "meter": [4, 4],
  "instruments": {"bell": {"patch": "bell", "gain": 0.4}},
  "patterns": {"a": {"instrument": "bell", "step": "1/4", "notes": "C5 E5 G5 C6 |"}},
  "sections": {"s": {"bars": 1, "layers": [{"pattern": "a"}]}},
  "arrangement": {"loop": ["s"]}}})";
        std::ofstream(dir / "cut.timeline.xdef.json") << R"({"$format": "timeline@1", "timeline": {"rate": 30, "sample_rate": 48000,
  "tracks": [{"name": "music", "kind": "audio", "clips": [{"name": "a", "source": "piece.wav", "in": "-15f", "length": "30f"}]}]}})";
        auto film = video::read_description(R"({"$format": "video@1", "video": {"width": 64, "height": 36, "fps": 30, "frames": 30, "from": {"card": "sync"}, "audio": {"timeline": "cut.timeline.xdef.json"}}})", "t");
        expect(fatal(film.has_value()));
        expect(!video::soundtrack(*film, dir).has_value()) << "an `in` before the source's start is refused";

        // Said by a program rather than a document: silence before the recording's start, then the recording.
        film->timeline.clear();
        film->laid = {{.file = "piece.wav", .from = -0.5}};
        const auto late = video::soundtrack(*film, dir);
        expect(fatal(late.has_value())) << (late ? "" : late.error().front().message);
        expect((*late)[2 * 100] == 0 && (*late)[2 * 23999] == 0 && (*late)[2 * 24001] != 0) << (*late)[2 * 100] << " " << (*late)[2 * 24001];
        film->laid = {{.file = "piece.wav", .at = -0.5}};
        const auto early = video::soundtrack(*film, dir);
        expect(fatal(early.has_value()));
        expect((*early)[0] != 0 && (*early)[2 * 23999] != 0 && (*early)[2 * 24001] == 0) << "what began before the film is heard from where the film does";

        // A score laid with a clip as long as anyone likes costs the film's length, and sounds the same.
        film->laid = {{.file = "score.music.xdef.json", .fade_out = 0.25}};
        const auto whole = video::soundtrack(*film, dir);
        film->laid = {{.file = "score.music.xdef.json", .to = 1e9, .fade_out = 0.25}};
        const auto endless = video::soundtrack(*film, dir);
        expect(fatal(whole.has_value() && endless.has_value()));
        expect(std::ranges::any_of(*whole, [](float sample) { return sample != 0; }));
        const auto loudest = [](const std::vector<float>& track, std::size_t from, std::size_t to) {
            float most = 0;
            for (std::size_t at = from; at < to; ++at) most = std::max(most, std::abs(track[2 * at]));
            return most;
        };
        expect((*endless)[2 * 30000] == (*whole)[2 * 30000]) << "the same samples";
        expect(loudest(*whole, 47000, 48000) < 0.5f * loudest(*endless, 47000, 48000)) << "a fade is the clip's own end's, and this one's is far off";
        // … and from a point within it, the same samples that much on.
        film->laid = {{.file = "score.music.xdef.json", .from = 0.25, .to = 1e9}};
        const auto on = video::soundtrack(*film, dir);
        film->laid = {{.file = "score.music.xdef.json", .to = 1e9}};
        const auto from_start = video::soundtrack(*film, dir);
        expect(fatal(on.has_value() && from_start.has_value()));
        expect((*on)[2 * 1000] == (*from_start)[2 * 13000]) << (*on)[2 * 1000] << " " << (*from_start)[2 * 13000];
    };

    "a film cut from shots: each opened when it is come to, its frames in place, a dissolve the light of two; written back as itself"_test = [] {
        const auto read = video::read_description(R"({"$format": "video@1", "video": {"width": 4, "height": 2, "fps": 10, "from": {"cut": [
            {"animation": "a.animation.xdef.json", "seconds": 1}, {"animation": "b.animation.xdef.json", "seconds": 1, "start": 2}, {"animation": "c.animation.xdef.json", "seconds": 1, "dissolve": 0.4}]}}})", "cut");
        expect(fatal(read.has_value()));
        const auto again = video::read_description(video::write_description(*read), "again");
        expect(again && *again == *read);
        expect(eq(video::cut_frames(*read), std::int64_t{26}));
        // Each shot one grey, and which frame of it was asked for.
        struct Grey final : video::FrameSource {
            imageio::Image              image;
            std::vector<std::int64_t>*  asked;
            Grey(std::uint8_t level, std::vector<std::int64_t>& into) : image(solid(4, 2, level, level, level)), asked(&into) {}
            std::expected<imageio::View, std::string> frame(std::int64_t index) override { return asked->push_back(index), imageio::view(image); }
        };
        std::map<std::string, std::vector<std::int64_t>> asked;
        std::vector<std::string> opened;
        const auto film = video::cut_source(*read, [&](const video::Description& shot, std::int64_t) -> std::expected<std::unique_ptr<video::FrameSource>, std::string> {
            opened.push_back(std::format("{} {}", shot.source, shot.frames));
            return std::make_unique<Grey>(static_cast<std::uint8_t>(shot.source.starts_with('a') ? 0 : shot.source.starts_with('b') ? 40 : 240), asked[shot.source]);
        });
        std::vector<int> greys;
        for (std::int64_t index = 0; index < 26; ++index) {
            const auto drawn = film->frame(index);
            expect(fatal(drawn.has_value()));
            greys.push_back(drawn->rgba[0]);
        }
        expect(greys[0] == 0 && greys[9] == 0 && greys[10] == 40 && greys[15] == 40 && greys[20] == 240 && greys[25] == 240);
        expect(greys[16] > 40 && greys[17] > greys[16] && greys[18] > greys[17] && greys[19] > greys[18] && greys[19] < 240) << greys[16] << greys[17] << greys[18] << greys[19];
        expect(eq(opened, std::vector<std::string>{"a.animation.xdef.json 10", "b.animation.xdef.json 30", "c.animation.xdef.json 10"}));
        expect(asked["b.animation.xdef.json"].front() == 20 && asked["b.animation.xdef.json"].back() == 29) << "from its start";
        expect(!film->frame(26).has_value());
        // One asked in its middle, nothing begun before it; what is refused names the shot, not all it is written with.
        struct InOrder final : video::FrameSource {
            imageio::Image image = solid(4, 2, 9, 9, 9);
            std::int64_t   next = -1;
            void begin(std::int64_t index) override { next = index; }
            std::expected<imageio::View, std::string> frame(std::int64_t index) override {
                if (next >= 0 && index != next) return std::unexpected(std::format("frame {} after {}", index, next));
                return next = index + 1, imageio::view(image);
            }
        };
        const auto still = video::cut_source(*read, [](const video::Description&, std::int64_t) { return std::make_unique<InOrder>(); });
        expect(still->frame(7).has_value());
        const auto back = still->frame(5);
        expect(fatal(!back.has_value()));
        expect(eq(back.error(), std::string("shot 1, a.animation.xdef.json: frame 5 after 8")));
        for (std::int64_t index = 8; index < 26; ++index) {
            const auto drawn = still->frame(index);
            expect(fatal(drawn.has_value())) << (drawn ? "" : drawn.error());
        }
        const auto wrong = video::read_description(R"({"$format": "video@1", "video": {"from": {"cut": [{"animation": "a", "dissolve": 1}, {"seconds": 1}]}}})", "wrong");
        expect(!wrong && wrong.error().size() == 2);
        // A source that only goes forward says so: an earlier frame of its shot opens it again, at that frame.
        struct Onward final : video::FrameSource {
            imageio::Image image = solid(4, 2, 9, 9, 9);
            std::int64_t   last = -1;
            [[nodiscard]] bool forward_only() const noexcept override { return true; }
            std::expected<imageio::View, std::string> frame(std::int64_t index) override {
                if (index < last) return std::unexpected(std::format("frame {} after {}", index, last));
                return last = index, imageio::view(image);
            }
        };
        std::vector<std::int64_t> firsts;
        const auto again_opened = video::cut_source(
            *read, [&](const video::Description&, std::int64_t first) { return firsts.push_back(first), std::make_unique<Onward>(); }, [](const video::Description&) { return false; });
        for (const std::int64_t index : {7, 8, 5, 6, 12}) expect(fatal(again_opened->frame(index).has_value())) << index;
        expect(eq(firsts, std::vector<std::int64_t>{7, 5, 22})) << "opened at the first frame wanted of its own";
    };

    "a film of sources of several kinds: each shot's `with` kept as written, written back to the same bytes"_test = [] {
        constexpr std::string_view two = R"({"$format": "video@1", "video": {"width": 4, "height": 2, "fps": 10, "from": {"cut": [
            {"animation": "a.animation.xdef.json", "seconds": 1},
            {"work": "making/bench.timeline.xdef.json", "start": 12, "seconds": 6, "dissolve": 0.5, "with": {"theme": "dark", "language": "zh", "shown": "full", "pace": 1.5}}]}}})";
        const auto read = video::read_description(two, "two");
        expect(fatal(read.has_value())) << (read ? "" : read.error().front().text());
        expect(read->cut.size() == 2 && read->cut[0].kind == "animation" && read->cut[0].with.empty());
        expect(read->cut[1].kind == "work" && read->cut[1].source == "making/bench.timeline.xdef.json" && read->cut[1].start == 12);
        expect(eq(read->cut[1].with, std::string(R"({"theme":"dark","language":"zh","shown":"full","pace":1.5})")));
        const std::string written = video::write_description(*read);
        const auto again = video::read_description(written, "again");
        expect(fatal(again.has_value())) << written;
        expect(*again == *read && video::write_description(*again) == written) << written;
        const auto one = video::read_description(R"({"$format": "video@1", "video": {"from": {"work": "w.timeline.xdef.json", "with": {"pace": 2}}}})", "one");
        expect(fatal(one.has_value())) << (one ? "" : one.error().front().text());
        expect(one->from == video::FramesFrom::source && one->kind == "work" && one->with == R"({"pace":2})" && one->frames == 0) << "as long as its source";
        const auto back = video::read_description(video::write_description(*one), "back");
        expect(back && *back == *one);
        // What is no source's, and a word of a shot's own misspelt.
        const auto carded = video::read_description(R"({"$format": "video@1", "video": {"seconds": 1, "from": {"card": "sync", "with": {}}}})", "carded");
        expect(!carded && carded.error().front().message.contains("reads no `with`")) << (carded ? "" : carded.error().front().message);
        const auto misspelt = video::read_description(R"({"$format": "video@1", "video": {"from": {"cut": [{"animation": "a", "secconds": "2"}]}}})", "misspelt");
        expect(fatal(!misspelt.has_value()));
        const mlibs::json::Problem& said = misspelt.error().front();
        expect(said.message.contains("`animation` and `secconds`") && said.hint.contains("did you mean `seconds`") && said.at == "/video/from/cut/0/secconds")
            << said.text();
    };

    "a film that holds its shots, its piece and its bank: read, written back as itself, heard as from their files"_test = [] {
        const auto dir = scratch_dir("video-held");
        constexpr std::string_view bank = R"({"tick":{"layers":[{"wave":"sine","length":0.05,"pitch":880,"gain":0.5}]}})";
        std::ofstream(dir / "bank.sound.xdef.json") << video::content_snapshot("sound", bank);
        const auto film = [&](std::string_view sounds) {
            return std::format(R"({{"$format": "video@1", "video": {{"fps": 24, "seconds": 1, "from": {{"cut": [{{"animation": {{"size":[64,36],"program":{{"do":"wait","duration":1}}}}, "seconds": 1}}]}}, "audio": {{"sounds": {}, "cues": [{{"sound": "tick", "at": 0.1}}]}}}}}})", sounds);
        };
        const auto held = video::read_description(film(bank), "film"), named = video::read_description(film(R"("bank.sound.xdef.json")"), "film");
        expect(fatal(held.has_value() && named.has_value())) << (held ? "" : held.error().front().message);
        expect(video::is_content(held->sounds) && !video::is_content(named->sounds) && video::is_content(held->cut.front().source));
        const auto again = video::read_description(video::write_description(*held), "again");
        expect(again && *again == *held);
        const auto one = video::soundtrack(*held, dir), other = video::soundtrack(*named, dir);
        expect(fatal(one.has_value() && other.has_value())) << (one ? "" : one.error().front().message);
        expect(*one == *other && std::ranges::any_of(*one, [](float sample) { return sample != 0; })) << "the same sound, to the bit";
        const auto wrong = video::read_description(film(R"({"tick":{"layers":[{"wave":"cube"}]}})"), "film");
        const auto refused = video::soundtrack(*wrong, dir);
        expect(!refused && refused.error().front().file == "the film's sound") << (refused ? "" : refused.error().front().file);
    };

    "what a film's sounds are heard through: a room answers after the sound has ended, and is written back as it was read"_test = [] {
        const auto dir = scratch_dir("video-room");
        std::ofstream(dir / "bank.sound.xdef.json") << R"({"$format": "sound@1", "sound": {"tick": {"layers": [{"wave": "sine", "length": 0.05, "pitch": 880, "envelope": {"attack": 0.001, "decay": 0.04, "sustain": 0, "release": 0.005}, "gain": 0.5}]}}})";
        const auto track_of = [&](std::string_view effects) {
            const auto read = video::read_description(std::format(R"({{"$format": "video@1", "video": {{"fps": 24, "seconds": 1, "from": {{"card": "sync"}}, "audio": {{"sounds": "bank.sound.xdef.json", "cues": [{{"sound": "tick", "at": 0.1}}]{}}}}}}})", effects), "room");
            expect(fatal(read.has_value())) << (read ? "" : read.error().front().message);
            const auto again = video::read_description(video::write_description(*read), "again");
            expect(again && *again == *read);
            auto track = video::soundtrack(*read, dir);
            expect(fatal(track.has_value())) << (track ? "" : track.error().front().message);
            float after = 0;  // the loudest once the tick itself is over
            for (std::size_t at = 2 * 48000 / 4; at < track->size(); ++at) after = std::max(after, std::abs((*track)[at]));
            return after;
        };
        expect(track_of("") < 1e-4f && track_of(R"(, "effects": [{"kind": "reverb", "size": 0.9, "wet": 0.5}])") > 1e-3f);
        const auto wrong = video::read_description(R"({"$format": "video@1", "video": {"seconds": 1, "from": {"card": "sync"}, "audio": {"effects": [{"kind": "cave"}]}}})", "wrong");
        expect(!wrong && wrong.error().front().at == "/video/audio/effects/0/kind");
    };

    "a recording laid under a film: the part asked, where it is asked, its ends faded, the whole held under the ceiling"_test = [] {
        const auto dir = scratch_dir("video-laid");
        // A second of one level on the left and half of it on the right, then a second of nothing.
        std::vector<float> samples(2 * 2 * 48000, 0.0f);
        for (std::size_t at = 0; at < 48000; ++at) samples[2 * at] = 0.4f, samples[2 * at + 1] = 0.2f;
        const auto bytes = mlibs::signal::write_wav(samples, 48000, 2, true);
        std::ofstream(dir / "tone.wav", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        const auto track_of = [&](std::string_view laid) {
            const auto read = video::read_description(std::format(R"({{"$format": "video@1", "video": {{"fps": 24, "seconds": 2, "from": {{"card": "sync"}}, "audio": {{"laid": [{}]}}}}}})", laid), "laid");
            expect(fatal(read.has_value()));
            const auto again = video::read_description(video::write_description(*read), "again");
            expect(again && *again == *read);
            auto track = video::soundtrack(*read, dir);
            expect(fatal(track.has_value())) << (track ? "" : track.error().front().message);
            return *track;
        };
        const auto heard = track_of(R"({"file": "tone.wav", "at": 0.5, "from": 0.25, "to": 0.75, "fade_in": 0.1, "fade_out": 0.1, "gain": 2})");
        const auto at = [&](const std::vector<float>& track, double seconds) { return track[2 * static_cast<std::size_t>(seconds * 48000)]; };
        expect(at(heard, 0.49) == 0 && at(heard, 1.01) == 0) << "only where it is laid";
        expect(std::abs(at(heard, 0.75) - 0.8f) < 1e-4f && std::abs(at(heard, 0.55) - 0.4f) < 1e-3f && std::abs(at(heard, 0.95) - 0.4f) < 1e-3f);
        const auto loud = track_of(R"({"file": "tone.wav", "gain": 4})");
        float most = 0;
        for (const float one : loud) most = std::max(most, std::abs(one));
        expect(most <= 0.8401f && most > 0.8f) << most;
        expect(std::abs(loud[2 * 24000 + 1] / loud[2 * 24000] - 0.5f) < 1e-3f) << "both sides by the same gain";
        const auto missing = video::read_description(R"({"$format": "video@1", "video": {"seconds": 1, "from": {"card": "sync"}, "audio": {"laid": [{"file": "none.wav"}]}}})", "missing");
        expect(missing && !video::soundtrack(*missing, dir).has_value());
    };
}};
