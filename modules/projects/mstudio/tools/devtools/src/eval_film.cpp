// eval film (the plan 2026-12-21's EV1): the same short animations asked, in the same words, of a fresh agent with each
// tool — hanim's command, which teaches itself; another tool installed and working, with its own public skill in the
// agent's directory. Each trial has an empty directory of its own and the same leave: its shell, and its files. What it
// leaves is graded by its frames alone, read back by ffmpeg: the size, the rate and the length; then, at the moments a
// task names, what stands out of the background — where its middle is, how much of it, of what colour, in how many
// pieces. Each trial is a line of film.eval.xdef.jsonl: what held, the commands, the turns, the fresh tokens, the time.
//
// A set (tests/eval/film/<set>.filmtask.xdef.json): `tools` by name {intro, home (the variable naming where the tool is
// installed), path?, files? ({home} in each)}, `ask` (said after every goal),
// `tasks` [{id, goal, seconds, samples [{at, centre, within, colour, area, count, at_most, shown, above}]}].
module mstudio.devtools.eval;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.devtools.repos;
import mlibs.devtools.run;

// The process runner (mlibs.devtools), named beside this namespace: within it `run` is the command's function.
namespace mstudio::devtools {
namespace repos = mlibs::devtools::repos;
namespace run = mlibs::devtools::run;
}

namespace mstudio::devtools::eval {

namespace {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;
using nlohmann::json;
using nlohmann::ordered_json;

using Pixel = std::array<int, 3>;

Pixel colour_of(std::string_view hex) {
    Pixel out{};
    for (std::size_t part = 0; part < 3 && hex.size() >= 7; ++part) (void)std::from_chars(hex.data() + 1 + part * 2, hex.data() + 3 + part * 2, out[part], 16);
    return out;
}
int apart(const Pixel& one, const Pixel& other) { return std::max({std::abs(one[0] - other[0]), std::abs(one[1] - other[1]), std::abs(one[2] - other[2])}); }

// A film's frames, as they are played.
struct Film {
    int width = 0, height = 0;            // its frames' as they are looked at
    int made_width = 0, made_height = 0;  // … as it was made
    double rate = 0, seconds = 0;  // its shortest frame's (one that does not change may be kept as one, longer), and how long it plays
    std::string frames;  // rgba, thirty a second as it plays
    [[nodiscard]] std::size_t frame_bytes() const { return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4; }
    [[nodiscard]] std::size_t count() const { return frame_bytes() ? frames.size() / frame_bytes() : 0; }
    // A pixel as it is seen on a white page, where the picture is transparent.
    [[nodiscard]] Pixel at(std::size_t frame, int x, int y) const {
        const std::size_t from = frame * frame_bytes() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
        const int alpha = static_cast<unsigned char>(frames[from + 3]);
        const auto over = [&](std::size_t part) { return (static_cast<unsigned char>(frames[from + part]) * alpha + 255 * (255 - alpha)) / 255; };
        return {over(0), over(1), over(2)};
    }
};

// `rate`: frames a second it is looked at; `wide`: its frames at most so wide (0: as they are) — a long film's, looked at for
// how it moves and not for its pixels.
std::expected<Film, std::string> read_film(const fs::path& directory, int rate, int wide) {
    std::optional<fs::path> file;
    std::error_code error;
    for (const char* name : {"out.mp4", "out.webm", "out.mov", "out.gif", "out.png", "out.apng"})
        if (!file && fs::exists(directory / name, error)) file = directory / name;
    if (!file) return std::unexpected(std::string("no out.mp4, out.webm, out.gif or out.png is there"));
    const auto said = run::program(directory, "ffprobe", {"-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height:packet=pts_time,duration_time", "-of", "json", os::fs::utf8(*file)},
                                   {.timeout = std::chrono::seconds(60)});
    const json probed = said ? json::parse(said->out, nullptr, false) : json();
    if (!said || probed.is_discarded() || !probed.contains("streams") || probed["streams"].empty()) return std::unexpected(std::format("{} is no film ffprobe reads", os::fs::utf8(file->filename())));
    Film film;
    film.width = probed["streams"][0].value("width", 0);
    film.height = probed["streams"][0].value("height", 0);
    film.made_width = film.width, film.made_height = film.height;
    std::vector<double> starts;
    double shortest = 1e9, last = 0;
    for (const auto& packet : probed.value("packets", json::array())) {
        const auto number = [&](const char* name) {
            double value = 0;
            const std::string text = packet.value(name, "0");
            (void)std::from_chars(text.data(), text.data() + text.size(), value);
            return value;
        };
        starts.push_back(number("pts_time"));
        last = std::max(last, starts.back() + number("duration_time"));
    }
    std::ranges::sort(starts);
    for (std::size_t at = 1; at < starts.size(); ++at)
        if (starts[at] - starts[at - 1] > 1e-4) shortest = std::min(shortest, starts[at] - starts[at - 1]);
    film.rate = shortest < 1e8 ? 1 / shortest : 0;
    film.seconds = starts.empty() ? 0 : last - starts.front();
    const fs::path raw = directory / "graded.rgba";
    const auto made = run::program(directory, "ffmpeg", {"-v", "error", "-y", "-i", os::fs::utf8(*file), "-pix_fmt", "rgba", "-vf", wide > 0 ? std::format("fps={},scale={}:-2", rate, wide) : std::format("fps={}", rate), "-f", "rawvideo", os::fs::utf8(raw)},
                                   {.timeout = std::chrono::seconds(600)});
    if (wide > 0 && film.width > wide) film.height = (film.height * wide / film.width + 1) / 2 * 2, film.width = wide;
    film.frames = std::string(os::fs::read(raw).value_or(""));
    fs::remove(raw, error);
    if (!made || film.count() == 0) return std::unexpected(std::format("{} has no frames ffmpeg reads{}", os::fs::utf8(file->filename()), made ? ": " + made->out.substr(0, 200) : std::string()));
    return film;
}

// What stands out of the background in a frame.
struct Seen {
    double x = 0, y = 0;       // its middle
    double area = 0;           // pixels, each counted for how far it is from the background towards the colour asked
    double strength = 0;       // how much of the way the strongest pixel goes
    int pieces = 0;            // parts apart, those of a few pixels left out
    Pixel colour{};            // in the middle of the largest
};
Seen seen_in(const Film& film, std::size_t frame, const Pixel& background, const std::optional<Pixel>& colour) {
    Seen out;
    const auto cells = static_cast<std::size_t>(film.width) * static_cast<std::size_t>(film.height);
    std::vector<int> part(cells, 0);
    const double full = colour ? std::max(1, apart(*colour, background)) : 255.0;
    double weight = 0;
    for (int y = 0; y < film.height; ++y)
        for (int x = 0; x < film.width; ++x) {
            const int off = apart(film.at(frame, x, y), background);
            if (off < 12) continue;
            const double share = std::min(1.0, off / full);
            weight += share, out.x += x * share, out.y += y * share;
            out.strength = std::max(out.strength, share);
            if (off > full * 0.3) part[static_cast<std::size_t>(y) * static_cast<std::size_t>(film.width) + static_cast<std::size_t>(x)] = -1;
        }
    out.area = weight;
    if (weight > 0) out.x = out.x / weight + 0.5, out.y = out.y / weight + 0.5;
    std::size_t largest = 0;
    for (std::size_t from = 0; from < cells; ++from) {
        if (part[from] != -1) continue;
        std::vector<std::size_t> left{from}, held;
        part[from] = out.pieces + 1;
        while (!left.empty()) {
            const std::size_t cell = left.back();
            left.pop_back(), held.push_back(cell);
            const int x = static_cast<int>(cell % static_cast<std::size_t>(film.width)), y = static_cast<int>(cell / static_cast<std::size_t>(film.width));
            for (const auto& [across, down] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                const int nx = x + across, ny = y + down;
                if (nx < 0 || ny < 0 || nx >= film.width || ny >= film.height) continue;
                const std::size_t next = static_cast<std::size_t>(ny) * static_cast<std::size_t>(film.width) + static_cast<std::size_t>(nx);
                if (part[next] == -1) part[next] = out.pieces + 1, left.push_back(next);
            }
        }
        if (held.size() < 6) continue;
        ++out.pieces;
        if (held.size() > largest) {
            largest = held.size();
            double x = 0, y = 0;
            for (const std::size_t cell : held) x += static_cast<double>(cell % static_cast<std::size_t>(film.width)), y += static_cast<double>(cell / static_cast<std::size_t>(film.width));
            out.colour = film.at(frame, static_cast<int>(x / static_cast<double>(held.size())), static_cast<int>(y / static_cast<double>(held.size())));
        }
    }
    return out;
}

// How a film moves, by its frames alone: how many are the same as the one before (a film that stands still, or drops its
// frames), and how many are nothing like it (a cut, a jump) — the mean change of a channel, of 255.
struct Motion {
    double still = 0;       // of its frames
    int jumps = 0;          // changes many times what its frames change by, and large
    double change = 0;      // the median between two frames that differ
};
Motion motion_of(const Film& film) {
    Motion out;
    std::vector<double> changes;
    std::size_t same = 0;
    for (std::size_t frame = 1; frame < film.count(); ++frame) {
        const char *before = film.frames.data() + (frame - 1) * film.frame_bytes(), *now = before + film.frame_bytes();
        std::uint64_t sum = 0;
        for (std::size_t byte = 0; byte < film.frame_bytes(); ++byte) sum += static_cast<std::uint64_t>(std::abs(static_cast<int>(static_cast<unsigned char>(before[byte])) - static_cast<int>(static_cast<unsigned char>(now[byte]))));
        const double change = static_cast<double>(sum) / static_cast<double>(film.frame_bytes());
        if (change < 0.002) ++same;
        else changes.push_back(change);
    }
    if (film.count() > 1) out.still = static_cast<double>(same) / static_cast<double>(film.count() - 1);
    if (changes.empty()) return out;
    std::vector<double> sorted = changes;
    std::ranges::sort(sorted);
    out.change = sorted[sorted.size() / 2];
    out.jumps = static_cast<int>(std::ranges::count_if(changes, [&](double change) { return change > 8 && change > 12 * out.change; }));
    return out;
}

// What a film does not do of what its task asks, a line each.
std::vector<std::string> wrong_in(const Film& film, const json& task, const json& set) {
    std::vector<std::string> out;
    const std::array<int, 2> size{set.contains("size") ? set["size"][0].get<int>() : 480, set.contains("size") ? set["size"][1].get<int>() : 270};
    const double rate = set.value("rate", 30);
    if (film.made_width != size[0] || film.made_height != size[1]) out.push_back(std::format("{}×{}, asked {}×{}", film.made_width, film.made_height, size[0], size[1]));
    if (std::abs(film.rate - rate) > 0.05 * rate) out.push_back(std::format("{:.2f} frames a second, asked {:.0f}", film.rate, rate));
    const double seconds = task.value("seconds", 2.0), within = task.value("within_seconds", 0.12);
    if (std::abs(film.seconds - seconds) > within) out.push_back(std::format("{:.2f} s long, asked {:.0f}", film.seconds, seconds));
    const Pixel background = colour_of(set.value("background", "#ffffff"));
    std::optional<Pixel> colour;
    for (const auto& sample : task.value("samples", json::array()))
        if (sample.contains("colour")) colour = colour_of(sample.value("colour", ""));
    for (const auto& sample : task.value("samples", json::array())) {
        const double at = sample.value("at", 0.0);
        const auto frame = std::min(film.count() - 1, static_cast<std::size_t>(std::lround(at * set.value("rate", 30))));
        const Seen seen = seen_in(film, frame, background, colour);
        const auto say = [&](std::string what) { out.push_back(std::format("at {:.2f} s {}", at, what)); };
        if (sample.contains("centre")) {
            const double x = sample["centre"][0], y = sample["centre"][1], within = sample.value("within", 4.0);
            if (seen.area < 20) say("nothing is there");
            else if (std::hypot(seen.x - x, seen.y - y) > within) say(std::format("its middle is ({:.0f}, {:.0f}), asked ({:.0f}, {:.0f}) within {:.0f}", seen.x, seen.y, x, y, within));
        }
        if (sample.contains("colour") && seen.area >= 20 && apart(seen.colour, colour_of(sample.value("colour", ""))) > 24)
            say(std::format("its colour is #{:02x}{:02x}{:02x}, asked {}", seen.colour[0], seen.colour[1], seen.colour[2], sample.value("colour", "")));
        if (sample.contains("area")) {
            const double area = sample["area"];
            if (seen.area < area * 0.85 || seen.area > area * 1.18) say(std::format("{:.0f} pixels of it, asked about {:.0f}", seen.area, area));
        }
        if (sample.contains("count") || sample.contains("at_most")) {
            const int least = sample.value("count", 0), most = sample.value("at_most", least);
            if (seen.pieces < least || seen.pieces > most) say(std::format("{} are there, asked {}", seen.pieces, least == most ? std::to_string(least) : std::format("{} or {}", least, most)));
        }
        if (sample.contains("shown")) {
            const double least = sample["shown"][0], most = sample["shown"][1];
            if (seen.strength < least || seen.strength > most) say(std::format("it is shown at {:.2f}, asked {:.2f} to {:.2f}", seen.strength, least, most));
        }
        if (sample.contains("above") && seen.y >= sample["above"].get<double>()) say(std::format("its middle is at y {:.0f}, asked above {:.0f}", seen.y, sample["above"].get<double>()));
    }
    return out;
}

std::string within_home(std::string text, const std::string& home) {
    for (std::size_t at = 0; (at = text.find("{home}", at)) != std::string::npos;) text.replace(at, 6, home);
    return text;
}

}  // namespace

int film(const fs::path& root, std::string_view set_name, const FilmTask& options) {
    const fs::path set_path = repos::in_tree(root, "mstudio", "tests/eval/film") / std::format("{}.filmtask.xdef.json", set_name);
    auto set = json::parse(os::fs::read(set_path).value_or(""), nullptr, false);
    // The tools another set describes, by its name.
    if (!set.is_discarded() && set.contains("tools") && set["tools"].is_string())
        set["tools"] = json::parse(os::fs::read(set_path.parent_path() / std::format("{}.filmtask.xdef.json", set["tools"].get<std::string>())).value_or(""), nullptr, false).value("tools", json::object());
    if (set.is_discarded() || !set.contains("tools") || !set["tools"].contains(options.tool)) {
        std::cerr << std::format("mstudio-devtools eval film: {} has no tool `{}`\n", os::fs::utf8(set_path), options.tool);
        return 2;
    }
    const json& tool = set["tools"][options.tool];
    const std::string home = tool.contains("home") ? os::env::get(tool.value("home", "")).value_or("") : std::string();
    if (tool.contains("home") && home.empty()) {
        std::cerr << std::format("mstudio-devtools eval film: `{}` is where {} is installed: name it in {}\n", options.tool, options.tool, tool.value("home", ""));
        return 2;
    }
    // On the agent's PATH before what is there: the tool's own programs.
    std::string path;
    for (const auto& one : tool.value("path", json::array())) path += within_home(one.get<std::string>(), home) + ":";
    path += os::env::get("PATH").value_or("");
    std::ofstream ledger;
    if (!options.dry_run) ledger.open(root / ".agents/docs/evaluation/film.eval.xdef.jsonl", std::ios::binary | std::ios::app);
    int tried = 0, succeeded = 0;
    for (const auto& task : set.value("tasks", json::array())) {
        const std::string id = task.value("id", "");
        if (!options.only.empty() && !std::ranges::contains(options.only, id)) continue;
        for (int trial = 0; trial < options.trials; ++trial) {
            const fs::path work = fs::temp_directory_path() / std::format("film-{}-{}-{}", options.tool, id, std::random_device{}());
            std::error_code error;
            fs::create_directories(work);
            // What the tool comes with (its project, its skills), whole: without it the trial is of something else.
            json files = tool.value("files", json::array());
            for (const auto& each : set.value("assets", json::array())) files.push_back({{"from", os::fs::utf8(root / each.get<std::string>())}, {"to", "."}});  // … and what every tool is given
            for (const auto& each : files) {
                const fs::path from = os::fs::from_utf8(within_home(each.value("from", ""), home)), to = work / each.value("to", ".");
                fs::create_directories(to, error);
                if (!error) fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::copy_symlinks, error);
                if (error) {
                    std::cerr << std::format("mstudio-devtools eval film: {} cannot be put in {}: {}\n", os::fs::utf8(from), os::fs::utf8(to), error.message());
                    return 1;
                }
            }
            const std::string prompt = std::format("{}\n\n{}\n\n{}", tool.value("intro", ""), task.value("goal", ""), set.value("ask", ""));
            const auto began = std::chrono::steady_clock::now();
            auto reply = ask({.agent = options.agent,
                              .directory = work,
                              .tools = {"Bash", "Read", "Write", "Edit", "Glob", "Grep", "Skill"},
                              .extra = {"--disallowedTools", "WebFetch", "WebSearch", "Agent", "--max-turns", std::to_string(set.value("max_turns", 60))},
                              .variables = {{"PATH", path}},
                              .timeout = std::chrono::seconds(set.value("timeout", 1200))},
                             prompt);
            ordered_json record{{"date", run::today()}, {"set", set_name}, {"tool", options.tool}, {"task", id}, {"agent", options.agent}, {"commit", run::commit(root)}};
            record["seconds"] = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - began).count();
            if (!reply) {
                record["outcome"] = "unavailable";
                record["why"] = reply.error().substr(0, 300);
            } else {
                // A task that names no moments is looked at for how it moves; what it is worth is for eyes to say.
                const bool looked = task.value("samples", json::array()).empty();
                const auto left = read_film(work, set.value("rate", 30), looked ? 320 : 0);
                const std::vector<std::string> wrong = left ? wrong_in(*left, task, set) : std::vector{left.error()};
                const Tokens tokens = tokens_of(reply->usage);
                record["outcome"] = wrong.empty() ? "success" : "failure";
                record["wrong"] = wrong;
                if (left && looked) {
                    const Motion motion = motion_of(*left);
                    record["still"] = std::round(motion.still * 1000) / 1000, record["jumps"] = motion.jumps, record["film_seconds"] = std::round(left->seconds * 100) / 100;
                }
                record["steps"] = reply->tools.size();
                record["turns"] = reply->turns;
                record["model"] = reply->model;
                record["tokens"] = tokens.fresh();
                record["usage"] = {{"input", tokens.input}, {"cache_write", tokens.cache_write}, {"cache_read", tokens.cache_read}, {"output", tokens.output}};
                ++tried;
                succeeded += wrong.empty();
            }
            std::cout << std::format("{:<9} {:<16} {} — {} steps, {} fresh tokens, {} s\n", options.tool, id, record.value("outcome", ""), record.value("steps", 0), record.value("tokens", 0),
                                     record.value("seconds", 0));
            for (const auto& each : record.value("wrong", ordered_json::array())) std::cout << "    " << each.get<std::string>() << '\n';
            if (record.contains("why")) std::cout << "    " << record["why"].get<std::string>() << '\n';
            std::cout << std::flush;
            if (options.keep) std::cout << "    kept: " << os::fs::utf8(work) << '\n';
            else fs::remove_all(work, error);
            if (ledger) ledger << ledger_line(record) << '\n' << std::flush;
        }
    }
    if (tried) std::cout << std::format("{} with {}: {} of {}\n", set_name, options.tool, succeeded, tried);
    return tried ? 0 : 1;
}

}  // namespace mstudio::devtools::eval
