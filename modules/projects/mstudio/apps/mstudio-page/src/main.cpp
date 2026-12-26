// Meng Studio in a page: a project the page's store keeps (mcpplibs.os's `fs::keep`: files in memory, written behind to
// the browser's own), opened as `mstudio open` opens one. The first visit has a project with one animation in it. Opened
// by a link an authority's window gave (`#/join:…`), it follows that window's project, its copy kept beside. Built
// for a desktop it is the same window over a directory beside it, which is how it is tried without a browser.
import std;
import mcpplibs.os;
import omui;
import mstudio.project;
import mstudio.project.worlds;
import mstudio.project.behaviors;
import mstudio.project.assets;
import mstudio.project.vector;
import mstudio.project.designers;

namespace {

namespace fs = mcpplibs::os::fs;

// What a new project holds: a ball that falls and bounces.
constexpr std::string_view first_document = R"json({
  "version": 1,
  "size": [480, 300],
  "background": "#10131a",
  "objects": [
    { "id": "ground", "shape": { "rect": [400, 4] }, "fill": "#3a4152", "at": [240, 252] },
    { "id": "ball", "shape": { "circle": 24 }, "fill": "#ff7a3d", "at": [120, 40] }
  ],
  "program": { "do": "sequence", "items": [
    { "do": "drop", "object": "ball", "by": [0, 186], "bounces": 4 },
    { "do": "move_to", "object": "ball", "to": [360, 226], "duration": 0.8, "ease": "in_out_cubic" }
  ] }
}
)json";

// The page's: they live as long as it does.
struct Page {
    std::optional<fs::kept> kept;
    std::unique_ptr<mstudio::Project> project;
    omui::Runtime* runtime = nullptr;
    omui::Signal<int> state = omui::signal(0);  // 0: opening; 1: open; 2: not, and why
    std::string why;
    std::string unwritten;  // why the store did not take a write

    // Another's project (the page opened by a link an authority's window gave): who this browser is to it, kept here.
    std::optional<meng::agent::remote::JoinRoute> joined;
    std::expected<mstudio::editors::Following::Options, std::string> follows(const std::filesystem::path& directory) {
        const std::filesystem::path file = directory / ".mstudio" / "identity";
        std::optional<mlibs::crypto::SigningKey> identity;
        if (const auto text = fs::read(file))
            if (const auto seed = mlibs::crypto::from_hex(*text))
                if (auto read = mlibs::crypto::SigningKey::from_seed(*seed)) identity.emplace(std::move(*read));
        if (!identity) {
            identity.emplace(mlibs::crypto::SigningKey::generate());
            std::error_code error;
            std::filesystem::create_directories(file.parent_path(), error);
            if (auto written = fs::write_atomic(file, mlibs::crypto::to_hex(identity->seed().view())); !written) return std::unexpected(std::format("the browser keeps no key here: {}", written.error().message()));
        }
        return mstudio::editors::Following::Options{.invitation = joined->invitation, .code = joined->code, .identity = std::move(*identity), .kept = {},
                                                    .told = [](std::string_view what) { std::println(std::cerr, "mstudio: {}", what); }};
    }

    void failed(std::string because) {
        why = std::move(because);
        state.set(2);
    }
    void begin() {
        auto link = meng::agent::remote::read_join_route(runtime->route());
        if (!link) return failed(link.error());
        joined = std::move(*link);
        // Each project its own directory and store: this browser's, and a copy of each it follows.
        const std::string name = joined ? std::format("shared-{}", joined->invitation.copy_name()) : std::string("project");
        const std::filesystem::path directory = mcpplibs::os::is_emscripten ? std::filesystem::path("/") / name : std::filesystem::current_path() / std::format("mstudio-{}", name);
        auto made = fs::keep(directory, {.store = joined ? std::format("mstudio-{}", name) : std::string("mstudio")});
        if (!made) return failed(std::format("the browser keeps no files here: {}", made.error().message()));
        kept.emplace(std::move(*made));
        kept->on_loaded([this, directory](mcpplibs::os::result<void> loaded) {
            if (!loaded) std::println(std::cerr, "mstudio: the project kept here was not read: {}", loaded.error().message());
            open(directory);
        });
    }

    void open(const std::filesystem::path& directory) {
        std::error_code error;
        std::optional<mstudio::editors::Following::Options> following;
        if (joined) {
            auto made = follows(directory);
            if (!made) return failed(made.error());
            following.emplace(std::move(*made));
        } else if (std::filesystem::is_empty(directory, error)) {
            (void)fs::write_atomic(directory / "welcome.animation.xdef.json", first_document);
        }
        auto designers = mstudio::designers(mcpplibs::os::is_emscripten ? std::filesystem::path("/") : directory / ".mstudio");
        if (!designers) std::println(std::cerr, "mstudio: without its designers: {}", designers.error());
        auto opened = mstudio::Project::open({.directory = directory,
                                              .name = "Meng Studio",
                                              .domains = {mstudio::animation(), mstudio::behaviors(), mstudio::worlds(), mstudio::material_lab(), mstudio::project_assets(), mstudio::vector_operations()},
                                              .plugins = {},
                                              .installed = {},
                                              .carried = designers.value_or(std::filesystem::path{}),
                                              .document = {},
                                              .follows = std::move(following),
                                              // The store writes behind: what it has not written yet is what a page closed now would lose.
                                              .store = mstudio::Keeping{.where = std::string(kept->store_kind()),
                                                                        .unsaved = [this] { return mstudio::Unsaved{.files = kept->pending(), .why = unwritten}; },
                                                                        .save =
                                                                            [this] {
                                                                                const auto written = kept->flush();
                                                                                unwritten = written ? std::string() : written.error().message();
                                                                            }},
                                              .told = [](std::string_view what) { std::println(std::cerr, "mstudio: {}", what); }});
        if (!opened) return failed(opened.error());
        project = std::move(*opened);
        project->attach(*runtime);
        state.set(1);
    }
};

}  // namespace

int main(int argc, char** argv) {
    static Page page;
    omui::AppSpec spec;
    spec.id = "dev.meng.studio";
    spec.title = "Meng Studio";
    spec.size = {1280, 800};
    spec.view = [] {
        return omui::column({.id = "studio", .min_height = 0, .grow = 1}, {omui::dynamic([] {
                                std::vector<omui::Element> shown;
                                switch (page.state.get()) {
                                    case 1: shown.push_back(mstudio::editors::window(page.project->studio())); break;
                                    case 2: shown.push_back(omui::text({.id = "failed", .text = page.why})); break;
                                    default: shown.push_back(omui::text({.id = "opening", .text = mstudio::editors::words("window.opening")})); break;
                                }
                                return shown;
                            })});
    };
    spec.setup = [](omui::Runtime& runtime) {
        page.runtime = &runtime;
        // At the first frame: the page's address, which says whose project this is, is read by then.
        runtime.ambient_after(omui::seconds(0), [] { page.begin(); });
    };
    spec.ready = [] { return page.state.peek() != 0; };
    return omui::run(std::move(spec), argc, argv);
}
