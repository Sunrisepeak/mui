// mstudio.designer:view_sources (view_sources.cppm): view documents as a design's sources.
module mstudio.designer;

import std;
import meng.agent.documents;
import mlibs.hash;
import omui.viewdoc;

namespace mstudio::designer {

using namespace omui;  // the framework it designs with, by its names

namespace {

constexpr std::string_view suffix = ".view.xdef.json";

}  // namespace

ViewSources::ViewSources(std::filesystem::path directory)
    : folder_{.directory = meng::agent::documents::directory_of(std::move(directory)), .holds = [](std::string_view name) { return name.ends_with(suffix); }} {}

std::map<std::string, std::string> ViewSources::texts() { return folder_.texts(); }

std::expected<std::string, std::string> ViewSources::apply(const std::map<std::string, std::string>& texts, Reason) {
    for (const auto& [path, text] : texts) {
        if (!folder_.takes(path))
            return std::unexpected(std::format("{} is no view document of this directory (<name>{})", path, suffix));
        const viewdoc::ReadResult read = viewdoc::read(text, {.file = path});
        if (!read.ok()) {
            std::string said;
            for (const viewdoc::Diagnostic& problem : read.diagnostics)
                if (problem.level == viewdoc::Diagnostic::Level::error) said += (said.empty() ? "" : "; ") + problem.text(path);
            return std::unexpected(said.empty() ? std::format("{} does not read", path) : said);
        }
    }
    return folder_.apply(texts);
}

std::string ViewSources::state() {
    mlibs::hash::Fnv1a hash;
    for (const auto& [path, text] : texts()) {
        hash.str(path);
        const auto canonical = viewdoc::read(text).ok() ? viewdoc::format_document(text) : std::unexpected(viewdoc::Diagnostic{});
        hash.str(canonical ? *canonical : std::string("does not read"));
    }
    return std::format("{:016x}", hash.value());
}

}  // namespace mstudio::designer
