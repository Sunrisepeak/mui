// `check states`: each scene's window started, driven at its agent endpoint and captured there. The person's pointer
// is never moved and their keyboard never taken: the input is the window's own (`input`), and the window opens quietly
// where `OMUI_OPEN_AT` says.
module mstudio.devtools.states;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.base64;
import mlibs.devtools.run;
import mlibs.image;
import mlibs.json;
import omui.agent;
import omui.core;
import mlibs.quote;

namespace mstudio::devtools::states {

namespace {

namespace fs = std::filesystem;
namespace run_ = mlibs::devtools::run;
using omui::Value;

constexpr std::string_view states_file = "tools/devtools/editors.states.xdef.json";

// Meng Studio's own directory, from the workspace's: that itself, or where a workspace of several projects has it.
fs::path own_directory(const fs::path& root) {
    const fs::path among = "modules/projects/mstudio";
    return fs::exists(root / among / states_file) ? among : fs::path();
}

struct Box {
    double x = 0, y = 0, width = 0, height = 0;
};

struct Node {
    std::string id;
    std::optional<Box> box;
    std::vector<std::string> state;
};

bool ends_at(std::string_view id, std::string_view suffix) { return id == suffix || (id.size() > suffix.size() && id.ends_with(suffix) && id[id.size() - suffix.size() - 1] == '/'); }

// One window: the program, and the connection to its endpoint.
class Window {
public:
    static std::expected<Window, std::string> start(const fs::path& program, std::vector<std::string> args, const fs::path& agents, const std::string& open_at) {
        std::error_code error;
        fs::remove_all(agents, error);
        fs::create_directories(agents, error);
        args.insert(args.end(), {"--agent-dir", mcpplibs::os::fs::utf8(agents), "--no-devices"});  // its pointer is the test's alone
        mcpplibs::os::process::spawn_options options{.program = program, .args = std::move(args), .env = {{"OMUI_OPEN_AT", open_at}}};
        options.out = mcpplibs::os::process::stdio::null;
        options.err = mcpplibs::os::process::stdio::inherit;
        auto started = mcpplibs::os::process::process::spawn(options);
        if (!started) return std::unexpected(std::format("{} did not start: {}", mcpplibs::os::fs::utf8(program), started.error().message()));
        Window window;
        window.program_ = std::move(*started);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        constexpr std::string_view described = ".endpoint.xdef.json";
        while (std::chrono::steady_clock::now() < until) {
            for (const auto& entry : fs::directory_iterator(agents, error)) {
                const std::string file = mcpplibs::os::fs::utf8(entry.path().filename());
                if (!file.ends_with(described)) continue;
                const std::string name = file.substr(0, file.size() - described.size());
                if (auto client = omui::agent::Client::connect(name, agents)) {
                    window.client_.emplace(std::move(*client));
                    return window;
                }
            }
            if (auto ended = window.program_.try_wait(); ended && *ended) return std::unexpected(std::string("the program ended before it served its window"));
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return std::unexpected(std::string("no agent endpoint within 60 s"));
    }

    // A request's data, or why it was refused or failed.
    std::expected<Value, std::string> ask(Value request) {
        const std::vector<Value> records = client_->call(request, std::chrono::seconds(30));
        std::optional<Value> data;
        std::string why;
        for (const Value& record : records) {
            const Value* kind = record.get("kind");
            if (!kind) continue;
            if (kind->as_string() == "data" && record.get("data")) data = *record.get("data");
            if (kind->as_string() == "error" && record.get("text")) why = std::string(record.get("text")->as_string());
            if (kind->as_string() == "result") {
                const Value* code = record.get("exitCode");
                if (code && code->as_int() != 0) return std::unexpected(why.empty() ? record.json() : why);
                return data.value_or(Value{});
            }
        }
        return std::unexpected(why.empty() ? std::string("no result") : why);
    }

    std::expected<std::vector<Node>, std::string> nodes() {
        auto answer = ask(Value{}.set("op", "snapshot").set("children_limit", 0));
        if (!answer) return std::unexpected(answer.error());
        std::vector<Node> out;
        const Value* listed = answer->get("nodes");
        if (!listed || !listed->list()) return std::unexpected(std::string("a snapshot with no nodes"));
        for (const Value& one : *listed->list()) {
            Node node{.id = std::string(one.get("id") ? one.get("id")->as_string() : "")};
            if (const Value* box = one.get("bounds"); box && box->list() && box->list()->size() == 4)
                node.box = Box{(*box->list())[0].as_double(), (*box->list())[1].as_double(), (*box->list())[2].as_double(), (*box->list())[3].as_double()};
            if (const Value* state = one.get("state"); state && state->list())
                for (const Value& word : *state->list()) node.state.emplace_back(word.as_string());
            out.push_back(std::move(node));
        }
        return out;
    }

    // The events given as a person's, then the frames a transition takes to settle.
    std::expected<void, std::string> input(Value::List events) {
        events.push_back(Value{}.set("type", "wait").set("frames", 40));
        auto answer = ask(Value{}.set("op", "input").set("device", "system").set("events", Value(std::move(events))));
        if (!answer) return std::unexpected(answer.error());
        return {};
    }

    // The window where `box` is, with a margin about it: a focus ring stands a little outside its node.
    std::expected<mlibs::image::Image, std::string> capture(const Box& box) {
        constexpr double margin = 6;
        const Value region(Value::List{Value(std::max(0.0, box.x - margin)), Value(std::max(0.0, box.y - margin)), Value(box.width + 2 * margin), Value(box.height + 2 * margin)});
        auto answer = ask(Value{}.set("op", "capture").set("region", region));
        if (!answer) return std::unexpected(answer.error());
        const Value* encoded = answer->get("base64");
        if (!encoded) return std::unexpected(std::string("a capture with no picture"));
        const auto bytes = mlibs::base64::decode(encoded->as_string());
        if (!bytes) return std::unexpected(bytes.error());
        return mlibs::image::decode_png(*bytes);
    }

    // The colour of the theme the window draws with (the `focus` token).
    std::expected<std::array<std::uint8_t, 3>, std::string> focus_colour() {
        auto answer = ask(Value{}.set("op", "describe").set("api", true));
        if (!answer) return std::unexpected(answer.error());
        const Value* api = answer->get("api");
        const Value* tokens = api ? api->get("tokens") : nullptr;
        const Value* colours = tokens ? tokens->get("colors") : nullptr;
        const Value* focus = colours ? colours->get("focus") : nullptr;
        if (!focus || focus->as_string().size() < 7) return std::unexpected(std::string("the window says no `focus` colour"));
        std::array<std::uint8_t, 3> out{};
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const std::string_view hex = std::string_view(focus->as_string()).substr(1 + 2 * channel, 2);
            std::from_chars(hex.data(), hex.data() + hex.size(), out[channel], 16);
        }
        return out;
    }

private:
    mcpplibs::os::process::process program_;  // ended when the window goes
    std::optional<omui::agent::Client> client_;
};

// The node of the window a suffix names: the one with the shortest id.
const Node* find(const std::vector<Node>& nodes, std::string_view suffix) {
    const Node* found = nullptr;
    for (const Node& node : nodes)
        if (ends_at(node.id, suffix) && node.box && node.box->width > 0 && (!found || node.id.size() < found->id.size())) found = &node;
    return found;
}

std::expected<std::pair<double, double>, std::string> place(const std::vector<Node>& nodes, const Node& target, const Point& point) {
    const Node* in = point.of.empty() ? &target : find(nodes, point.of);
    if (!in || !in->box) return std::unexpected(std::format("no node `{}` with a box", point.of));
    return std::pair{in->box->x + in->box->width * point.across, in->box->y + in->box->height * point.down};
}

Value pointer(std::string_view type, std::pair<double, double> at) { return Value{}.set("type", std::string(type)).set("x", at.first).set("y", at.second); }

struct Checked {
    std::string scene, target, state, fault;
    Difference difference;
};

// Where the pointer waits, out of every widget's way.
constexpr std::pair<double, double> corner{2, 2};

struct Run {
    fs::path root, out;
    std::string open_at;
    fs::path workbench;  // the mstudio program (workbench scenes)
    fs::path self;       // this program (a widget's window)
    fs::path plugins;
    bool sheets = false, list = false;
    std::vector<Checked> results;

    std::expected<Window, std::string> open(const Scene& scene, const fs::path& work) {
        if (!scene.widget.empty())
            return Window::start(self, {"check", "states-window", scene.widget}, work / "agents", open_at);
        const fs::path project = work / "project";
        std::error_code error;
        fs::remove_all(project, error);
        fs::create_directories(project, error);
        for (const std::string& file : scene.files) {
            const fs::path from = root / mcpplibs::os::fs::from_utf8(file);
            fs::copy_file(from, project / from.filename(), error);
            if (error) return std::unexpected(std::format("{}: {}", file, error.message()));
        }
        const std::string state = scene.state.empty() ? std::string() : std::format(R"(,"state":{})", scene.state);
        const std::string layout = std::format(R"({{"$format":"workbench@1","workbench":{{"home":"checked","windows":[{{"id":"main","title":"Meng Studio","root":{{"area":"checked","editor":{},"of":{}{}}}}}]}}}})",
                                               mlibs::quote::json(scene.editor), mlibs::quote::json(scene.of), state);
        if (auto written = mcpplibs::os::fs::write_atomic(project / "studio.workbench.xdef.json", layout); !written)
            return std::unexpected(std::string("the layout could not be written"));
        return Window::start(workbench, {"open", "--dir", mcpplibs::os::fs::utf8(project), "--plugins", mcpplibs::os::fs::utf8(plugins), "--agent-mode", "development"}, work / "agents", open_at);
    }

    void note(const Scene& scene, std::string_view target, std::string_view state, std::string fault, Difference difference = {}) {
        if (!fault.empty()) std::cout << std::format("  FAIL {} / {} / {}: {}\n", scene.id, target, state, fault);
        results.push_back({scene.id, std::string(target), std::string(state), std::move(fault), difference});
    }

    void check(const Scene& scene) {
        const fs::path work = out / "work" / scene.id;
        std::cout << std::format("{} ({})\n", scene.id, scene.title);
        auto window = open(scene, work);
        if (!window) return note(scene, "", "", window.error());
        // Until the targets are on screen: a designer is activated once what it designs is opened.
        std::vector<Node> nodes;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (true) {
            auto read = window->nodes();
            if (!read) return note(scene, "", "", read.error());
            nodes = std::move(*read);
            const bool there = std::ranges::all_of(scene.targets, [&](const Target& target) { return find(nodes, target.node) != nullptr; });
            if (there || std::chrono::steady_clock::now() > until) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        const auto focus = window->focus_colour();
        if (!focus) return note(scene, "", "", focus.error());
        for (const Step& step : scene.setup) {
            if (step.press) {
                const Node none;
                const auto at = place(nodes, none, *step.press);
                if (!at) return note(scene, "", "setup", at.error());
                if (auto done = window->input({pointer("click", *at)}); !done) return note(scene, "", "setup", done.error());
            } else {
                const auto request = omui::parse_json(step.ask);
                if (!request) return note(scene, "", "setup", "a request that does not read");
                if (auto done = window->ask(*request); !done) return note(scene, "", "setup", done.error());
                if (auto done = window->input({pointer("move", corner)}); !done) return note(scene, "", "setup", done.error());
            }
            if (auto read = window->nodes()) nodes = std::move(*read);
        }
        if (list)
            for (const Node& node : nodes)
                if (node.box) std::cout << std::format("    {} [{:.0f} {:.0f} {:.0f} {:.0f}]\n", node.id, node.box->x, node.box->y, node.box->width, node.box->height);
        std::vector<std::vector<mlibs::image::Image>> rows;
        for (const Target& target : scene.targets) rows.push_back(states(scene, target, *window, *focus));
        std::erase_if(rows, [](const auto& row) { return row.empty(); });
        if (rows.empty()) return;
        const mlibs::image::Image whole = sheet(rows, 12, 2400);
        std::error_code error;
        fs::create_directories(out / "sheets", error);
        if (auto saved = mlibs::image::save_png(out / "sheets" / std::format("{}.png", scene.id), mlibs::image::view(whole)); !saved)
            std::cout << std::format("  {}: its sheet: {}\n", scene.id, saved.error());
        if (sheets && !scene.sheet.empty()) keep(scene, rows);
    }

    // A designer's sheet in its README's media/: WebP, under 300 KB.
    void keep(const Scene& scene, std::span<const std::vector<mlibs::image::Image>> rows) {
        const fs::path file = root / mcpplibs::os::fs::from_utf8(scene.sheet);
        std::error_code error;
        fs::create_directories(file.parent_path(), error);
        for (const auto& [widest, quality] : {std::pair{1600, 86.0f}, std::pair{1600, 72.0f}, std::pair{1280, 72.0f}, std::pair{960, 70.0f}}) {
            const mlibs::image::Image whole = sheet(rows, 10, widest);
            const auto encoded = mlibs::image::encode_webp(mlibs::image::view(whole), {.quality = quality});
            if (!encoded) return note(scene, "", "sheet", encoded.error());
            if (encoded->size() >= 300'000) continue;
            std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(encoded->data()), static_cast<std::streamsize>(encoded->size()));
            std::cout << std::format("  {}: {} B\n", scene.sheet, encoded->size());
            return;
        }
        note(scene, "", "sheet", "no sheet under 300 KB");
    }

    // One target through its states; its pictures in the states' order (a state with none left out).
    std::vector<mlibs::image::Image> states(const Scene& scene, const Target& target, Window& window, const std::array<std::uint8_t, 3>& focus) {
        std::vector<mlibs::image::Image> pictures;
        const auto failed = [&](std::string_view state, std::string why) {
            note(scene, target.name, state, std::move(why));
            return pictures;
        };
        const auto nodes = window.nodes();
        if (!nodes) return failed("", nodes.error());
        const Node* at_start = find(*nodes, target.node);
        if (!at_start) return failed("", std::format("no node `{}` on screen", target.node));
        const std::string id = at_start->id;
        const Box box = *at_start->box;
        std::error_code error;
        fs::create_directories(out / scene.id, error);
        std::string slug = target.name;
        std::ranges::replace(slug, ' ', '-');
        std::optional<mlibs::image::Image> rest;
        const auto take = [&](std::string_view state) -> std::expected<void, std::string> {
            auto picture = window.capture(box);
            if (!picture) return std::unexpected(picture.error());
            if (auto saved = mlibs::image::save_png(out / scene.id / std::format("{}-{}.png", slug, state), mlibs::image::view(*picture)); !saved)
                return std::unexpected(saved.error());
            if (!rest) {
                rest = *picture;
                note(scene, target.name, state, "");
            } else {
                const Difference difference = compare(*rest, *picture, focus);
                note(scene, target.name, state, fault(state, difference).value_or(""), difference);
            }
            pictures.push_back(std::move(*picture));
            return {};
        };
        const auto at = [&](const std::optional<Point>& point) -> std::expected<std::pair<double, double>, std::string> {
            auto read = window.nodes();
            if (!read) return std::unexpected(read.error());
            const Node* now = find(*read, target.node);
            if (!now) return std::unexpected(std::format("no node `{}` any more", target.node));
            return place(*read, *now, *point);
        };
        // At rest.
        if (auto done = window.input({pointer("move", corner)}); !done) return failed("rest", done.error());
        if (auto done = take("rest"); !done) return failed("rest", done.error());
        if (target.hover) {
            const auto where = at(target.hover);
            if (!where) return failed("hover", where.error());
            if (auto done = window.input({pointer("move", *where)}); !done) return failed("hover", done.error());
            if (auto done = take("hover"); !done) return failed("hover", done.error());
        }
        if (target.press) {
            const auto where = at(target.press);
            if (!where) return failed("press", where.error());
            if (auto done = window.input({pointer("move", *where), pointer("down", *where)}); !done) return failed("press", done.error());
            const auto done = take("press");
            static_cast<void>(window.input({pointer("up", *where), pointer("move", corner)}));
            if (!done) return failed("press", done.error());
        }
        if (target.drag) {
            const auto where = at(target.drag);
            if (!where) return failed("drag", where.error());
            Value::List events{pointer("move", *where), pointer("down", *where)};
            for (int step = 1; step <= 4; ++step)
                events.push_back(pointer("move", {where->first + target.by[0] * step / 4, where->second + target.by[1] * step / 4}));
            if (auto done = window.input(std::move(events)); !done) return failed("drag", done.error());
            const auto done = take("drag");
            // Back where it began before it is let go: nothing is changed by looking.
            static_cast<void>(window.input({pointer("move", *where), pointer("up", *where), pointer("move", corner)}));
            if (!done) return failed("drag", done.error());
        }
        if (target.focus) {
            // The keyboard's: Tab until what has the focus is the target or in it.
            bool there = false;
            for (int press = 0; press < 200 && !there; ++press) {
                if (auto done = window.input({Value{}.set("type", "key").set("key", "Tab")}); !done) return failed("focus", done.error());
                auto read = window.nodes();
                if (!read) return failed("focus", read.error());
                there = std::ranges::any_of(*read, [&](const Node& node) {
                    return (node.id == id || node.id.starts_with(id + "/")) && std::ranges::contains(node.state, "focused");
                });
            }
            if (!there) return failed("focus", "200 presses of Tab do not reach it");
            if (auto done = take("focus"); !done) return failed("focus", done.error());
        }
        return pictures;
    }
};

// The screen's place as xrandr says it ("HDMI-0 connected 2560x1440+0+1185"), a window's margin inside it.
std::expected<std::string, std::string> place_on(const fs::path& root, std::string_view screen) {
    const auto said = run_::output(root, "xrandr", {"--query"});
    if (!said) return std::unexpected(said.error());
    for (const auto part : std::views::split(std::string_view(*said), '\n')) {
        const std::string_view line(part.begin(), part.end());
        if (!line.starts_with(screen) || !line.substr(screen.size()).starts_with(" connected")) continue;
        for (const auto word : std::views::split(line, ' ')) {
            const std::string_view geometry(word.begin(), word.end());
            const auto first = geometry.find('+'), second = geometry.find('+', first + 1);
            if (geometry.find('x') == std::string_view::npos || first == std::string_view::npos || second == std::string_view::npos) continue;
            int left = 0, top = 0;
            std::from_chars(geometry.data() + first + 1, geometry.data() + second, left);
            std::from_chars(geometry.data() + second + 1, geometry.data() + geometry.size(), top);
            return std::format("{},{}", left + 60, top + 60);
        }
    }
    return std::unexpected(std::format("no monitor {} (xrandr --query)", screen));
}

}  // namespace

mcpplibs::cmdline::App command() {
    namespace cmd = mcpplibs::cmdline;
    return cmd::App("states")
        .description("The editors' widgets and the designers in real windows, each at rest, hovered, pressed, dragged and focused by the keyboard: fails where a state is not seen")
        .option(cmd::Option("screen").takes_value().value_name("MONITOR").help("the monitor the windows open on (xrandr's name: HDMI-0)"))
        .option(cmd::Option("only").takes_value().value_name("A,B").help("these scenes alone"))
        .option(cmd::Option("mstudio").takes_value().value_name("PATH").help("this workbench program rather than mstudio built here"))
        .option(cmd::Option("out").takes_value().value_name("DIR").help("where the pictures and the report go (default: target/states)"))
        .option(cmd::Option("sheets").help("the designers' sheets written into their media/ (their READMEs' pictures)"))
        .option(cmd::Option("list").help("each window's nodes and their boxes, for writing the states"));
}

int run(const mcpplibs::cmdline::ParsedArgs& given, const fs::path& root) {
    const fs::path own = own_directory(root);
    const auto text = mcpplibs::os::fs::read(root / own / states_file);
    if (!text) {
        std::cerr << std::format("mstudio-devtools check states: no {}\n", states_file);
        return 2;
    }
    const auto scenes = read(*text);
    if (!scenes) {
        std::cerr << std::format("mstudio-devtools check states: {}: {}\n", states_file, scenes.error());
        return 2;
    }
    Run all{.root = root, .out = given.value("out") ? mcpplibs::os::fs::from_utf8(*given.value("out")) : root / "target/states"};
    all.sheets = given.is_flag_set("sheets");
    all.list = given.is_flag_set("list");
    all.plugins = root / own / "modules/plugins";
    if (const auto screen = given.value("screen")) {
        const auto at = place_on(root, *screen);
        if (!at) {
            std::cerr << std::format("mstudio-devtools check states: {}\n", at.error());
            return 2;
        }
        all.open_at = *at;
    } else {
        all.open_at = mcpplibs::os::env::get("OMUI_OPEN_AT").value_or("60,60");
    }
    all.self = own_program();
    if (all.self.empty()) {
        std::cerr << "mstudio-devtools check states: this program's own path is not known\n";
        return 2;
    }
    std::set<std::string> only;
    if (const auto asked = given.value("only"))
        for (const auto part : std::views::split(std::string_view(*asked), ',')) only.emplace(part.begin(), part.end());
    const bool wants_workbench = std::ranges::any_of(*scenes, [&](const Scene& scene) { return scene.widget.empty() && (only.empty() || only.contains(scene.id)); });
    if (const auto named = given.value("mstudio")) {
        all.workbench = fs::absolute(mcpplibs::os::fs::from_utf8(*named));
    } else if (wants_workbench) {
        const auto built = run_::build(root, {"-p", mcpplibs::os::fs::generic_utf8(own / "apps/mstudio")});
        if (!built) {
            std::cerr << std::format("mstudio-devtools check states: {}\n", built.error());
            return 2;
        }
        for (const run_::Artifact& artifact : *built)
            if (artifact.name == "mstudio" && artifact.kind == "bin") all.workbench = artifact.path;
        if (all.workbench.empty()) {
            std::cerr << "mstudio-devtools check states: the build reported no mstudio program\n";
            return 2;
        }
    }
    for (const Scene& scene : *scenes)
        if (only.empty() || only.contains(scene.id)) all.check(scene);
    std::size_t faults = 0;
    Value::List rows;
    for (const Checked& one : all.results) {
        faults += one.fault.empty() ? 0 : 1;
        rows.push_back(Value{}
                           .set("scene", one.scene)
                           .set("target", one.target)
                           .set("state", one.state)
                           .set("changed", static_cast<std::int64_t>(one.difference.changed))
                           .set("ring", static_cast<std::int64_t>(one.difference.ring))
                           .set("fault", one.fault.empty() ? Value{} : Value(one.fault)));
    }
    std::error_code error;
    fs::create_directories(all.out, error);
    std::ofstream(all.out / "report.json", std::ios::binary) << Value{}.set("states", Value(std::move(rows))).json() << '\n';
    std::cout << std::format("mstudio-devtools check states: {} states checked, {} failed ({})\n", all.results.size(), faults, mcpplibs::os::fs::utf8(all.out));
    return faults == 0 && !all.results.empty() ? 0 : 1;
}

}  // namespace mstudio::devtools::states
