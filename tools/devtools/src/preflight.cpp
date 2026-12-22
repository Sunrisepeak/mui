module mlibs.devtools.preflight;

import std;
import nlohmann.json;
import mcpplibs.os;
import mlibs.devtools.run;

namespace mlibs::devtools::preflight {

namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

constexpr std::string_view format = "report@1";

std::string text_at(const json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

}  // namespace

const Step* Record::step(std::string_view name) const {
    const auto found = std::ranges::find(steps, name, &Step::name);
    return found == steps.end() ? nullptr : &*found;
}

fs::path file(const fs::path& root) { return root / "target" / "preflight.report.xdef.json"; }

std::expected<Record, std::string> read(std::string_view text) {
    const json data = json::parse(text, nullptr, false);
    if (data.is_discarded() || !data.is_object()) return std::unexpected("not JSON");
    Record record{.tree = text_at(data, "tree")};
    if (record.tree.empty()) return std::unexpected("no `tree`: which files were checked");
    const auto steps = data.find("steps");
    if (steps == data.end() || !steps->is_array()) return std::unexpected("no `steps` list");
    for (const auto& entry : *steps) {
        if (!entry.is_object() || text_at(entry, "name").empty()) return std::unexpected("a step without a name");
        Step step{.name = text_at(entry, "name"), .on = text_at(entry, "on"), .failure = text_at(entry, "failure")};
        if (const auto passed = entry.find("passed"); passed != entry.end() && passed->is_boolean()) step.passed = passed->get<bool>();
        if (const auto seconds = entry.find("seconds"); seconds != entry.end() && seconds->is_number()) step.seconds = seconds->get<double>();
        record.steps.push_back(std::move(step));
    }
    return record;
}

std::string written(const Record& record) {
    json steps = json::array();
    for (const Step& step : record.steps) {
        json entry{{"name", step.name}, {"passed", step.passed}, {"seconds", std::round(step.seconds)}, {"on", step.on}};
        if (!step.failure.empty()) entry["failure"] = step.failure;
        steps.push_back(std::move(entry));
    }
    return json{{"$format", format}, {"tree", record.tree}, {"steps", std::move(steps)}}.dump(2) + "\n";
}

Record with(Record record, std::string_view tree, Step step) {
    if (record.tree != tree) record = {.tree = std::string(tree)};
    std::erase_if(record.steps, [&](const Step& each) { return each.name == step.name; });
    record.steps.push_back(std::move(step));
    return record;
}

std::vector<std::string> lacking(const Record& record, std::string_view tree, std::span<const std::string> asked) {
    std::vector<std::string> out;
    for (const std::string& name : asked) {
        const Step* step = record.tree == tree ? record.step(name) : nullptr;
        if (!step) out.push_back(std::format("{}: not run on this tree", name));
        else if (!step->passed) out.push_back(std::format("{}: failed{}", name, step->failure.empty() ? "" : std::format(" ({})", step->failure)));
    }
    return out;
}

std::expected<std::string, std::string> tree(const fs::path& root) {
    const auto changed = run::output(root, "git", {"status", "--porcelain", "--untracked-files=no"});
    if (!changed) return std::unexpected(changed.error());
    if (!changed->empty()) return std::unexpected("files are changed and not committed");
    return run::output(root, "git", {"rev-parse", "HEAD^{tree}"});
}

std::expected<Record, std::string> recorded(const fs::path& root) {
    const auto text = mcpplibs::os::fs::read(file(root));
    if (!text) return Record{};
    auto record = read(*text);
    if (!record) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::generic_utf8(file(root)), record.error()));
    return record;
}

std::expected<void, std::string> note(const fs::path& root, std::string_view tree, Step step) {
    // A record that does not read is begun again: it is this machine's own, made by a run.
    const Record      record = with(recorded(root).value_or(Record{}), tree, std::move(step));
    std::error_code   ignored;
    fs::create_directories(file(root).parent_path(), ignored);
    std::ofstream out(file(root), std::ios::binary);
    if (!(out << written(record))) return std::unexpected(std::format("cannot write {}", mcpplibs::os::fs::generic_utf8(file(root))));
    return {};
}

}  // namespace mlibs::devtools::preflight
