// meng.agent:history — a subject's history (D-151, D-160; D-173: the kernel's, for any domain): its states as
// commits, each every source's text, on branches, with tags, kept in a directory its owner names and addressed by
// content:
//   objects/<id>        a text, its id its hash (a different text of the same
//                       hash gets the next free id: the store checks, it never guesses)
//   commits/<id>.json   {parents, message, actor, time, branch, state, files: {path: object}, changes}
//   refs/heads/<name>   a branch's last commit; refs/tags/<name> a tag's
//   HEAD                the branch being worked on
// What a source is — an interface's TypeScript, a definition of matter, a scene — is the owner's: a design
// adapter gives the texts and takes them back. Live Design's verbs for an interface are Meng Studio's designer's (mstudio.designer) over
// this store; a material lab's are its own over the same.
export module meng.agent:history;

import std;
import mlibs.json;

export namespace meng::agent {

class Answer;  // :envelope's; HistoryOperations::refuse says a refusal to one

struct Commit {
    std::string id;
    std::vector<std::string> parents;
    std::string message, actor, branch;
    double time = 0;                           // seconds since the epoch
    std::string state;                         // the subject's state when committed, as its hash ("" when not known): what an interface shows, a field's cells
    std::map<std::string, std::string> files;  // a source's path → its text's object
    std::string changes;                       // what the step changed, as the subject says it: JSON ("" when not known)
};

// Which branches a history keeps, and for how long (the plan 2026-12-21's AS5; `retention@1`, the workspace's data,
// `retention.json` in the history's directory): each rule names branches — a name, or a prefix ending in `*`
// ("release/*"; "*" every branch) — and keeps the commits they reach, or only those of its last `days`. A branch's rule
// is the first that matches it; a branch none matches keeps nothing of its own. Each tag's commit, and the last commit
// of the branch worked on and of each kept branch, are always kept. No policy written keeps every branch whole.
struct Keep {
    std::string branches = "*";
    std::optional<double> days;
};
struct Retention {
    std::vector<Keep> keep{Keep{}};
};
inline constexpr std::string_view retention_format = "retention@1";
[[nodiscard]] std::string write_retention(const Retention& retention);
// A policy read back. Error: what is wrong, where ("keep/1: `days` is a number above 0").
[[nodiscard]] std::expected<Retention, std::string> read_retention(std::string_view text);

class History {
public:
    // The store in `directory` (an application's .omui/design, a lab's own); made when first written.
    explicit History(std::filesystem::path directory);

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }
    // The branch HEAD names ("main" before the first commit).
    [[nodiscard]] std::string head_branch() const;
    // The commit a name means: a branch, a tag, a commit's id (or a prefix of
    // one that only it has), each with `~n` for its n-th first parent.
    [[nodiscard]] std::expected<std::string, std::string> resolve(std::string_view name) const;
    [[nodiscard]] std::expected<Commit, std::string> commit_of(std::string_view id) const;
    // A commit's texts, by path.
    [[nodiscard]] std::expected<std::map<std::string, std::string>, std::string> texts_of(std::string_view name) const;

    // The texts as a commit on HEAD's branch (or with `parents` given: a
    // merge's two). Texts the same as the branch's last commit's are no commit.
    std::expected<Commit, std::string> commit(const std::map<std::string, std::string>& texts, std::string message, std::string actor,
                                                   std::string state, std::optional<std::vector<std::string>> parents = std::nullopt,
                                                   std::string changes = {});
    // The texts as a commit on another branch than HEAD's (a variant's), the
    // branch made at HEAD's commit when it is not there; HEAD stays.
    std::expected<Commit, std::string> commit_on(std::string_view branch, const std::map<std::string, std::string>& texts, std::string message,
                                                      std::string actor, std::string state);
    // A picture (PNG) kept by content under pictures/: its file.
    std::expected<std::filesystem::path, std::string> keep_picture(std::span<const std::uint8_t> png);
    // A commit's picture, once one is kept for it (a thumbnail: thumbnails.json).
    [[nodiscard]] std::optional<std::filesystem::path> thumbnail(std::string_view commit) const;
    std::expected<void, std::string> set_thumbnail(std::string_view commit, const std::filesystem::path& picture);
    // A branch at a commit (HEAD's when none); HEAD stays where it is.
    std::expected<std::string, std::string> branch(std::string_view name, std::optional<std::string_view> at = std::nullopt);
    // A branch that is there put at another commit: what takes a merge back, so that it can be made again.
    std::expected<std::string, std::string> move_branch(std::string_view name, std::string_view at);
    // HEAD on another branch; its last commit's id.
    std::expected<std::string, std::string> switch_to(std::string_view branch);
    std::expected<std::string, std::string> tag(std::string_view name, std::optional<std::string_view> at = std::nullopt);

    // Branches and tags, each with its commit.
    [[nodiscard]] std::map<std::string, std::string> branches() const;
    [[nodiscard]] std::map<std::string, std::string> tags() const;
    // A branch's commits, newest first, along first parents.
    [[nodiscard]] std::vector<Commit> log(std::string_view name, std::size_t limit = 100) const;
    // The nearest commit both reach (a merge's base), if any.
    [[nodiscard]] std::optional<std::string> common_ancestor(std::string_view first, std::string_view second) const;
    // The retention policy (none written: every branch whole), written; and the commits it retains at `now` (seconds
    // since the epoch), by id, in order.
    [[nodiscard]] Retention retention() const;
    std::expected<void, std::string> set_retention(const Retention& retention);
    [[nodiscard]] std::vector<std::string> retained(double now) const;

private:
    std::expected<Commit, std::string> commit_to(const std::string& branch, const std::map<std::string, std::string>& texts, std::string message,
                                                      std::string actor, std::string state, std::optional<std::vector<std::string>> parents,
                                                      std::string changes);
    [[nodiscard]] std::expected<std::string, std::string> put_object(std::string_view text);
    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& file) const;
    std::expected<void, std::string> write(const std::filesystem::path& file, std::string_view text) const;
    [[nodiscard]] std::optional<std::string> ref(std::string_view kind, std::string_view name) const;
    [[nodiscard]] std::map<std::string, std::string> refs(std::string_view kind) const;

    std::filesystem::path directory_;
};

// A name a branch or tag may have: letters, digits, `-`, `_`, `.` and `/`
// between words; never a commit's id form, `HEAD`, or with `~`.
[[nodiscard]] bool valid_ref_name(std::string_view name);

// A source's text as a hash (16 hex digits): the same text, the same hash, on every machine — what a reader says it has.
[[nodiscard]] std::string source_hash(std::string_view text);
// Sources to put in, by path: each one's whole new text; none: taken out.
using SourceChanges = std::map<std::string, std::optional<std::string>>;
[[nodiscard]] SourceChanges changes_between(const std::map<std::string, std::string>& from, const std::map<std::string, std::string>& to);
[[nodiscard]] std::map<std::string, std::string> with_changes(std::map<std::string, std::string> texts, const SourceChanges& changes);
// As a request carries them, {path: text} — null for one taken out, {"base64": …} where its bytes are no text (a picture)
// — and read from one. Error: not an object, or a source given as neither.
[[nodiscard]] std::string source_json(std::string_view bytes);
// Whether a source's bytes are text: UTF-8 with no NUL (a picture, a glTF's buffer: no).
[[nodiscard]] bool is_text(std::string_view bytes) noexcept;
[[nodiscard]] std::string json_of(const SourceChanges& changes);
[[nodiscard]] std::expected<SourceChanges, std::string> read_source_changes(mlibs::json::Node given);
[[nodiscard]] std::expected<std::optional<std::string>, std::string> read_source(mlibs::json::Node value);
// One stretch of a source's text put anew: `find`, which is in it exactly once, replaced by `put`. Line breaks are taken
// as the text's own (a text of CR LF lines keeps them). Error: `find` empty, not there, or there more than once (at which
// lines: more of the text around the one meant tells it apart).
[[nodiscard]] std::expected<std::string, std::string> with_stretch(std::string_view text, std::string_view find, std::string_view put);
// A source as an operation that edits it takes it, over what it is now (`now`: none, it is not there): as `read_source`
// reads it, and {"find": …, "put": …} for one stretch of the text that is there. And several, {path: each}.
[[nodiscard]] std::expected<std::optional<std::string>, std::string> read_source_edit(mlibs::json::Node value, const std::string* now);
[[nodiscard]] std::expected<SourceChanges, std::string> read_source_edits(mlibs::json::Node given, const std::map<std::string, std::string>& texts);
// Where an edit changed them, as its answer says it: {path: [first, last]}, the lines from 1 of each source that is
// there and was another (lines taken out: the line they were at, both).
[[nodiscard]] std::string changed_lines_json(const std::map<std::string, std::string>& before, const std::map<std::string, std::string>& after);
// The hashes the changed sources have in `texts`, {path: hash} (null: not there): what a request that takes the change back
// `expects`, so it is never put over another's. And the sources that are not as a request expects them.
[[nodiscard]] std::string expectation(const SourceChanges& changes, const std::map<std::string, std::string>& texts);
[[nodiscard]] std::vector<std::string> not_as_expected(mlibs::json::Node expects, const std::map<std::string, std::string>& texts);

// Three texts' merge, by whole lines: what changed on one side only taken, the
// same change on both taken once; overlapping different changes a conflict.
struct TextMerge {
    std::string text;
    bool conflict = false;
};
[[nodiscard]] TextMerge merge_text(std::string_view base, std::string_view ours, std::string_view theirs);

// Two texts' differences by whole lines, the comparison `merge_text` makes: each run of lines that is not the same in
// both, in order. A final line break ends the last line, it starts no empty one.
struct TextHunk {
    std::size_t line = 1;         // where the run is in `after`, from 1 (lines only taken out: the line after them)
    std::size_t before_line = 1;  // … and in `before`
    std::vector<std::string> removed, added;
};
[[nodiscard]] std::vector<TextHunk> text_hunks(std::string_view before, std::string_view after);
// How many lines the runs put in and take out.
struct LineCounts {
    std::size_t added = 0, removed = 0;
};
[[nodiscard]] LineCounts line_counts(std::span<const TextHunk> hunks);

// Where two texts differ, by whole lines: the first line that does (from 1), and the lines there before and after.
struct LineChange {
    std::size_t line = 1;
    std::string before, after;
};
[[nodiscard]] LineChange changed_lines(std::string_view before, std::string_view after);

// A merge a domain makes of its own (the plan 2026-12-21's MK2): ours with theirs' changes that meet none of ours, and
// each place both sides changed apart — its address and property as the design service names them (a path and a
// pointer where the domain names none), its value in the three states (JSON; "null": not there) and the request of the
// domain's catalog that puts theirs in ours' place (empty: none; the place is kept as ours, or edited by hand).
struct MergeConflict {
    std::string address, property;
    std::string base, ours, theirs;
    std::string take_theirs;
};
struct Merged {
    std::map<std::string, std::string> texts;  // ours kept at every conflict
    std::vector<MergeConflict> conflicts;
    bool by_lines = false;  // no domain merged it: whole lines, a conflict a source's path
};
// Three states of texts merged by whole lines, a source at a time: a source one side removed and the other left as it was is
// removed; one whose lines both changed apart is a conflict at its path, ours kept.
[[nodiscard]] Merged merge_lines(const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours, const std::map<std::string, std::string>& theirs);

// What is designed, to its history (D-160's L0): a subject's sources as they are now, and a way to make them
// others. A domain's design adapter is this — an interface's scripts run at once, a project's files a build
// runs, a definition of matter prepared and stepped.
class Sources {
public:
    virtual ~Sources() = default;
    // Every source's text as it is now (path → text): a state of the design.
    [[nodiscard]] virtual std::map<std::string, std::string> texts() = 0;
    // Why texts are put in — how a subject may present the change (an interface shows a switch as a switch).
    enum class Reason : std::uint8_t { edit, switch_to, undo };
    // These texts put into what runs (each that differs; where sources come and go, one that is not among
    // them is no longer there); what changed, as the subject says it: a JSON object.
    virtual std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) = 0;
    // What runs now, as a hash ("" when it is not known here).
    [[nodiscard]] virtual std::string state() = 0;
    // The files its texts name that are no texts of it (a glTF, an image): each by the name they call it, with the hash of
    // its bytes ("sha256:<hex>") — what a copy of the design elsewhere needs beside them. One's bytes; and one brought
    // here for texts to come. None by default.
    [[nodiscard]] virtual std::map<std::string, std::string> files() { return {}; }
    [[nodiscard]] virtual std::expected<std::string, std::string> file_bytes(std::string_view name) { return std::unexpected(std::format("no file `{}` is named here", name)); }
    virtual std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) {
        (void)bytes;
        return std::unexpected(std::format("`{}`: no files are kept here", name));
    }
    // Three states of its texts merged as the domain knows its structure (MK2): what each side changed apart taken,
    // the same change once, a place changed apart a conflict. None: it merges by lines (`merge_text`), the history's
    // way for any text. Error: a state that does not read.
    [[nodiscard]] virtual std::optional<std::expected<Merged, std::string>> merge(const std::map<std::string, std::string>& base,
                                                                                const std::map<std::string, std::string>& ours,
                                                                                const std::map<std::string, std::string>& theirs) {
        (void)base, (void)ours, (void)theirs;
        return std::nullopt;
    }
};
// The three merged as the sources' domain merges, by lines where it has no way of its own.
[[nodiscard]] std::expected<Merged, std::string> merged(Sources& sources, const std::map<std::string, std::string>& base, const std::map<std::string, std::string>& ours,
                                                        const std::map<std::string, std::string>& theirs);

// Several domains' sources designed as one (D-160's workspace, D-204's composition): each mounted under a name, its
// paths under it ("ui/main.ts", "animation/rise.animation.xdef.json"); one history over them all, so a commit holds
// every domain's texts and a switch or an undo puts each back. It is sources itself: the history knows no domain.
class Workspace final : public Sources {
public:
    // `sources` under `name` (letters, digits, '-' and '_'; each once), kept by reference: they outlive the workspace.
    std::expected<void, std::string> mount(std::string name, Sources& sources);
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    // Each domain whose texts differ is given its own, in the order mounted; one that refuses puts those already
    // changed back as they were, and the refusal says whose it was. A path under no domain is refused. What changed:
    // {"<name>": what that domain answered, …}.
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    // Each domain's state by name ("ui=…;animation=…"): what runs, whole.
    [[nodiscard]] std::string state() override;
    // Each domain's files, under its name.
    [[nodiscard]] std::map<std::string, std::string> files() override;
    [[nodiscard]] std::expected<std::string, std::string> file_bytes(std::string_view name) override;
    std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) override;
    // Each domain's share merged its own way where it has one, by lines where it has none; a conflict's address under
    // the domain's name ("animation/rise/objects/ball"). None when no domain merges by itself.
    [[nodiscard]] std::optional<std::expected<Merged, std::string>> merge(const std::map<std::string, std::string>& base,
                                                                        const std::map<std::string, std::string>& ours,
                                                                        const std::map<std::string, std::string>& theirs) override;

private:
    // The domain a name is under, and the name in it. Error: none.
    [[nodiscard]] std::expected<std::pair<Sources*, std::string_view>, std::string> under(std::string_view name) const;
    std::vector<std::pair<std::string, Sources*>> mounted_;
};

// A commit as an operation answers it: {id, message, actor, branch, time, state, parents, files: [paths]} —
// or, against another commit (its parent), `changed` in place of `files`: the sources that are not the same
// in both, those it has no longer among them.
[[nodiscard]] std::string commit_text(const Commit& commit, const Commit* against = nullptr);

// The history's operations over any subject's sources (D-151's verbs; D-160's L1), one implementation for every
// domain: a subject's catalog declares them under its own names and gives each request here. Each answers a
// JSON object, or says why not.
//   history  {branch?, limit?}  → {head, branches, tags, log, uncommitted}
//   commit   {message}          → the commit
//   branch   {name, at?}        → {branch, at}
//   switch   {to, force?}       → what changed, {branch, at, detached?}; refused with changes not committed. As an undo
//                                 asks it besides: `at` puts the branch at a commit, `texts` the changes not committed
//                                 there, `expects` refuses it where a source has changed since (`undo`)
//   revert   {to}               → what changed, {commit}: the texts of `to` put back, as a new commit
//   diff     {from?, to?}       → {from, to, files: [{path, line, before, after}]} (`to` none: what runs now)
//   merge    {from, keep?}      → what changed, {commit}: into what runs now, changes not committed with it (they are in
//                                 the commit the merge makes), as the sources' domain merges (`Sources::merge`), else by
//                                 lines per source; a source one side removed and the other left as it was is
//                                 removed. Places changed apart merge nothing: refused `conflict`, each listed by
//                                 address with the request that takes theirs (`refused_next`); `keep` [{address,
//                                 property}] keeps ours at those
//   tag      {name, at?}        → {tag, at}
//   retention {keep?}           → {retention, retained}: the policy (written first when `keep` is given) and how
//                                 many commits it retains now
//   offer    {base, texts, name?, message?} → {branch, base, commit, next}: texts made elsewhere (a participant's
//                                 edits while offline) committed as `offline/<actor>/<name>` at `base`; HEAD stays, and
//                                 `merge` from that branch takes them in
// What the subject calls the operations an answer advises (its catalog's names): "design.history.commit".
struct HistoryNames {
    std::string list = "history", commit = "commit", edit = "edit", merge = "merge", switch_to = "switch";
};
class HistoryOperations {
public:
    HistoryOperations(History& history, Sources& sources, HistoryNames names = {}) : history_(history), sources_(sources), names_(std::move(names)) {}

    std::expected<std::string, std::string> run(std::string_view operation, mlibs::json::Node parameters, std::string_view actor);
    // What kind of refusal the last run's was (openas's error codes): `invalid-argument` for a request that could
    // not be accepted as written, `not-found` for a branch, tag or commit that is not there, `conflict` for a
    // merge both sides changed, `failed` for one well formed that could not be done as things are (nothing
    // changed to commit, changes not committed before a switch). Empty: the sources refused what was put in —
    // the reason is theirs to give.
    std::string_view refused_as;
    // The last refusal's ways out, a JSON array of {why, request} (empty: none of its own): a merge's conflicts, each
    // with the request that takes theirs and the merge again keeping ours.
    std::string refused_next;
    // The last run's refusal said to `answer`: its kind, `said` (what run answered), and its ways out — where it has
    // none of its own, the history as it is (`history_request`, the domain's request that lists it).
    void refuse(Answer& answer, std::string_view said, std::string_view history_request) const;
    // What the last run changed of the sources (a switch, a revert, a merge), and the request that takes it back (a `switch`
    // under the domain's name): the branch as it was — at the commit it was at, so what a merge took in can be merged
    // again — with the changes not committed then, refused where a source has changed since. Empty: nothing changed.
    SourceChanges changed;
    std::string undo;
    // The commit shown: one seen (a switch to a commit that is no branch's last), else the branch's last ("" when none).
    [[nodiscard]] std::string shown_now() const;
    std::string shown_commit;
    // A commit is answered with the sources it changed (against its first parent) in place of all it holds:
    // for a design of many sources, where a commit touches one.
    bool by_change = false;
    // A commit as these operations answer it.
    [[nodiscard]] std::string said(const Commit& commit) const;

private:
    std::expected<std::string, std::string> perform(std::string_view operation, mlibs::json::Node parameters, std::string_view actor);
    History& history_;
    Sources& sources_;
    HistoryNames names_;
};

}  // namespace meng::agent
