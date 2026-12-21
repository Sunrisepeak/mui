// mlibs.signal's side of py/beats.py: beats and onsets of real recordings against their annotations,
// beside librosa there. The corpus is GuitarSet (Xi et al., ISMIR 2018; CC BY 4.0, Zenodo record
// 3371780): solo guitar played to a click, comping and soloing in five styles by six players; its
// beats are the click's, its onsets every note of every string (a hexaphonic pickup). A third of its
// 360 excerpts, every third by name — sixty accompaniments and sixty solos — are fetched once into
// DIR (the members alone, by range requests into the two archives: curl, then gzip to inflate them)
// and analysed here.
//
// Scored as MIREX and mir_eval score them, the same on both sides: a beat within 70 ms of an
// annotated one, beats before 5 s left out on both lists; an onset within 50 ms, the annotated ones
// of all strings merged with those under 30 ms after the one before dropped (a strum is one onset);
// each found event matched once; the F-measure of each excerpt, then their mean.
//
//   omui-bench-beats --corpus DIR [--fetch]   one JSON line: the mean F-measures and how often the
//                                             tempo was right
//   omui-bench-beats --corpus DIR --each      a line an excerpt besides
import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.json;
import mlibs.signal;
import meng.audio;

namespace {

namespace fs = std::filesystem;
constexpr std::string_view record = "https://zenodo.org/api/records/3371780/files/";
constexpr std::string_view annotations_zip = "annotation.zip", audio_zip = "audio_mono-mic.zip";
constexpr std::size_t every = 3;  // of the 360 excerpts sorted by name, one in three

std::string utf8(const fs::path& path) {
    return mcpplibs::os::fs::utf8(path);
}

std::optional<std::string> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string{std::istreambuf_iterator<char>(in), {}};
}

bool write_file(const fs::path& path, std::string_view bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

// Bytes [first, last] of `url`, or the whole file without a range (by curl, through a scratch file).
std::optional<std::string> fetch(std::string_view url, const fs::path& scratch, std::optional<std::pair<std::uint64_t, std::uint64_t>> range = {}) {
    const auto curl = mcpplibs::os::env::find_executable("curl");
    if (!curl)
        return std::nullopt;
    mcpplibs::os::process::spawn_options options;
    options.program = *curl;
    options.args = {"-fsSL", "--retry", "3", "--max-time", "600", "-o", utf8(scratch)};
    if (range)
        options.args.insert(options.args.end(), {"-r", std::format("{}-{}", range->first, range->second)});
    options.args.emplace_back(url);
    const auto ran = mcpplibs::os::process::run(std::move(options));
    if (!ran || ran->status.shell_code() != 0)
        return std::nullopt;
    auto bytes = read_file(scratch);
    std::error_code ignored;
    fs::remove(scratch, ignored);
    return bytes;
}

std::uint32_t le(std::string_view bytes, std::size_t at, int count) {
    std::uint32_t value = 0;
    for (int index = count - 1; index >= 0; --index)
        value = value << 8 | static_cast<std::uint8_t>(bytes[at + static_cast<std::size_t>(index)]);
    return value;
}

// An archive's member as its central directory lists it.
struct Member {
    std::string name;
    std::uint32_t method = 0, crc = 0, packed = 0, size = 0, offset = 0;
};

// The members of the zip archive at `url`: its end record from the last 64 KiB, then its directory.
std::optional<std::vector<Member>> directory(std::string_view url, const fs::path& scratch, std::uint64_t length) {
    const std::uint64_t tail = std::min<std::uint64_t>(length, 66000);
    const auto end = fetch(url, scratch, std::pair{length - tail, length - 1});
    if (!end)
        return std::nullopt;
    const auto found = end->rfind(std::string_view("PK\x05\x06", 4));
    if (found == std::string::npos || found + 22 > end->size())
        return std::nullopt;
    const std::uint32_t size = le(*end, found + 12, 4), offset = le(*end, found + 16, 4);
    const auto listing = fetch(url, scratch, std::pair{std::uint64_t{offset}, std::uint64_t{offset} + size - 1});
    if (!listing)
        return std::nullopt;
    std::vector<Member> out;
    for (std::size_t at = 0; at + 46 <= listing->size() && le(*listing, at, 4) == 0x02014b50;) {
        Member member;
        member.method = le(*listing, at + 10, 2), member.crc = le(*listing, at + 16, 4);
        member.packed = le(*listing, at + 20, 4), member.size = le(*listing, at + 24, 4), member.offset = le(*listing, at + 42, 4);
        const std::uint32_t name = le(*listing, at + 28, 2), extra = le(*listing, at + 30, 2), comment = le(*listing, at + 32, 2);
        member.name = listing->substr(at + 46, name);
        out.push_back(std::move(member));
        at += 46 + name + extra + comment;
    }
    return out;
}

// A member's bytes: its local header read for where the data starts, the data inflated (a raw
// deflate stream is a gzip member's body: given the zip's CRC and size as the gzip trailer, `gzip -d`
// inflates and checks it).
std::optional<std::string> extract(std::string_view url, const fs::path& scratch, const Member& member) {
    const auto bytes = fetch(url, scratch, std::pair{std::uint64_t{member.offset}, std::uint64_t{member.offset} + 30 + 1024 + member.packed});
    if (!bytes || bytes->size() < 30 || le(*bytes, 0, 4) != 0x04034b50)
        return std::nullopt;
    const std::size_t start = 30 + le(*bytes, 26, 2) + le(*bytes, 28, 2);
    if (start + member.packed > bytes->size())
        return std::nullopt;
    const std::string_view data(bytes->data() + start, member.packed);
    if (member.method == 0)
        return std::string(data);
    const auto gzip = mcpplibs::os::env::find_executable("gzip");
    if (member.method != 8 || !gzip)
        return std::nullopt;
    std::string wrapped("\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\xff", 10);
    wrapped += data;
    for (const std::uint32_t word : {member.crc, member.size})
        for (int shift = 0; shift < 32; shift += 8)
            wrapped.push_back(static_cast<char>(word >> shift & 0xffu));
    const fs::path packed = fs::path(scratch).replace_extension(".gz");
    if (!write_file(packed, wrapped))
        return std::nullopt;
    mcpplibs::os::process::spawn_options options;
    options.program = *gzip;
    options.args = {"-dfk", utf8(packed)};
    const auto ran = mcpplibs::os::process::run(std::move(options));
    std::error_code ignored;
    fs::remove(packed, ignored);
    const fs::path inflated = fs::path(packed).replace_extension();
    auto out = ran && ran->status.shell_code() == 0 ? read_file(inflated) : std::nullopt;
    fs::remove(inflated, ignored);
    return out;
}

std::optional<std::uint64_t> length_of(std::string_view url, const fs::path& scratch) {
    const auto curl = mcpplibs::os::env::find_executable("curl");
    if (!curl)
        return std::nullopt;
    mcpplibs::os::process::spawn_options options;
    options.program = *curl;
    options.args = {"-fsSLI", "--max-time", "60", std::string(url)};
    (void)scratch;
    const auto ran = mcpplibs::os::process::run(std::move(options));
    if (!ran || ran->status.shell_code() != 0)
        return std::nullopt;
    std::optional<std::uint64_t> length;
    for (const auto part : std::views::split(std::string_view(ran->out), '\n')) {
        std::string line(std::string_view(part.begin(), part.end()));
        std::ranges::transform(line, line.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        constexpr std::string_view key = "content-length:";
        if (line.starts_with(key)) {
            std::uint64_t value = 0;
            const auto text = std::string_view(line).substr(key.size());
            const auto first = text.find_first_not_of(' ');
            if (first != std::string_view::npos && std::from_chars(text.data() + first, text.data() + text.size(), value).ec == std::errc{})
                length = value;  // the last one: after the redirects
        }
    }
    return length;
}

// The excerpts' names (without extension), every third by name: an accompaniment and a solo in turn.
std::vector<std::string> chosen(const std::vector<Member>& annotations) {
    std::vector<std::string> names;
    for (const auto& member : annotations)
        if (member.name.ends_with(".jams"))
            names.push_back(member.name.substr(0, member.name.size() - 5));
    std::ranges::sort(names);
    std::vector<std::string> out;
    for (std::size_t at = 0; at < names.size(); at += every)
        out.push_back(names[at]);
    return out;
}

int fetch_corpus(const fs::path& dir) {
    std::error_code error;
    fs::create_directories(dir, error);
    const fs::path scratch = dir / "fetching.part";
    std::vector<Member> annotations, audio;
    for (const auto& [name, members] : {std::pair{annotations_zip, &annotations}, std::pair{audio_zip, &audio}}) {
        const std::string url = std::string(record) + std::string(name) + "/content";
        const auto length = length_of(url, scratch);
        const auto listed = length ? directory(url, scratch, *length) : std::nullopt;
        if (!listed) {
            std::println(std::cerr, "omui-bench-beats: {}'s directory could not be read", name);
            return 1;
        }
        *members = *listed;
    }
    const auto names = chosen(annotations);
    std::size_t fetched = 0;
    for (const auto& name : names) {
        for (const auto& [archive, members, member_name, file] :
             {std::tuple{annotations_zip, &annotations, name + ".jams", name + ".jams"}, std::tuple{audio_zip, &audio, name + "_mic.wav", name + ".wav"}}) {
            if (fs::exists(dir / file, error))
                continue;
            const auto found = std::ranges::find(*members, member_name, &Member::name);
            const std::string url = std::string(record) + std::string(archive) + "/content";
            const auto bytes = found == members->end() ? std::nullopt : extract(url, scratch, *found);
            if (!bytes || !write_file(dir / file, *bytes)) {
                std::println(std::cerr, "omui-bench-beats: {} could not be fetched from {}", member_name, archive);
                return 1;
            }
            ++fetched;
        }
    }
    std::println(std::cerr, "omui-bench-beats: {} excerpts in {} ({} files fetched now)", names.size(), utf8(dir), fetched);
    return 0;
}

// The annotated beats and onsets of an excerpt (its .jams).
struct Truth {
    std::vector<double> beats, onsets;
};

std::optional<Truth> truth_of(const fs::path& file) {
    const auto text = read_file(file);
    if (!text)
        return std::nullopt;
    const auto document = mlibs::json::Document::parse(*text, utf8(file));
    if (!document)
        return std::nullopt;
    Truth out;
    for (const auto& annotation : document->root()["annotations"].items()) {
        const std::string space = annotation["namespace"].text().value_or("");
        if (space != "beat_position" && space != "note_midi")
            continue;
        for (const auto& item : annotation["data"].items())
            if (const auto time = item["time"].number())
                (space == "beat_position" ? out.beats : out.onsets).push_back(*time);
    }
    std::ranges::sort(out.beats);
    std::ranges::sort(out.onsets);
    // A strum is one onset: an annotated onset within 30 ms after the one kept before it is dropped.
    std::vector<double> merged;
    for (const double time : out.onsets)
        if (merged.empty() || time - merged.back() >= 0.03)
            merged.push_back(time);
    out.onsets = std::move(merged);
    return out;
}

// mir_eval's F-measure: each found event matched to at most one annotated within `window` (the
// earliest unmatched one: the most matches, both lists being in order).
double f_measure(std::vector<double> wanted, std::vector<double> found, double window) {
    if (wanted.empty() && found.empty())
        return 1;
    if (wanted.empty() || found.empty())
        return 0;
    std::ranges::sort(wanted), std::ranges::sort(found);
    std::size_t hits = 0, next = 0;
    for (const double time : wanted) {
        while (next < found.size() && found[next] < time - window)
            ++next;
        if (next < found.size() && found[next] <= time + window)
            ++hits, ++next;
    }
    if (hits == 0)
        return 0;
    const double precision = static_cast<double>(hits) / static_cast<double>(found.size());
    const double recall = static_cast<double>(hits) / static_cast<double>(wanted.size());
    return 2 * precision * recall / (precision + recall);
}

std::vector<double> after(std::vector<double> times, double seconds) {
    std::erase_if(times, [&](double time) { return time < seconds; });
    return times;
}

std::vector<double> times_of(std::span<const mlibs::signal::Event> events) {
    std::vector<double> out;
    for (const auto& event : events)
        out.push_back(event.seconds);
    return out;
}

int evaluate(const fs::path& dir, bool each) {
    std::vector<std::string> names;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(dir, error))
        if (entry.path().extension() == ".jams")
            names.push_back(entry.path().stem().string());
    std::ranges::sort(names);
    if (names.empty()) {
        std::println(std::cerr, "omui-bench-beats: no excerpts in {} (--fetch)", utf8(dir));
        return 1;
    }
    double beat_sum = 0, onset_sum = 0, seconds = 0, spent = 0;
    std::size_t tempo_right = 0;
    for (const auto& name : names) {
        const auto truth = truth_of(dir / (name + ".jams"));
        const auto bytes = read_file(dir / (name + ".wav"));
        if (!truth || !bytes) {
            std::println(std::cerr, "omui-bench-beats: {} could not be read", name);
            return 1;
        }
        const auto recording = meng::audio::read_wav(std::as_bytes(std::span(*bytes)));
        if (!recording) {
            std::println(std::cerr, "omui-bench-beats: {}: {}", name, recording.error());
            return 1;
        }
        const mlibs::signal::Audio audio{recording->samples, static_cast<double>(recording->rate), 1};
        const auto begun = std::chrono::steady_clock::now();
        const auto heard = mlibs::signal::analyze(audio);
        spent += std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count();
        seconds += audio.seconds();
        const double beat = f_measure(after(truth->beats, 5), after(times_of(heard.beats), 5), 0.07);
        const double onset = f_measure(truth->onsets, times_of(heard.onsets), 0.05);
        // The annotated tempo: the click's period, the median step between its beats.
        std::vector<double> steps;
        for (std::size_t at = 1; at < truth->beats.size(); ++at)
            steps.push_back(truth->beats[at] - truth->beats[at - 1]);
        std::ranges::sort(steps);
        const double annotated = steps.empty() ? 0 : 60 / steps[steps.size() / 2];
        const bool right = std::abs(heard.tempo.bpm - annotated) <= 0.04 * annotated;
        tempo_right += right;
        beat_sum += beat, onset_sum += onset;
        if (each)
            std::println(R"({{"excerpt":"{}","beat_f_measure":{:.4f},"onset_f_measure":{:.4f},"tempo":{:.2f},"annotated_tempo":{:.2f}}})", name, beat, onset,
                         heard.tempo.bpm, annotated);
    }
    const auto count = static_cast<double>(names.size());
    std::println(R"({{"analyser":"mlibs.signal","scene":"guitarset-120","excerpts":{},"beat_f_measure":{:.4f},"onset_f_measure":{:.4f},"tempo_within_4_percent":{:.4f},"seconds_analysed_per_second":{:.1f}}})",
                 names.size(), beat_sum / count, onset_sum / count, static_cast<double>(tempo_right) / count, seconds / spent);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Option;
    const auto line = App("omui-bench-beats")
        .description("mlibs.signal's beats and onsets of GuitarSet's recordings against their annotations")
        .option(Option("corpus").takes_value().value_name("DIR").help("where the 120 excerpts are (fetched into it with --fetch)"))
        .option(Option("fetch").help("fetch the excerpts not in DIR yet (curl, by range requests into Zenodo's archives)"))
        .option(Option("each").help("a line an excerpt besides the means"));
    auto parsed = line.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error())
            return 0;
        std::println(std::cerr, "omui-bench-beats: {}", parsed.error().message);
        return 2;
    }
    const auto dir = parsed->value("corpus");
    if (!dir) {
        std::println(std::cerr, "omui-bench-beats: --corpus DIR (omui-bench-beats --help)");
        return 2;
    }
    if (parsed->is_flag_set("fetch"))
        if (const int fetched = fetch_corpus(fs::path(*dir)); fetched != 0)
            return fetched;
    return evaluate(fs::path(*dir), parsed->is_flag_set("each"));
}
