// The history's operations over a subject's sources (meng.agent:history; D-151, D-160).
module meng.agent;

import std;
import mlibs.json;
import openas;

namespace meng::agent {

namespace {

using Texts = std::map<std::string, std::string>;

// A JSON object with more members after its own.
std::string with(std::string object, std::string_view members) {
    while (!object.empty() && (object.back() == ' ' || object.back() == '\n')) object.pop_back();
    if (object.size() < 2 || object.front() != '{' || object.back() != '}') object = std::format("{{\"changes\":{}}}", object.empty() ? std::string("null") : object);
    object.pop_back();
    return std::format("{}{}{}}}", object, object.size() > 1 ? "," : "", members);
}

std::string text_of(mlibs::json::Node parameters, std::string_view key, std::string_view otherwise = {}) { return parameters[key].text().value_or(std::string(otherwise)); }

}  // namespace

LineChange changed_lines(std::string_view before, std::string_view after) {
    const auto lines = [](std::string_view text) {
        std::vector<std::string_view> out;
        for (const auto line : std::views::split(text, '\n')) out.emplace_back(line.begin(), line.end());
        return out;
    };
    const auto old_lines = lines(before), new_lines = lines(after);
    std::size_t head = 0, tail = 0;
    while (head < old_lines.size() && head < new_lines.size() && old_lines[head] == new_lines[head]) ++head;
    while (tail + head < old_lines.size() && tail + head < new_lines.size() && old_lines[old_lines.size() - 1 - tail] == new_lines[new_lines.size() - 1 - tail]) ++tail;
    const auto joined = [](std::span<const std::string_view> part) {
        std::string out;
        for (const auto line : part) out += std::format("{}{}", out.empty() ? "" : "\n", line);
        return out;
    };
    return {head + 1, joined(std::span(old_lines).subspan(head, old_lines.size() - head - tail)), joined(std::span(new_lines).subspan(head, new_lines.size() - head - tail))};
}

std::string commit_text(const Commit& commit, const Commit* against) {
    std::string out = std::format("{{\"id\":{},\"message\":{},\"actor\":{},\"branch\":{},\"time\":{},\"state\":{},\"parents\":[", json_text(commit.id), json_text(commit.message),
                                  json_text(commit.actor), json_text(commit.branch), commit.time, json_text(commit.state));
    for (std::size_t index = 0; index < commit.parents.size(); ++index) out += (index ? "," : "") + json_text(commit.parents[index]);
    out += against ? "],\"changed\":[" : "],\"files\":[";
    bool first = true;
    for (const auto& [path, object] : commit.files) {
        if (against)
            if (const auto was = against->files.find(path); was != against->files.end() && was->second == object) continue;
        out += (first ? "" : ",") + json_text(path), first = false;
    }
    if (against)
        for (const auto& [path, object] : against->files)
            if (!commit.files.contains(path)) out += (first ? "" : ",") + json_text(path), first = false;
    return out + "]}";
}

std::string HistoryOperations::said(const Commit& commit) const {
    if (!by_change) return commit_text(commit);
    static const Commit nothing;
    const auto parent = commit.parents.empty() ? std::expected<Commit, std::string>(nothing) : history_.commit_of(commit.parents.front());
    return commit_text(commit, parent ? &*parent : &nothing);
}

std::string HistoryOperations::shown_now() const {
    if (!shown_commit.empty()) return shown_commit;
    const auto head = history_.resolve("HEAD");
    return head ? *head : std::string();
}

std::expected<std::string, std::string> HistoryOperations::run(std::string_view operation, mlibs::json::Node parameters, std::string_view actor) {
    changed.clear();
    undo.clear();
    if (operation != "switch" && operation != "revert" && operation != "merge") return perform(operation, parameters, actor);
    // Where the history and its sources are, for the request that takes this back.
    const Texts before = sources_.texts();
    const std::string branch = history_.head_branch(), seen = shown_commit;
    const auto head = history_.resolve("HEAD");
    auto done = perform(operation, parameters, actor);
    if (!done || !head) return done;
    const Texts after = sources_.texts();
    changed = changes_between(before, after);
    const auto now = history_.resolve(branch);
    const bool moved = now && *now != *head, to_seen = !seen.empty() && !moved;
    if (changed.empty() && !moved && branch == history_.head_branch() && seen == shown_commit) return done;
    const auto there = history_.texts_of(to_seen ? seen : *head);
    const SourceChanges besides = there ? changes_between(*there, before) : SourceChanges{};
    undo = std::format(R"({{"op":{},"to":{}{},"force":true{},"expects":{}}})", json_text(names_.switch_to), json_text(to_seen ? seen : branch),
                       moved ? std::format(R"(,"at":{})", json_text(*head)) : std::string(), besides.empty() ? std::string() : std::format(R"(,"texts":{})", json_of(besides)),
                       expectation(changed, after));
    return done;
}

std::expected<std::string, std::string> HistoryOperations::perform(std::string_view operation, mlibs::json::Node parameters, std::string_view actor) {
    refused_next.clear();
    const auto refuse = [this](std::string why, std::string_view as = openas::error_code::invalid_argument) {
        refused_as = as;
        return std::unexpected(std::move(why));
    };
    const std::string_view not_found = openas::error_code::not_found, failed = openas::error_code::failed, theirs_to_say = {};
    // What is shown, as texts: the commit seen, else the branch's last.
    const auto shown_texts = [&] { return history_.texts_of(shown_now().empty() ? std::string("HEAD") : shown_now()); };
    const auto optional_at = [&](std::optional<std::string>& kept) -> std::optional<std::string_view> {
        kept = parameters["at"].text();
        return kept ? std::optional<std::string_view>(*kept) : std::nullopt;
    };

    if (operation == "history") {
        const std::string branch = text_of(parameters, "branch", history_.head_branch());
        const auto limit = static_cast<std::size_t>(std::max<double>(0, parameters["limit"].number().value_or(50)));
        std::string out = std::format("{{\"head\":{},\"branches\":{{", json_text(history_.head_branch()));
        bool first = true;
        for (const auto& [name, id] : history_.branches()) out += std::format("{}{}:{}", first ? "" : ",", json_text(name), json_text(id)), first = false;
        out += "},\"tags\":{";
        first = true;
        for (const auto& [name, id] : history_.tags()) out += std::format("{}{}:{}", first ? "" : ",", json_text(name), json_text(id)), first = false;
        out += "},\"log\":[";
        first = true;
        for (const Commit& commit : history_.log(branch, limit)) out += (first ? "" : ",") + said(commit), first = false;
        const auto shown = shown_texts();
        return out + std::format("],\"uncommitted\":{}}}", !shown || *shown != sources_.texts());
    }
    if (operation == "commit") {
        const std::string message = text_of(parameters, "message");
        if (message.empty()) return refuse("a commit says what it is: `message`");
        auto commit = history_.commit(sources_.texts(), message, std::string(actor), sources_.state());
        if (!commit) return refuse(commit.error(), failed);
        return said(*commit);
    }
    if (operation == "branch") {
        const std::string name = text_of(parameters, "name");
        std::optional<std::string> at;
        auto made = history_.branch(name, optional_at(at));
        if (!made) return refuse(made.error());
        return std::format("{{\"branch\":{},\"at\":{}}}", json_text(name), json_text(*made));
    }
    if (operation == "switch") {
        const std::string to = text_of(parameters, "to");
        // As an undo asks: where the branch is put, the changes not committed to have there, and what must be as it left it.
        const auto put_at = parameters["at"].text();
        const auto besides = parameters["texts"] ? read_source_changes(parameters["texts"]) : std::expected<SourceChanges, std::string>();
        if (!besides) return refuse(std::format("`texts`: {}", besides.error()));
        if (const auto others = not_as_expected(parameters["expects"], sources_.texts()); !others.empty()) {
            std::string listed;
            for (const std::string& path : others) listed += std::format("{}{}", listed.empty() ? "" : ", ", path);
            return refuse(std::format("changed since: {}. Nothing is switched", listed), "conflict");
        }
        // Changes not committed: what runs is not the commit shown (the branch's last, or one seen).
        const auto shown = shown_texts();
        if (shown && *shown != sources_.texts() && !parameters["force"].boolean().value_or(false))
            return refuse(std::format("the design has changes not committed: {} them, or switch with force (they are dropped)", names_.commit), failed);
        const auto branches = history_.branches();
        if (put_at && !branches.contains(to)) return refuse(std::format("`at` puts a branch at a commit, and `{}` is no branch", to));
        auto at = history_.resolve(put_at.value_or(to));
        if (!at) return refuse(std::format("{} ({} lists the branches and tags)", at.error(), names_.list), not_found);
        auto texts = history_.texts_of(*at);
        if (!texts) return refuse(texts.error(), failed);
        auto applied = sources_.apply(with_changes(std::move(*texts), *besides), Sources::Reason::switch_to);
        if (!applied) return refuse(applied.error(), theirs_to_say);
        if (!branches.contains(to)) {  // a commit, seen: the branch stays; a commit keeps it there, a branch made of it is one
            shown_commit = *at;
            return with(std::move(*applied), std::format("\"branch\":{},\"at\":{},\"detached\":true", json_text(history_.head_branch()), json_text(*at)));
        }
        shown_commit.clear();
        if (put_at) (void)history_.move_branch(to, *at);
        (void)history_.switch_to(to);
        return with(std::move(*applied), std::format("\"branch\":{},\"at\":{}", json_text(to), json_text(*at)));
    }
    if (operation == "revert") {
        auto id = history_.resolve(text_of(parameters, "to"));
        if (!id) return refuse(std::format("{} ({} lists the branches and tags)", id.error(), names_.list), not_found);
        auto texts = history_.texts_of(*id);
        if (!texts) return refuse(texts.error(), failed);
        auto applied = sources_.apply(*texts, Sources::Reason::undo);
        if (!applied) return refuse(applied.error(), theirs_to_say);
        auto commit = history_.commit(sources_.texts(), std::format("back to {}", id->substr(0, 8)), std::string(actor), sources_.state());
        shown_commit.clear();
        return commit ? with(std::move(*applied), std::format("\"commit\":{}", said(*commit))) : *applied;
    }
    if (operation == "diff") {
        const std::string from = text_of(parameters, "from", "HEAD");
        auto before = history_.texts_of(from);
        if (!before) return refuse(before.error(), not_found);
        const auto to = parameters["to"].text();
        Texts after;
        if (to) {
            auto texts = history_.texts_of(*to);
            if (!texts) return refuse(texts.error(), not_found);
            after = std::move(*texts);
        } else {
            after = sources_.texts();  // what runs now
        }
        std::set<std::string> paths;
        for (const auto& [path, text] : *before) paths.insert(path);
        for (const auto& [path, text] : after) paths.insert(path);
        std::string out = std::format("{{\"from\":{},\"to\":{},\"files\":[", json_text(from), json_text(to.value_or("running")));
        bool first = true;
        for (const auto& path : paths) {
            const std::string old_text = before->contains(path) ? before->at(path) : std::string();
            const std::string new_text = after.contains(path) ? after.at(path) : std::string();
            if (old_text == new_text) continue;
            const LineChange change = changed_lines(old_text, new_text);
            out += std::format("{}{{\"line\":{},\"before\":{},\"after\":{},\"path\":{}}}", first ? "" : ",", change.line, json_text(change.before), json_text(change.after), json_text(path));
            first = false;
        }
        return out + "]}";
    }
    // `offer`: texts made elsewhere — a participant's edits while it was offline — as a branch of their own, at the
    // commit they were made from; HEAD stays. `merge` then takes them in, as the domain merges.
    if (operation == "offer") {
        const auto base_id = history_.resolve(text_of(parameters, "base"));
        if (!base_id) return refuse(std::format("{} (`base`: the commit the texts were made from, as {} gives the head)", base_id.error(), names_.list), not_found);
        const auto given = read_source_changes(parameters["texts"]);
        if (!given) return refuse(std::format("`texts`, the state made offline, whole: {}", given.error()));
        const Texts texts = with_changes({}, *given);
        std::string by(actor.empty() ? std::string_view("someone") : actor);
        std::ranges::replace(by, ':', '-');
        const std::string branch = std::format("offline/{}/{}", by, text_of(parameters, "name", "edits"));
        if (!valid_ref_name(branch)) return refuse(std::format("`{}` is no branch's name: letters, digits, `-`, `_`, `.` between slashes", branch));
        if (history_.resolve(branch)) return refuse(std::format("the branch {} is there already: offer under another `name`, or merge it first", branch), failed);
        if (auto made = history_.branch(branch, *base_id); !made) return refuse(made.error(), failed);
        auto committed = history_.commit_on(branch, texts, text_of(parameters, "message", "edits made offline"), std::string(actor), "");
        if (!committed) return refuse(std::format("{} (nothing differs from the commit it was made from)", committed.error()), failed);
        return std::format(R"({{"branch":{},"base":{},"commit":{},"next":[{{"why":"take the offline edits in","request":{{"op":{},"from":{}}}}}]}})", json_text(branch),
                           json_text(*base_id), said(*committed), json_text(names_.merge), json_text(branch));
    }
    if (operation == "merge") {
        const std::string from = text_of(parameters, "from");
        auto theirs_id = history_.resolve(from);
        auto ours_id = history_.resolve("HEAD");
        if (!theirs_id) return refuse(std::format("{} ({} lists the branches and tags)", theirs_id.error(), names_.list), not_found);
        if (!ours_id) return refuse("nothing committed on this branch to merge into", failed);
        const auto base_id = history_.common_ancestor("HEAD", *theirs_id);
        // Into what runs now: changes not committed are ours too, never dropped (a commit seen is not designed on: the branch's last then).
        auto ours = shown_commit.empty() ? std::expected<Texts, std::string>(sources_.texts()) : history_.texts_of(*ours_id);
        auto theirs = history_.texts_of(*theirs_id);
        if (!ours || !theirs) return refuse(!ours ? ours.error() : theirs.error(), failed);
        Texts base;
        if (base_id)
            if (auto texts = history_.texts_of(*base_id)) base = std::move(*texts);
        // As the domain merges, where it does: places changed apart listed by address, each settled by an operation
        // (theirs taken on ours) or kept as ours.
        auto result = merged(sources_, base, *ours, *theirs);
        if (!result) return refuse(result.error(), failed);
        std::vector<std::pair<std::string, std::string>> keep;
        for (const auto& item : parameters["keep"].items()) keep.emplace_back(item["address"].text().value_or(""), item["property"].text().value_or(""));
        std::vector<const MergeConflict*> open;
        for (const MergeConflict& conflict : result->conflicts)
            if (!std::ranges::contains(keep, std::pair{conflict.address, conflict.property})) open.push_back(&conflict);
        if (!open.empty()) {
            std::string listed, ways = "[", kept;
            for (const MergeConflict* conflict : open) {
                listed += std::format("{}{}{}", listed.empty() ? "" : ", ", result->by_lines ? json_text(conflict->address) : conflict->address,
                                      conflict->property.empty() ? "" : " " + conflict->property);
                if (!conflict->take_theirs.empty())
                    ways += std::format("{}{}", ways.size() > 1 ? "," : "",
                                        way_out(std::format("take theirs at {} {} ({} in place of {}), then merge again", conflict->address, conflict->property, conflict->theirs,
                                                            conflict->ours),
                                                conflict->take_theirs));
                kept += std::format("{}{{\"address\":{},\"property\":{}}}", kept.empty() ? "" : ",", json_text(conflict->address), json_text(conflict->property));
            }
            ways += std::format("{}{}]", ways.size() > 1 ? "," : "",
                                way_out("keep ours at every place changed apart", std::format(R"({{"op":"{}","from":{},"keep":[{}]}})", names_.merge, json_text(from), kept)));
            refused_next = std::move(ways);
            return refuse(result->by_lines ? std::format("both branches changed the same lines of [{}]: nothing merged — {} one side to agree and merge again, or keep ours", listed, names_.edit)
                                           : std::format("both branches changed [{}] apart: nothing merged — take theirs at each by its request, or merge again keeping ours", listed),
                          "conflict");
        }
        auto applied = sources_.apply(result->texts, Sources::Reason::edit);
        if (!applied) return refuse(applied.error(), theirs_to_say);
        auto commit = history_.commit(sources_.texts(), std::format("merge {}", from), std::string(actor), sources_.state(), std::vector<std::string>{*ours_id, *theirs_id});
        shown_commit.clear();
        const std::string kept_ours = std::format("\"kept\":{}", result->conflicts.size());
        return commit ? with(with(std::move(*applied), std::format("\"commit\":{}", said(*commit))), kept_ours) : with(std::move(*applied), kept_ours);
    }
    if (operation == "tag") {
        const std::string name = text_of(parameters, "name");
        std::optional<std::string> at;
        auto tagged = history_.tag(name, optional_at(at));
        if (!tagged) return refuse(tagged.error());
        return std::format("{{\"tag\":{},\"at\":{}}}", json_text(name), json_text(*tagged));
    }
    if (operation == "retention") {
        // Which branches are kept and for how long (the plan 2026-12-21's AS5): read, or written with `keep`; the
        // commits it retains now, counted.
        if (parameters["keep"] && !parameters["keep"].is_null()) {
            auto read = read_retention(std::format(R"({{"$format":{},"keep":{}}})", json_text(retention_format), parameters["keep"].dump()));
            if (!read) return refuse(read.error());
            if (auto written = history_.set_retention(*read); !written) return refuse(written.error(), failed);
        }
        std::string policy = write_retention(history_.retention());
        while (!policy.empty() && policy.back() == '\n') policy.pop_back();
        const double now = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        return std::format(R"({{"retention":{},"retained":{}}})", policy, history_.retained(now).size());
    }
    return refuse(std::format("the history has no operation `{}`", operation));
}

void HistoryOperations::refuse(Answer& answer, std::string_view said, std::string_view history_request) const {
    answer.fail(refused_as.empty() ? std::string_view(openas::error_code::failed) : refused_as, said, openas::exit_code::failed,
                refused_next.empty() ? std::format("[{}]", way_out("the history as it is", history_request)) : refused_next);
}

}  // namespace meng::agent
