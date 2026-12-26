module mstudio.project.content;

import std;
import meng.agent;
import meng.agent.documents;
import meng.agent.documents.code;
import meng.audio;
import meng.audio.design;
import meng.video;
import meng.video.tool.design;
import hanim.document;

namespace mstudio {

namespace {

namespace agent = meng::agent;
namespace code = meng::agent::documents::code;

// The three subjects on one project: a change of any of them is read by the others, and what code changes is told as
// the nodes of the domain that reads it. None of them keeps sources: hanim's documents list every module the content
// reaches, each once in the history.
struct ContentDomain final : Plugin {
    std::shared_ptr<code::Project> project;
    meng::video::tool::design::Films films;
    meng::audio::design::Sounds sounds;
    code::Code written;
    std::shared_ptr<Shared> shared;
    std::filesystem::path directory;  // as `Shared::shots` names it
    // The moments the films are shown at, on the window's clock where there is one.
    static double steady() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }  // seconds
    std::function<double()> now = steady;
    agent::documents::Moves moves;

    ContentDomain(std::shared_ptr<code::Project> of, const meng::video::tool::Sources& sources, std::shared_ptr<Shared> with, const std::filesystem::path& at)
        : project(std::move(of)), films(project, sources, false), sounds(project, false), written(project, false), shared(std::move(with)),
          directory(agent::documents::directory_of(at)) {
        if (shared)
            films.borrows([this](std::string_view shot, double time, std::uint32_t width, std::uint32_t height, const agent::PreviewAsk& asked) -> std::optional<std::expected<agent::Picture, std::string>> {
                const auto held = shots();
                return held ? held->picture(shot, time, width, height, asked) : std::nullopt;
            });
    }
    // Who draws the project's shots, while there is one.
    [[nodiscard]] std::shared_ptr<const Shots> shots() const {
        if (!shared) return nullptr;
        const auto found = shared->shots.find(directory);
        return found == shared->shots.end() ? nullptr : found->second.lock();
    }
    // A film's moment in vectors: the shot's that is seen, or through a dissolve that is on its way the one coming in;
    // else it is drawn as its picture, the two mixed once it stands.
    [[nodiscard]] std::expected<editors::Drawing, std::string> drawing(std::string_view of, double time) {
        const auto held = shots();
        if (!held) return std::unexpected(std::string("no one draws its shots"));
        const auto seen = films.seen(of, time);
        if (!seen) return std::unexpected(seen.error());
        const bool moving = moves.moving(of, time, now());
        if (seen->shots.empty() || seen->shots.back().address.empty() || (seen->shots.size() > 1 && !moving)) return std::unexpected(std::string("drawn as its picture"));
        auto drawn = held->drawing(seen->shots.back().address, seen->shots.back().time);
        if (!drawn) return drawn;
        // A point of the picture is one of the film's: a shot of another size is its picture, cut to the film's.
        if (std::abs(drawn->width - seen->width) > 0.5 || std::abs(drawn->height - seen->height) > 0.5) return std::unexpected(std::string("the shot is not of the film's size"));
        drawn->sharp = drawn->sharp || seen->shots.size() > 1;
        return drawn;
    }
    std::vector<meng::agent::Subject*> subjects() override { return {&films, &written, &sounds}; }
};

}  // namespace

Domain content(meng::video::tool::Sources films, std::vector<mlibs::ts::NamedModule> modules, std::shared_ptr<Shared> shared) {
    modules.push_back({"hanim", std::string(hanim::document::typescript())});
    modules.push_back({"meng/audio", std::string(meng::audio::typescript())});
    modules.push_back({"meng/video", std::string(meng::video::typescript())});
    return {.manifest = domain_manifest("mstudio.content"),
            .make = [films = std::move(films), modules = std::move(modules), shared](const std::filesystem::path& directory) -> std::unique_ptr<Plugin> {
                return std::make_unique<ContentDomain>(shared ? shared->code.of(directory, modules) : std::make_shared<code::Project>(directory, modules), films, shared, directory);
            },
            .draws = shared ? std::optional(Domain::Drawer{"film",
                                                           [](Plugin& served) -> editors::Drawer {
                                                               auto& content = static_cast<ContentDomain&>(served);
                                                               return [&content](std::string_view of, double time) { return content.drawing(of, time); };
                                                           },
                                                           {}})
                            : std::nullopt,
            .pictured = {"film"},
            .clock = [](Plugin& served, std::function<double()> now) {
                auto& content = static_cast<ContentDomain&>(served);
                content.now = now ? std::move(now) : std::function<double()>(ContentDomain::steady);
                content.moves.clear();  // another clock's moments
            }};
}

}  // namespace mstudio
