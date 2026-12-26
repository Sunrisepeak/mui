// A subject's history, kept by content (meng.agent:history; D-151, D-160).
module meng.agent;

import std;
import mcpplibs.os;
import mlibs.base64;
import mlibs.hash;
import mlibs.json;

namespace meng::agent {

namespace {

std::string hash_of(std::string_view text) { return std::format("{:016x}", mlibs::hash::Fnv1a{}.text(text).value()); }

std::filesystem::path path_of(std::string_view utf8) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
}

// A name as the file system is asked for it: on Windows in the long spelling, so that a history deep in a project (its
// objects four names below the directory it keeps) is read and written past the 260 characters a name may otherwise
// have; the name itself elsewhere. Names said in answers stay as given.
std::filesystem::path on_disk(const std::filesystem::path& name) { return mcpplibs::os::fs::extended(name); }

bool hex_id(std::string_view word) {
    return word.size() >= 4 && std::ranges::all_of(word, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || c == '-'; });
}

// A commit as it is kept: its id is this text's hash.
std::string text_of(const Commit& commit) {
    std::string out = "{\"parents\":[";
    for (std::size_t index = 0; index < commit.parents.size(); ++index) out += (index ? "," : "") + json_text(commit.parents[index]);
    out += std::format("],\"message\":{},\"actor\":{},\"branch\":{},\"time\":{},\"state\":{},\"files\":{{", json_text(commit.message), json_text(commit.actor),
                       json_text(commit.branch), commit.time, json_text(commit.state));
    bool first = true;
    for (const auto& [path, object] : commit.files) out += std::format("{}{}:{}", first ? "" : ",", json_text(path), json_text(object)), first = false;
    // What changed is the subject's own JSON: kept as it is when it parses, else left out.
    const bool parses = !commit.changes.empty() && mlibs::json::Document::parse(commit.changes, "changes").has_value();
    return out + std::format("}},\"changes\":{}}}", parses ? commit.changes : std::string("null"));
}

std::vector<std::string_view> lines_of(std::string_view text) {
    std::vector<std::string_view> out;
    for (const auto line : std::views::split(text, '\n')) out.emplace_back(line.begin(), line.end());
    return out;
}

// What a side did to the base: each change a range of base lines replaced.
struct Hunk {
    std::size_t from = 0, to = 0;  // base lines [from, to)
    std::vector<std::string_view> lines;
    friend bool operator==(const Hunk&, const Hunk&) = default;
};

std::vector<Hunk> hunks(const std::vector<std::string_view>& base, const std::vector<std::string_view>& side) {
    // What both begin and end with is the same: only what lies between is compared, so an edit of a few lines in a long
    // text costs what it changed.
    std::size_t head = 0;
    while (head < base.size() && head < side.size() && base[head] == side[head]) ++head;
    std::size_t tail = 0;
    while (tail < base.size() - head && tail < side.size() - head && base[base.size() - 1 - tail] == side[side.size() - 1 - tail]) ++tail;
    // The longest common subsequence, then the runs between its matches.
    const std::size_t rows = base.size() - head - tail, columns = side.size() - head - tail;
    std::vector<std::uint32_t> table((rows + 1) * (columns + 1), 0);
    const auto cell = [&](std::size_t row, std::size_t column) -> std::uint32_t& { return table[row * (columns + 1) + column]; };
    for (std::size_t row = rows; row-- > 0;)
        for (std::size_t column = columns; column-- > 0;)
            cell(row, column) = base[head + row] == side[head + column] ? cell(row + 1, column + 1) + 1 : std::max(cell(row + 1, column), cell(row, column + 1));
    std::vector<Hunk> out;
    std::size_t row = 0, column = 0;
    Hunk open{0, 0, {}};
    bool changing = false;
    const auto flush = [&] {
        if (changing) out.push_back(open);
        changing = false;
    };
    while (row < rows || column < columns) {
        if (row < rows && column < columns && base[head + row] == side[head + column]) {
            flush();
            ++row;
            ++column;
            continue;
        }
        if (!changing) open = Hunk{head + row, head + row, {}}, changing = true;
        if (column < columns && (row == rows || cell(row, column + 1) >= cell(row + 1, column))) {
            open.lines.push_back(side[head + column++]);
        } else {
            open.to = head + ++row;
        }
    }
    flush();
    return out;
}

// A text's lines as they are counted: a final line break ends the last one.
std::vector<std::string_view> written_lines(std::string_view text) {
    if (text.empty()) return {};
    if (text.ends_with('\n')) text.remove_suffix(1);
    if (text.empty()) return {std::string_view{}};
    return lines_of(text);
}

}  // namespace

bool valid_ref_name(std::string_view name) {
    if (name.empty() || name.size() > 100 || name == "HEAD" || name.front() == '/' || name.back() == '/' || name.contains("//") || name.contains(".."))
        return false;
    if (hex_id(name) && name.size() >= 16) return false;
    return std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '/';
    });
}

TextMerge merge_text(std::string_view base, std::string_view ours, std::string_view theirs) {
    if (ours == theirs || theirs == base) return {std::string(ours), false};
    if (ours == base) return {std::string(theirs), false};
    const auto base_lines = lines_of(base);
    auto our_hunks = hunks(base_lines, lines_of(ours)), their_hunks = hunks(base_lines, lines_of(theirs));
    // Both sides' changes in base order; two that touch the same lines are one change or a conflict.
    std::vector<Hunk> all;
    std::size_t mine = 0, other = 0;
    while (mine < our_hunks.size() || other < their_hunks.size()) {
        if (other == their_hunks.size() || (mine < our_hunks.size() && our_hunks[mine].from < their_hunks[other].from)) {
            all.push_back(our_hunks[mine++]);
        } else if (mine == our_hunks.size() || their_hunks[other].from < our_hunks[mine].from) {
            all.push_back(their_hunks[other++]);
        } else if (our_hunks[mine] == their_hunks[other]) {
            all.push_back(our_hunks[mine++]);
            ++other;
        } else {
            return {std::string(ours), true};
        }
        if (all.size() >= 2) {
            const Hunk& before = all[all.size() - 2];
            const Hunk& last = all.back();
            if (last.from < before.to || (last.from == before.from && last.from == last.to)) return {std::string(ours), true};
        }
    }
    std::string out;
    std::size_t line = 0;
    bool first = true;
    const auto put = [&](std::string_view text) {
        out += std::format("{}{}", first ? "" : "\n", text);
        first = false;
    };
    for (const Hunk& hunk : all) {
        for (; line < hunk.from; ++line) put(base_lines[line]);
        for (const auto added : hunk.lines) put(added);
        line = hunk.to;
    }
    for (; line < base_lines.size(); ++line) put(base_lines[line]);
    return {std::move(out), false};
}

std::vector<TextHunk> text_hunks(std::string_view before, std::string_view after) {
    const auto base = written_lines(before), side = written_lines(after);
    std::vector<TextHunk> out;
    std::size_t line = 0, base_end = 0;  // of the hunks before: where they end in `after` and in `before`
    for (const Hunk& hunk : hunks(base, side)) {
        line += hunk.from - base_end;
        TextHunk one{.line = line + 1, .before_line = hunk.from + 1};
        for (std::size_t at = hunk.from; at < hunk.to; ++at) one.removed.emplace_back(base[at]);
        for (const std::string_view added : hunk.lines) one.added.emplace_back(added);
        line += one.added.size();
        base_end = hunk.to;
        out.push_back(std::move(one));
    }
    return out;
}

LineCounts line_counts(std::span<const TextHunk> hunks) {
    LineCounts counts;
    for (const TextHunk& hunk : hunks) counts.added += hunk.added.size(), counts.removed += hunk.removed.size();
    return counts;
}

History::History(std::filesystem::path directory) : directory_(std::move(directory)) {}

std::optional<std::string> History::read(const std::filesystem::path& file) const {
    std::ifstream in(on_disk(file), std::ios::binary);
    if (!in) return std::nullopt;
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::expected<void, std::string> History::write(const std::filesystem::path& file, std::string_view text) const {
    std::error_code error;
    const auto target = on_disk(file);
    std::filesystem::create_directories(target.parent_path(), error);
    const auto partial = std::filesystem::path(target).concat(".partial");
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out) return std::unexpected(std::format("{} cannot be written", mcpplibs::os::fs::generic_utf8(file)));
    }
    std::filesystem::rename(partial, target, error);
    if (error) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::generic_utf8(file), error.message()));
    return {};
}

std::expected<std::string, std::string> History::put_object(std::string_view text) {
    const std::string hash = hash_of(text);
    for (int attempt = 0; attempt < 64; ++attempt) {
        const std::string id = attempt == 0 ? hash : std::format("{}-{}", hash, attempt);
        const auto file = directory_ / "objects" / id;
        const auto there = read(file);
        if (there && *there == text) return id;
        if (there) continue;  // the same hash, another text: the next id
        if (auto written = write(file, text); !written) return std::unexpected(written.error());
        return id;
    }
    return std::unexpected(std::string("the store has too many texts of one hash"));
}

std::optional<std::string> History::ref(std::string_view kind, std::string_view name) const {
    auto text = read(directory_ / "refs" / kind / path_of(name));
    if (!text) return std::nullopt;
    while (!text->empty() && (text->back() == '\n' || text->back() == '\r')) text->pop_back();
    return text;
}

std::map<std::string, std::string> History::refs(std::string_view kind) const {
    std::map<std::string, std::string> out;
    const auto root = on_disk(directory_ / "refs" / kind);
    std::error_code error;
    for (auto it = std::filesystem::recursive_directory_iterator(root, error); !error && it != std::default_sentinel; it.increment(error)) {  // the sentinel: two iterators compared is a function the NDK's std module does not always give
        if (!it->is_regular_file()) continue;
        const std::string name = mcpplibs::os::fs::generic_utf8(it->path().lexically_relative(root));
        if (auto commit = ref(kind, name)) out.emplace(name, std::move(*commit));
    }
    return out;
}

std::string History::head_branch() const {
    auto head = read(directory_ / "HEAD");
    if (!head) return "main";
    while (!head->empty() && (head->back() == '\n' || head->back() == '\r')) head->pop_back();
    return head->empty() ? std::string("main") : *head;
}

std::map<std::string, std::string> History::branches() const { return refs("heads"); }
std::map<std::string, std::string> History::tags() const { return refs("tags"); }

std::expected<Commit, std::string> History::commit_of(std::string_view id) const {
    const auto text = read(directory_ / "commits" / path_of(std::format("{}.json", id)));
    if (!text) return std::unexpected(std::format("no commit `{}`", id));
    const auto document = mlibs::json::Document::parse(*text, std::format("commits/{}.json", id));
    if (!document) return std::unexpected(std::format("commit {}: {}", id, document.error().text()));
    const mlibs::json::Node value = document->root();
    Commit commit;
    commit.id = std::string(id);
    for (const mlibs::json::Node& parent : value["parents"].items())
        if (auto name = parent.text()) commit.parents.push_back(std::move(*name));
    commit.message = value["message"].text().value_or("");
    commit.actor = value["actor"].text().value_or("");
    commit.branch = value["branch"].text().value_or("");
    commit.state = value["state"].text().value_or("");
    commit.time = value["time"].number().value_or(0);
    if (const auto changes = value["changes"]; changes && !changes.is_null()) commit.changes = changes.dump();
    for (const auto& [path, object] : value["files"].members())
        if (auto name = object.text()) commit.files.emplace(path, std::move(*name));
    return commit;
}

std::expected<std::string, std::string> History::resolve(std::string_view name) const {
    std::size_t back = 0;
    if (const auto tilde = name.find('~'); tilde != std::string_view::npos) {
        const auto count = name.substr(tilde + 1);
        if (count.empty()) back = 1;
        else if (std::from_chars(count.data(), count.data() + count.size(), back).ec != std::errc{}) return std::unexpected(std::format("`{}`: ~ takes a count", name));
        name = name.substr(0, tilde);
    }
    std::optional<std::string> found;
    if (name == "HEAD") found = ref("heads", head_branch());
    if (!found && valid_ref_name(name)) found = ref("heads", name);
    if (!found && valid_ref_name(name)) found = ref("tags", name);
    if (!found && hex_id(name)) {
        // A commit's id, or a prefix of one that only it has.
        std::vector<std::string> matches;
        std::error_code error;
        for (auto each = std::filesystem::directory_iterator(on_disk(directory_ / "commits"), error); !error && each != std::default_sentinel; each.increment(error)) {
            const auto& entry = *each;
            const std::string stem = mcpplibs::os::fs::generic_utf8(entry.path().stem());
            if (stem.starts_with(name)) matches.push_back(stem);
        }
        if (matches.size() > 1) return std::unexpected(std::format("`{}` names {} commits: give more of the id", name, matches.size()));
        if (matches.size() == 1) found = matches.front();
    }
    if (!found) return std::unexpected(std::format("no branch, tag or commit `{}`", name));
    for (; back > 0; --back) {
        auto commit = commit_of(*found);
        if (!commit) return std::unexpected(commit.error());
        if (commit->parents.empty()) return std::unexpected(std::format("`{}` goes back past the first commit", name));
        found = commit->parents.front();
    }
    return *found;
}

std::expected<std::map<std::string, std::string>, std::string> History::texts_of(std::string_view name) const {
    auto id = resolve(name);
    if (!id) return std::unexpected(id.error());
    auto commit = commit_of(*id);
    if (!commit) return std::unexpected(commit.error());
    std::map<std::string, std::string> out;
    for (const auto& [path, object] : commit->files) {
        auto text = read(directory_ / "objects" / path_of(object));
        if (!text) return std::unexpected(std::format("commit {}: the text of {} is missing ({})", *id, path, object));
        out.emplace(path, std::move(*text));
    }
    return out;
}

std::expected<Commit, std::string> History::commit(const std::map<std::string, std::string>& texts, std::string message, std::string actor,
                                                               std::string state, std::optional<std::vector<std::string>> parents, std::string changes) {
    return commit_to(head_branch(), texts, std::move(message), std::move(actor), std::move(state), std::move(parents), std::move(changes));
}

std::expected<Commit, std::string> History::commit_on(std::string_view branch, const std::map<std::string, std::string>& texts,
                                                                  std::string message, std::string actor, std::string state) {
    if (!valid_ref_name(branch)) return std::unexpected(std::format("`{}` cannot name a branch (letters, digits, - _ . /)", branch));
    if (!ref("heads", branch))
        if (const auto at = resolve("HEAD"))
            if (auto made = write(directory_ / "refs" / "heads" / path_of(branch), *at + "\n"); !made) return std::unexpected(made.error());
    return commit_to(std::string(branch), texts, std::move(message), std::move(actor), std::move(state), std::nullopt, {});
}

std::expected<std::filesystem::path, std::string> History::keep_picture(std::span<const std::uint8_t> png) {
    const std::string_view bytes(reinterpret_cast<const char*>(png.data()), png.size());
    const auto file = directory_ / "pictures" / path_of(hash_of(bytes) + ".png");
    if (const auto there = read(file); there && *there == bytes) return file;
    if (auto written = write(file, bytes); !written) return std::unexpected(written.error());
    return file;
}

std::optional<std::filesystem::path> History::thumbnail(std::string_view commit) const {
    const auto text = read(directory_ / "thumbnails.json");
    if (!text) return std::nullopt;
    const auto map = mlibs::json::Document::parse(*text, "thumbnails.json");
    const auto name = map ? map->root()[commit].text() : std::nullopt;
    if (!name) return std::nullopt;
    auto file = directory_ / "pictures" / path_of(*name);
    std::error_code error;
    return std::filesystem::exists(on_disk(file), error) ? std::optional(std::move(file)) : std::nullopt;
}

std::expected<void, std::string> History::set_thumbnail(std::string_view commit, const std::filesystem::path& picture) {
    // The map again, this commit's picture set: kept by key.
    std::map<std::string, std::string> names;
    if (const auto text = read(directory_ / "thumbnails.json"))
        if (const auto map = mlibs::json::Document::parse(*text, "thumbnails.json"))
            for (const auto& [key, value] : map->root().members())
                if (auto name = value.text()) names.insert_or_assign(key, std::move(*name));
    names.insert_or_assign(std::string(commit), mcpplibs::os::fs::generic_utf8(picture.filename()));
    std::string out = "{";
    for (const auto& [key, name] : names) out += std::format("{}{}:{}", out.size() > 1 ? "," : "", json_text(key), json_text(name));
    return write(directory_ / "thumbnails.json", out + "}");
}

std::expected<Commit, std::string> History::commit_to(const std::string& branch_name, const std::map<std::string, std::string>& texts,
                                                                  std::string message, std::string actor, std::string state,
                                                                  std::optional<std::vector<std::string>> parents, std::string changes) {
    Commit commit;
    commit.message = std::move(message);
    commit.actor = std::move(actor);
    commit.branch = branch_name;
    commit.state = std::move(state);
    commit.changes = std::move(changes);
    commit.time = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto last = ref("heads", branch_name);
    if (parents) commit.parents = std::move(*parents);
    else if (last) commit.parents.push_back(*last);
    for (const auto& [path, text] : texts) {
        auto object = put_object(text);
        if (!object) return std::unexpected(object.error());
        commit.files.emplace(path, std::move(*object));
    }
    if (last && commit.parents.size() <= 1)
        if (auto previous = commit_of(*last); previous && previous->files == commit.files)
            return std::unexpected(std::format("nothing changed since {}", *last));
    const std::string text = text_of(commit);
    commit.id = hash_of(text);
    if (auto written = write(directory_ / "commits" / path_of(commit.id + ".json"), text); !written) return std::unexpected(written.error());
    if (auto moved = write(directory_ / "refs" / "heads" / path_of(branch_name), commit.id + "\n"); !moved) return std::unexpected(moved.error());
    if (!read(directory_ / "HEAD") && branch_name == head_branch())
        if (auto head = write(directory_ / "HEAD", branch_name + "\n"); !head) return std::unexpected(head.error());
    return commit;
}

std::expected<std::string, std::string> History::branch(std::string_view name, std::optional<std::string_view> at) {
    if (!valid_ref_name(name)) return std::unexpected(std::format("`{}` cannot name a branch (letters, digits, - _ . /)", name));
    if (ref("heads", name)) return std::unexpected(std::format("a branch `{}` is there already", name));
    auto commit = resolve(at.value_or("HEAD"));
    if (!commit) return std::unexpected(commit.error());
    if (auto written = write(directory_ / "refs" / "heads" / path_of(name), *commit + "\n"); !written) return std::unexpected(written.error());
    return *commit;
}

std::expected<std::string, std::string> History::move_branch(std::string_view name, std::string_view at) {
    if (!ref("heads", name)) return std::unexpected(std::format("no branch `{}`", name));
    auto commit = resolve(at);
    if (!commit) return std::unexpected(commit.error());
    if (auto written = write(directory_ / "refs" / "heads" / path_of(name), *commit + "\n"); !written) return std::unexpected(written.error());
    return *commit;
}

std::expected<std::string, std::string> History::switch_to(std::string_view branch_name) {
    const auto last = ref("heads", branch_name);
    if (!last) return std::unexpected(std::format("no branch `{}`", branch_name));
    if (auto written = write(directory_ / "HEAD", std::format("{}\n", branch_name)); !written) return std::unexpected(written.error());
    return *last;
}

std::expected<std::string, std::string> History::tag(std::string_view name, std::optional<std::string_view> at) {
    if (!valid_ref_name(name)) return std::unexpected(std::format("`{}` cannot name a tag (letters, digits, - _ . /)", name));
    if (ref("tags", name)) return std::unexpected(std::format("a tag `{}` is there already", name));
    auto commit = resolve(at.value_or("HEAD"));
    if (!commit) return std::unexpected(commit.error());
    if (auto written = write(directory_ / "refs" / "tags" / path_of(name), *commit + "\n"); !written) return std::unexpected(written.error());
    return *commit;
}

std::vector<Commit> History::log(std::string_view name, std::size_t limit) const {
    std::vector<Commit> out;
    auto id = resolve(name);
    for (std::optional<std::string> next = id ? std::optional(*id) : std::nullopt; next && out.size() < limit;) {
        auto commit = commit_of(*next);
        if (!commit) break;
        next = commit->parents.empty() ? std::nullopt : std::optional(commit->parents.front());
        out.push_back(std::move(*commit));
    }
    return out;
}

std::optional<std::string> History::common_ancestor(std::string_view first, std::string_view second) const {
    auto from = resolve(first), to = resolve(second);
    if (!from || !to) return std::nullopt;
    // Every commit the first reaches, then the second's nearest among them (breadth first).
    std::set<std::string> reached;
    std::deque<std::string> queue{*from};
    while (!queue.empty()) {
        const std::string id = queue.front();
        queue.pop_front();
        if (!reached.insert(id).second) continue;
        if (auto commit = commit_of(id))
            for (const auto& parent : commit->parents) queue.push_back(parent);
    }
    std::set<std::string> seen;
    queue = {*to};
    while (!queue.empty()) {
        const std::string id = queue.front();
        queue.pop_front();
        if (reached.contains(id)) return id;
        if (!seen.insert(id).second) continue;
        if (auto commit = commit_of(id))
            for (const auto& parent : commit->parents) queue.push_back(parent);
    }
    return std::nullopt;
}

// The retention policy (retention.json in the history's directory).
std::string write_retention(const Retention& retention) {
    std::string keep;
    for (const Keep& rule : retention.keep)
        keep += std::format(R"({}{{"branches":{}{}}})", keep.empty() ? "" : ",", json_text(rule.branches), rule.days ? std::format(R"(,"days":{})", *rule.days) : std::string());
    return std::format(R"({{"$format":{},"keep":[{}]}})", json_text(retention_format), keep) + "\n";
}

std::expected<Retention, std::string> read_retention(std::string_view text) {
    const auto document = mlibs::json::Document::parse(text, "retention");
    if (!document) return std::unexpected(document.error().text());
    const mlibs::json::Node root = document->root();
    if (!root.is_object()) return std::unexpected(std::string("a retention is an object: {\"$format\":\"retention@1\",\"keep\":[{\"branches\":\"main\"}]}"));
    if (root["$format"].text().value_or("") != retention_format) return std::unexpected(std::format("`$format` is `{}`", retention_format));
    for (const auto& member : root.members())
        if (member.first != "$format" && member.first != "keep") return std::unexpected(std::format("`{}` is no member of a retention (it has `keep`)", member.first));
    Retention out{.keep = {}};
    std::size_t index = 0;
    for (const mlibs::json::Node rule : root["keep"].items()) {
        const std::string where = std::format("keep/{}", index++);
        if (!rule.is_object()) return std::unexpected(std::format("{}: a rule is {{\"branches\":…, \"days\"?:…}}", where));
        for (const auto& member : rule.members())
            if (member.first != "branches" && member.first != "days")
                return std::unexpected(std::format("{}: `{}` is no member of a rule (it has `branches`, `days`)", where, member.first));
        Keep keep;
        keep.branches = rule["branches"].text().value_or("");
        const std::string_view stem = keep.branches.ends_with('*') ? std::string_view(keep.branches).substr(0, keep.branches.size() - 1) : std::string_view(keep.branches);
        if (keep.branches.empty() || (!stem.empty() && !valid_ref_name(stem.ends_with('/') ? stem.substr(0, stem.size() - 1) : stem)))
            return std::unexpected(std::format("{}: `branches` is a branch's name, or a prefix ending in `*` (\"release/*\", \"*\")", where));
        if (rule["days"] && !rule["days"].is_null()) {
            const auto days = rule["days"].number();
            if (!days || !(*days > 0)) return std::unexpected(std::format("{}: `days` is a number above 0", where));
            keep.days = *days;
        }
        out.keep.push_back(std::move(keep));
    }
    return out;
}

Retention History::retention() const {
    const auto text = read(directory_ / "retention.json");
    if (!text) return {};
    auto policy = read_retention(*text);
    return policy ? std::move(*policy) : Retention{};
}

std::expected<void, std::string> History::set_retention(const Retention& retention) { return write(directory_ / "retention.json", write_retention(retention)); }

std::vector<std::string> History::retained(double now) const {
    const Retention policy = retention();
    std::set<std::string> kept;
    for (const auto& tagged : tags()) kept.insert(tagged.second);
    if (auto head = resolve("HEAD")) kept.insert(*head);
    for (const auto& [name, last] : branches()) {
        const auto rule = std::ranges::find_if(policy.keep, [&](const Keep& keep) {
            return keep.branches.ends_with('*') ? std::string_view(name).starts_with(std::string_view(keep.branches).substr(0, keep.branches.size() - 1)) : name == keep.branches;
        });
        if (rule == policy.keep.end()) continue;
        // The branch's commits, its last always; with `days`, those that are newer, along every parent.
        const double since = rule->days ? now - *rule->days * 86400 : -std::numeric_limits<double>::infinity();
        std::deque<std::string> queue{last};
        std::set<std::string> seen;
        while (!queue.empty()) {
            const std::string id = queue.front();
            queue.pop_front();
            if (!seen.insert(id).second) continue;
            auto commit = commit_of(id);
            if (!commit || (id != last && commit->time < since)) continue;
            kept.insert(id);
            for (const auto& parent : commit->parents) queue.push_back(parent);
        }
    }
    return {kept.begin(), kept.end()};
}

// ── a workspace: domains' sources under one history ──

bool is_text(std::string_view bytes) noexcept {
    for (std::size_t at = 0; at < bytes.size();) {
        const auto first = static_cast<unsigned char>(bytes[at]);
        const std::size_t length = first < 0x80 ? 1 : first >= 0xC2 && first < 0xE0 ? 2 : first >= 0xE0 && first < 0xF0 ? 3 : first >= 0xF0 && first < 0xF5 ? 4 : 0;
        if (first == 0 || length == 0 || at + length > bytes.size()) return false;
        char32_t code = length == 1 ? first : first & (0x7Fu >> length);
        for (std::size_t more = 1; more < length; ++more) {
            const auto next = static_cast<unsigned char>(bytes[at + more]);
            if ((next & 0xC0) != 0x80) return false;
            code = (code << 6) | (next & 0x3F);
        }
        if ((length == 3 && code < 0x800) || (length == 4 && (code < 0x10000 || code > 0x10FFFF)) || (code >= 0xD800 && code < 0xE000)) return false;
        at += length;
    }
    return true;
}

std::string source_hash(std::string_view text) { return std::format("{:016x}", mlibs::hash::fnv1a(text)); }

SourceChanges changes_between(const std::map<std::string, std::string>& from, const std::map<std::string, std::string>& to) {
    SourceChanges out;
    for (const auto& [path, text] : to)
        if (const auto was = from.find(path); was == from.end() || was->second != text) out.emplace(path, text);
    for (const auto& [path, text] : from)
        if (!to.contains(path)) out.emplace(path, std::nullopt);
    return out;
}
std::map<std::string, std::string> with_changes(std::map<std::string, std::string> texts, const SourceChanges& changes) {
    for (const auto& [path, text] : changes) {
        if (text) texts.insert_or_assign(path, *text);
        else texts.erase(path);
    }
    return texts;
}
std::string source_json(std::string_view bytes) {
    if (is_text(bytes)) return json_text(bytes);
    return std::format(R"({{"base64":{}}})", json_text(mlibs::base64::encode(std::span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()))));
}
std::string json_of(const SourceChanges& changes) {
    std::string out;
    for (const auto& [path, text] : changes) out += std::format("{}{}:{}", out.empty() ? "" : ",", json_text(path), text ? source_json(*text) : std::string("null"));
    return std::format("{{{}}}", out);
}
std::expected<std::optional<std::string>, std::string> read_source(mlibs::json::Node value) {
    if (!value || value.is_null()) return std::nullopt;
    if (auto text = value.text()) return std::move(*text);
    const auto coded = value["base64"].text();
    if (!coded) return std::unexpected(std::string("a source is its whole text, {\"base64\": …} where its bytes are no text, or null to take it out"));
    const auto bytes = mlibs::base64::decode(*coded);
    if (!bytes) return std::unexpected(bytes.error());
    return std::string(bytes->begin(), bytes->end());
}
std::expected<SourceChanges, std::string> read_source_changes(mlibs::json::Node given) {
    if (!given.is_object()) return std::unexpected(std::string("sources are given as an object, each one's path to its whole text"));
    SourceChanges out;
    for (const auto& [path, value] : given.members()) {
        auto text = read_source(value);
        if (!text) return std::unexpected(std::format("`{}`: {}", path, text.error()));
        out.emplace(path, std::move(*text));
    }
    return out;
}
std::expected<std::string, std::string> with_stretch(std::string_view text, std::string_view find, std::string_view put) {
    if (find.empty()) return std::unexpected(std::string("`find` is empty: give the stretch to change (a new source is given as its whole text)"));
    const bool windows = text.contains("\r\n");
    // With the text's own line breaks.
    const auto broken = [&](std::string_view given) {
        std::string out;
        for (std::size_t index = 0; index < given.size(); ++index) {
            if (given[index] == '\r' && index + 1 < given.size() && given[index + 1] == '\n') continue;
            if (given[index] == '\n' && windows) out += '\r';
            out += given[index];
        }
        return out;
    };
    const auto places = [&](std::string_view wanted) {
        std::vector<std::size_t> out;
        for (auto at = text.find(wanted); at != std::string_view::npos; at = text.find(wanted, at + 1)) out.push_back(at);
        return out;
    };
    std::string wanted(find);
    std::vector<std::size_t> found = places(wanted);
    if (found.empty()) wanted = broken(find), found = places(wanted);
    if (found.empty()) return std::unexpected(std::string("`find` is not in it (it is matched exactly, its spaces too: read the text with `sources`)"));
    if (found.size() > 1) {
        std::string lines;
        for (std::size_t index = 0; index < found.size() && index < 8; ++index)
            lines += std::format("{}{}", index == 0 ? "" : ", ", std::ranges::count(text.substr(0, found[index]), '\n') + 1);
        return std::unexpected(std::format("`find` is in it {} times, at lines {}{}: give more of the text around the one meant", found.size(), lines, found.size() > 8 ? " …" : ""));
    }
    std::string out(text.substr(0, found.front()));
    out += broken(put);
    out += text.substr(found.front() + wanted.size());
    return out;
}
std::expected<std::optional<std::string>, std::string> read_source_edit(mlibs::json::Node value, const std::string* now) {
    if (!value.is_object() || (!value["find"] && !value["put"])) return read_source(value);
    const auto find = value["find"].text(), put = value["put"].text();
    if (!find || !put) return std::unexpected(std::string("one stretch of a source is {\"find\": …, \"put\": …}, both texts"));
    if (!now) return std::unexpected(std::string("it is not there, so no stretch of it is: a new source is given as its whole text"));
    auto made = with_stretch(*now, *find, *put);
    if (!made) return std::unexpected(made.error());
    return std::move(*made);
}
std::expected<SourceChanges, std::string> read_source_edits(mlibs::json::Node given, const std::map<std::string, std::string>& texts) {
    if (!given.is_object()) return std::unexpected(std::string("sources are given as an object, each one's path to its whole text, or to {\"find\": …, \"put\": …}"));
    SourceChanges out;
    for (const auto& [path, value] : given.members()) {
        const auto now = texts.find(std::string(path));
        auto text = read_source_edit(value, now == texts.end() ? nullptr : &now->second);
        if (!text) return std::unexpected(std::format("`{}`: {}", path, text.error()));
        out.emplace(path, std::move(*text));
    }
    return out;
}
std::string changed_lines_json(const std::map<std::string, std::string>& before, const std::map<std::string, std::string>& after) {
    std::string out;
    for (const auto& [path, text] : after) {
        const auto was = before.find(path);
        if (was != before.end() && was->second == text) continue;
        std::size_t first = 1, last = std::max<std::size_t>(1, static_cast<std::size_t>(std::ranges::count(text, '\n')) + (text.ends_with('\n') ? 0 : 1));  // a new one: all of it
        if (was != before.end()) {
            const LineChange change = changed_lines(was->second, text);
            first = change.line, last = change.line + static_cast<std::size_t>(std::ranges::count(change.after, '\n'));
        }
        out += std::format("{}{}:[{},{}]", out.empty() ? "" : ",", json_text(path), first, last);
    }
    return std::format("{{{}}}", out);
}
std::string expectation(const SourceChanges& changes, const std::map<std::string, std::string>& texts) {
    std::string out;
    for (const auto& [path, text] : changes) {
        const auto found = texts.find(path);
        out += std::format("{}{}:{}", out.empty() ? "" : ",", json_text(path), found == texts.end() ? std::string("null") : std::format("\"{}\"", source_hash(found->second)));
    }
    return std::format("{{{}}}", out);
}
std::vector<std::string> not_as_expected(mlibs::json::Node expects, const std::map<std::string, std::string>& texts) {
    std::vector<std::string> out;
    for (const auto& [path, hash] : expects.members()) {
        const auto found = texts.find(std::string(path));
        const bool same = found == texts.end() ? hash.is_null() : hash.text() == source_hash(found->second);
        if (!same) out.emplace_back(path);
    }
    return out;
}

Merged merge_lines(const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours, const std::map<std::string, std::string>& theirs) {
    Merged out{.texts = {}, .conflicts = {}, .by_lines = true};
    std::set<std::string> paths;
    for (const auto& [path, text] : ours) paths.insert(path);
    for (const auto& [path, text] : theirs) paths.insert(path);
    for (const std::string& path : paths) {
        // A source a side has not is one it removed (or never had): its text there is none.
        const bool in_ours = ours.contains(path), in_theirs = theirs.contains(path);
        const TextMerge result = merge_text(base.contains(path) ? base.at(path) : std::string(), in_ours ? ours.at(path) : std::string(), in_theirs ? theirs.at(path) : std::string());
        if (result.conflict) {
            out.conflicts.push_back({.address = path, .property = {}, .base = "null", .ours = "null", .theirs = "null", .take_theirs = {}});
            if (in_ours) out.texts.emplace(path, ours.at(path));
        } else if (!result.text.empty() || (in_ours && in_theirs)) {
            out.texts.emplace(path, result.text);
        }
    }
    return out;
}
std::expected<Merged, std::string> merged(Sources& sources, const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours,
                                          const std::map<std::string, std::string>& theirs) {
    if (auto structured = sources.merge(base, ours, theirs)) return std::move(*structured);
    return merge_lines(base, ours, theirs);
}

std::expected<void, std::string> Workspace::mount(std::string name, Sources& sources) {
    const bool named = !name.empty() && std::ranges::all_of(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'; });
    if (!named) return std::unexpected(std::format("`{}` is no domain's name: letters, digits, '-' and '_'", name));
    if (std::ranges::contains(mounted_, name, &std::pair<std::string, Sources*>::first)) return std::unexpected(std::format("`{}` is mounted already", name));
    mounted_.emplace_back(std::move(name), &sources);
    return {};
}

std::map<std::string, std::string> Workspace::texts() {
    std::map<std::string, std::string> all;
    for (const auto& [name, sources] : mounted_)
        for (auto& [path, text] : sources->texts()) all.emplace(std::format("{}/{}", name, path), std::move(text));
    return all;
}

std::expected<std::string, std::string> Workspace::apply(const std::map<std::string, std::string>& texts, Reason reason) {
    // Each domain's share, its paths without its name; a path under none is no source here.
    std::vector<std::map<std::string, std::string>> shares(mounted_.size());
    for (const auto& [path, text] : texts) {
        const auto slash = path.find('/');
        const auto domain = slash == std::string::npos ? mounted_.end()
                                                       : std::ranges::find(mounted_, std::string_view(path).substr(0, slash), &std::pair<std::string, Sources*>::first);
        if (domain == mounted_.end()) return std::unexpected(std::format("`{}` is under no domain of this workspace", path));
        shares[static_cast<std::size_t>(domain - mounted_.begin())].emplace(path.substr(slash + 1), text);
    }
    std::string changed = "{";
    std::vector<std::pair<Sources*, std::map<std::string, std::string>>> done;  // what each changed one had before
    for (std::size_t index = 0; index < mounted_.size(); ++index) {
        auto& [name, sources] = mounted_[index];
        auto before = sources->texts();
        if (before == shares[index]) continue;
        auto answered = sources->apply(shares[index], reason);
        if (!answered) {
            for (auto& [undone, had] : std::views::reverse(done)) (void)undone->apply(had, Reason::undo);
            return std::unexpected(std::format("{}: {}", name, answered.error()));
        }
        changed += std::format("{}\"{}\":{}", done.empty() ? "" : ",", name, answered->empty() ? std::string("{}") : *answered);
        done.emplace_back(sources, std::move(before));
    }
    return changed + "}";
}

std::optional<std::expected<Merged, std::string>> Workspace::merge(const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours,
                                                                   const std::map<std::string, std::string>& theirs) {
    // Each state's share of a domain, its paths without its name.
    const auto share = [](const std::map<std::string, std::string>& texts, std::string_view name) {
        std::map<std::string, std::string> out;
        for (const auto& [path, text] : texts)
            if (path.size() > name.size() && path.starts_with(name) && path[name.size()] == '/') out.emplace(path.substr(name.size() + 1), text);
        return out;
    };
    Merged out;
    bool any = false;
    for (const auto& [name, sources] : mounted_) {
        const auto was = share(base, name), mine = share(ours, name), yours = share(theirs, name);
        auto merged = sources->merge(was, mine, yours);
        if (merged) {
            if (!*merged) return std::unexpected(std::format("{}: {}", name, merged->error()));
            any = true;
            for (auto& [path, text] : (*merged)->texts) out.texts.emplace(std::format("{}/{}", name, path), std::move(text));
            for (MergeConflict& conflict : (*merged)->conflicts) {
                conflict.address = std::format("{}/{}", name, conflict.address);
                out.conflicts.push_back(std::move(conflict));
            }
            continue;
        }
        Merged lines = merge_lines(was, mine, yours);
        for (auto& [path, text] : lines.texts) out.texts.emplace(std::format("{}/{}", name, path), std::move(text));
        for (MergeConflict& conflict : lines.conflicts) {
            conflict.address = std::format("{}/{}", name, conflict.address);
            out.conflicts.push_back(std::move(conflict));
        }
    }
    if (!any) return std::nullopt;
    return out;
}

std::map<std::string, std::string> Workspace::files() {
    std::map<std::string, std::string> all;
    for (const auto& [name, sources] : mounted_)
        for (auto& [file, hash] : sources->files()) all.emplace(std::format("{}/{}", name, file), std::move(hash));
    return all;
}
std::expected<std::pair<Sources*, std::string_view>, std::string> Workspace::under(std::string_view name) const {
    const auto slash = name.find('/');
    const auto domain = slash == std::string_view::npos ? mounted_.end() : std::ranges::find(mounted_, name.substr(0, slash), &std::pair<std::string, Sources*>::first);
    if (domain == mounted_.end()) return std::unexpected(std::format("`{}` is under no domain of this workspace", name));
    return std::pair{domain->second, name.substr(slash + 1)};
}
std::expected<std::string, std::string> Sources::file_bytes(std::string_view name) { return std::unexpected(std::format("no file `{}` is named here", name)); }
std::expected<void, std::string> Sources::bring_file(std::string_view name, std::string_view) { return std::unexpected(std::format("`{}`: no files are kept here", name)); }

std::expected<std::string, std::string> Workspace::file_bytes(std::string_view name) {
    const auto found = under(name);
    return found ? found->first->file_bytes(found->second) : std::unexpected(found.error());
}
std::expected<void, std::string> Workspace::bring_file(std::string_view name, std::string_view bytes) {
    const auto found = under(name);
    return found ? found->first->bring_file(found->second, bytes) : std::unexpected(found.error());
}

std::string Workspace::state() {
    std::string all;
    for (const auto& [name, sources] : mounted_) all += std::format("{}{}={}", all.empty() ? "" : ";", name, sources->state());
    return all;
}

}  // namespace meng::agent
