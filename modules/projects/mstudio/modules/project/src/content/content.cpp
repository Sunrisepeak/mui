module mstudio.project.content;

import std;
import meng.agent;
import meng.agent.documents.code;
import meng.audio;
import meng.audio.design;
import meng.video;
import meng.video.tool.design;
import hanim.document;

namespace mstudio {

namespace {

namespace code = meng::agent::documents::code;

// The three subjects on one project: a change of any of them is read by the others, and what code changes is told as
// the nodes of the domain that reads it. None of them keeps sources: hanim's documents list every module the content
// reaches, each once in the history.
struct ContentDomain final : Plugin {
    std::shared_ptr<code::Project> project;
    meng::video::tool::design::Films films;
    meng::audio::design::Sounds sounds;
    code::Code written;

    ContentDomain(std::shared_ptr<code::Project> of, const meng::video::tool::Sources& sources)
        : project(std::move(of)), films(project, sources, false), sounds(project, false), written(project, false) {}
    std::vector<meng::agent::Subject*> subjects() override { return {&written, &films, &sounds}; }
};

}  // namespace

Domain content(meng::video::tool::Sources films, std::vector<mlibs::ts::NamedModule> modules, std::shared_ptr<code::Projects> projects) {
    modules.push_back({"hanim", std::string(hanim::document::typescript())});
    modules.push_back({"meng/audio", std::string(meng::audio::typescript())});
    modules.push_back({"meng/video", std::string(meng::video::typescript())});
    return {.manifest = domain_manifest("mstudio.content"),
            .make = [films = std::move(films), modules = std::move(modules), projects = std::move(projects)](const std::filesystem::path& directory) -> std::unique_ptr<Plugin> {
                return std::make_unique<ContentDomain>(projects ? projects->of(directory, modules) : std::make_shared<code::Project>(directory, modules), films);
            },
            .draws = {}};
}

}  // namespace mstudio
