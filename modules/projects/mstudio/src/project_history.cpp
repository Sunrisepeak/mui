// mstudio:project_history (project_history.cppm): the domains' sources as one, edited together and kept in a history.
module mstudio;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import mcpplibs.os;

namespace mstudio {

namespace {

using meng::agent::json_text;
using Texts = std::map<std::string, std::string>;
using meng::agent::SourceChanges;

// The history's operations, by the catalog's names.
constexpr std::array<std::pair<std::string_view, std::string_view>, 9> history_operations{{{"project.history", "history"},
                                                                                           {"project.history.commit", "commit"},
                                                                                           {"project.history.branch", "branch"},
                                                                                           {"project.history.switch", "switch"},
                                                                                           {"project.history.revert", "revert"},
                                                                                           {"project.history.diff", "diff"},
                                                                                           {"project.history.merge", "merge"},
                                                                                           {"project.history.tag", "tag"},
                                                                                           {"project.history.offer", "offer"}}};

std::string_view domain_of(std::string_view path) { return path.substr(0, path.find('/')); }
// A file of the passing cut: in the project while it is looked at, and in none of its sources.
bool passing(std::string_view path) {
    const std::string_view name = path.substr(path.rfind('/') + 1);
    return name.starts_with(passing_cut) && name.substr(passing_cut.size()).starts_with('.');
}

}  // namespace

struct ProjectHistory::Impl {
    // The domains served now as one: each a subject with a structure and sources, mounted under its name.
    struct Domains final : meng::agent::Sources {
        Impl* impl = nullptr;

        [[nodiscard]] std::pair<meng::agent::Workspace, std::set<std::string, std::less<>>> served() const {
            std::pair<meng::agent::Workspace, std::set<std::string, std::less<>>> out;
            for (meng::agent::Subject* subject : impl->served()) {
                meng::agent::Design* design = subject->design();
                if (!design || !design->facets().structure || !design->facets().sources || !design->sources()) continue;
                if (out.first.mount(std::string(subject->name()), *design->sources())) out.second.emplace(subject->name());
            }
            return out;
        }
        // The sources, in the commit shown, of the domains not served now.
        [[nodiscard]] Texts resting(const std::set<std::string, std::less<>>& there) const {
            const std::string shown = impl->operations ? impl->operations->shown_now() : std::string();
            Texts out;
            if (shown.empty()) return out;
            if (auto texts = impl->history->texts_of(shown))
                for (auto& [path, text] : *texts)
                    if (!there.contains(domain_of(path))) out.emplace(path, std::move(text));
            return out;
        }
        Texts texts() override {
            auto [workspace, there] = served();
            Texts out = workspace.texts();
            out.merge(resting(there));
            std::erase_if(out, [](const auto& one) { return passing(one.first); });
            return out;
        }
        std::expected<std::string, std::string> apply(const Texts& texts, Reason reason) override {
            auto [workspace, there] = served();
            Texts shares, others;
            for (const auto& [path, text] : texts) (there.contains(domain_of(path)) ? shares : others).emplace(path, text);
            if (const SourceChanges changed = meng::agent::changes_between(resting(there), others); !changed.empty()) {
                const std::string_view domain = domain_of(changed.begin()->first);
                return std::unexpected(std::format("`{}` would change, and no domain `{}` is served now: enable the plugin that serves it (workbench.plugin.list), then ask again",
                                                   changed.begin()->first, domain));
            }
            // (Kept as it is: what is no source is not put back or taken away with them.)
            for (const auto& [path, text] : workspace.texts())
                if (passing(path)) shares.emplace(path, text);
            return workspace.apply(shares, reason);
        }
        std::map<std::string, std::string> files() override { return served().first.files(); }
        std::expected<std::string, std::string> file_bytes(std::string_view name) override { return served().first.file_bytes(name); }
        std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) override { return served().first.bring_file(name, bytes); }
        std::string state() override {
            mlibs::hash::Fnv1a hash;
            for (const auto& [path, text] : texts()) hash.str(path).str(text);
            return std::format("{:016x}", hash.value());
        }
        std::optional<std::expected<meng::agent::Merged, std::string>> merge(const Texts& base, const Texts& ours, const Texts& theirs) override {
            auto [workspace, there] = served();
            auto merged = workspace.merge(base, ours, theirs);
            if (!merged || !*merged) return merged;
            // A domain not served: what one side alone changed is taken; both, a conflict nobody here can settle.
            const auto text_in = [](const Texts& texts, const std::string& path) -> std::optional<std::string> {
                const auto found = texts.find(path);
                return found == texts.end() ? std::nullopt : std::optional(found->second);
            };
            std::set<std::string> paths;
            for (const Texts* side : {&ours, &theirs})
                for (const auto& [path, text] : *side)
                    if (!there.contains(domain_of(path))) paths.insert(path);
            for (const std::string& path : paths) {
                const auto was = text_in(base, path), mine = text_in(ours, path), yours = text_in(theirs, path);
                const auto& taken = mine == was ? yours : mine;
                if (mine != was && yours != was && mine != yours)
                    (*merged)->conflicts.push_back({.address = path, .property = {}, .base = "null", .ours = "null", .theirs = "null", .take_theirs = {}});
                if (taken) (*merged)->texts.emplace(path, *taken);
            }
            return merged;
        }
    };

    std::function<std::vector<meng::agent::Subject*>()> served;
    std::filesystem::path directory;
    Domains domains;
    std::unique_ptr<meng::agent::History> history;
    std::unique_ptr<meng::agent::HistoryOperations> operations;
    std::uint64_t revision = 1;
    std::function<void(const meng::agent::Request& request)> asked;
};

ProjectHistory::ProjectHistory(std::function<std::vector<meng::agent::Subject*>()> served, std::filesystem::path directory) : impl_(std::make_unique<Impl>()) {
    impl_->served = std::move(served);
    impl_->directory = std::move(directory);
    impl_->domains.impl = impl_.get();
    impl_->history = std::make_unique<meng::agent::History>(impl_->directory);
    impl_->operations = std::make_unique<meng::agent::HistoryOperations>(
        *impl_->history, impl_->domains,
        meng::agent::HistoryNames{.list = "project.history", .commit = "project.history.commit", .edit = "project.edit", .merge = "project.history.merge", .switch_to = "project.history.switch"});
    impl_->operations->by_change = true;
}
ProjectHistory::~ProjectHistory() = default;

const std::filesystem::path& ProjectHistory::directory() const noexcept { return impl_->directory; }
std::string ProjectHistory::branch() const { return impl_->history->head_branch(); }
std::span<const meng::agent::control::CatalogEntry> ProjectHistory::operations() const noexcept { return project_catalog::catalog; }
meng::agent::control::Guide ProjectHistory::guide() const noexcept { return project_catalog::guide; }
std::string_view ProjectHistory::listing() const noexcept { return project_catalog::listing; }
meng::agent::Facets ProjectHistory::facets() const noexcept { return {.sources = true, .operations = true, .structure = false, .properties = false, .preview = false, .time = false}; }
meng::agent::Sources* ProjectHistory::sources() noexcept { return &impl_->domains; }

std::set<std::string, std::less<>> ProjectHistory::domains() const { return impl_->domains.served().second; }
std::uint64_t ProjectHistory::state_hash() const { return impl_->revision; }

void ProjectHistory::on_ask(std::function<void(const meng::agent::Request& request)> told) { impl_->asked = std::move(told); }

void ProjectHistory::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    Impl& impl = *impl_;
    if (impl.asked) impl.asked(request);
    const std::string as_it_is = std::format("[{}]", meng::agent::way_out("the project's texts as they are", R"({"op":"sources","subject":"project"})"));
    // What put sources in: each source changed, and the request that puts them back.
    const auto put_in = [&](const SourceChanges& changed, const std::string& undo) {
        for (const auto& [path, text] : changed) answer.changed(path, "", text ? "set" : "remove");
        if (!undo.empty()) answer.undo(undo);
    };
    // What an edit put in: of each source the lines it has now, and those they stand for (what shows several edits of one
    // source at once tells them apart by these).
    const auto edited = [&](const SourceChanges& changed, const Texts& before, const Texts& after, const std::string& undo) {
        for (const auto& [path, text] : changed) {
            const auto was = before.find(path), is = after.find(path);
            if (was == before.end() || is == after.end()) {
                answer.changed(path, "", text ? "set" : "remove");
                continue;
            }
            const meng::agent::LineChange change = meng::agent::changed_lines(was->second, is->second);
            const auto last = [&](const std::string& lines) { return change.line + static_cast<std::size_t>(std::ranges::count(lines, '\n')); };
            answer.changed(path, "", "set", std::format(R"({{"lines":[{},{}],"was":[{},{}]}})", change.line, last(change.after), change.line, last(change.before)));
        }
        if (!undo.empty()) answer.undo(undo);
    };
    if (operation == "project.edit") {
        const Texts before = impl.domains.texts();
        // Whole texts, and stretches of those there are.
        const auto changes = meng::agent::read_source_edits(request["texts"], before);
        if (!changes) return answer.fail(openas::error_code::invalid_argument, std::format("`texts`: {}", changes.error()), openas::exit_code::failed, as_it_is);
        std::string others;
        for (const std::string& path : meng::agent::not_as_expected(request["expects"], before)) others += std::format("{}{}", others.empty() ? "" : ", ", path);
        if (!others.empty())
            return answer.fail("conflict", std::format("changed since: {}. Nothing is put in; read them, and edit over what is there", others), openas::exit_code::failed, as_it_is);
        const auto applied = impl.domains.apply(meng::agent::with_changes(before, *changes), meng::agent::Sources::Reason::edit);
        if (!applied) return answer.fail(openas::error_code::failed, applied.error(), openas::exit_code::failed, as_it_is);
        // What is there now, as each domain writes it.
        const Texts after = impl.domains.texts();
        const SourceChanges changed = meng::agent::changes_between(before, after), back = meng::agent::changes_between(after, before);
        edited(changed, before, after, back.empty() ? std::string() : std::format(R"({{"op":"project.edit","texts":{},"expects":{}}})", meng::agent::json_of(back), meng::agent::expectation(back, after)));
        ++impl.revision;
        answer.data(std::format(R"({{"changes":{},"hashes":{},"lines":{}}})", *applied, meng::agent::expectation(changed, after), meng::agent::changed_lines_json(before, after)));
        return answer.result();
    }
    const auto named = std::ranges::find(history_operations, operation, &std::pair<std::string_view, std::string_view>::first);
    if (named == history_operations.end()) return answer.fail(openas::error_code::not_found, std::format("`{}` is no operation of `project`", operation));
    const auto done = impl.operations->run(named->second, request.document->root(), openas::format(request.actor));
    if (!done) {
        impl.operations->refuse(answer, done.error(), R"({"op":"project.history"})");
        return;
    }
    if (named->second != "history" && named->second != "diff") ++impl.revision;
    if (!impl.operations->undo.empty()) {
        put_in(impl.operations->changed, impl.operations->undo);
        if (impl.operations->changed.empty()) answer.changed("", "branch", "set");
    }
    answer.data(*done);
    answer.result();
}

}  // namespace mstudio
