// Meng Studio in a page: a project the page's store keeps (mcpplibs.os's `fs::keep`: files in memory, written behind to
// the browser's own), opened as `mstudio open` opens one. The first visit has a project with one animation in it. Built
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

    void open(const std::filesystem::path& directory) {
        std::error_code error;
        if (std::filesystem::is_empty(directory, error)) (void)fs::write_atomic(directory / "welcome.animation.xdef.json", first_document);
        auto designers = mstudio::designers(mcpplibs::os::is_emscripten ? std::filesystem::path("/") : directory / ".mstudio");
        if (!designers) std::println(std::cerr, "mstudio: without its designers: {}", designers.error());
        auto opened = mstudio::Project::open({.directory = directory,
                                              .domains = {mstudio::animation(), mstudio::behaviors(), mstudio::worlds(), mstudio::material_lab(), mstudio::project_assets(), mstudio::vector_operations()},
                                              .plugins = {},
                                              .installed = {},
                                              .carried = designers.value_or(std::filesystem::path{}),
                                              .document = {},
                                              // The store writes behind: what it has not written yet is what a page closed now would lose.
                                              .store = mstudio::Keeping{.where = std::string(kept->store_kind()),
                                                                        .unsaved = [this] { return mstudio::Unsaved{.files = kept->pending(), .why = unwritten}; },
                                                                        .save =
                                                                            [this] {
                                                                                const auto written = kept->flush();
                                                                                unwritten = written ? std::string() : written.error().message();
                                                                            }},
                                              .told = [](std::string_view what) { std::println(std::cerr, "mstudio: {}", what); }});
        if (!opened) {
            why = opened.error();
            state.set(2);
            return;
        }
        project = std::move(*opened);
        project->attach(*runtime);
        state.set(1);
    }
};

}  // namespace

int main(int argc, char** argv) {
    static Page page;
    const std::filesystem::path directory = mcpplibs::os::is_emscripten ? std::filesystem::path("/project") : std::filesystem::current_path() / "mstudio-project";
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
    spec.setup = [directory](omui::Runtime& runtime) {
        page.runtime = &runtime;
        auto kept = fs::keep(directory, {.store = "mstudio"});
        if (!kept) {
            page.why = std::format("the browser keeps no files here: {}", kept.error().message());
            page.state.set(2);
            return;
        }
        page.kept.emplace(std::move(*kept));
        page.kept->on_loaded([directory](mcpplibs::os::result<void> loaded) {
            if (!loaded) std::println(std::cerr, "mstudio: the project kept here was not read: {}", loaded.error().message());
            page.open(directory);
        });
    };
    return omui::run(std::move(spec), argc, argv);
}
