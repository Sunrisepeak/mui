// omui.ui.base:changes — what a design changed (LD4, D-469): a model of its steps since the files
// were last written, and three elements over it, so that nothing of it lies over the design. A mark
// for a bar (`+n −m`, nothing where nothing changed), a card of the latest steps, and a view with
// each step's lines. The model is plain data: who keeps it (Meng Studio, the designer of `omui
// dev`) sets the signal, and every element follows.
export module omui.ui.base:changes;

import std;
import omui.core;
import omui.view;
import meng.agent;

export namespace omui {

// One step of a design, of one source: who, in what words, which file and line, how many lines in
// and out, the runs of lines themselves, the node it is seen at, when, and its commit.
struct DesignStep {
    std::uint64_t id = 0;
    std::string who;       // the participant: "agent:ada", "person"
    std::string say;       // in its maker's words, else what it did
    std::string path;      // the source, as design.sources names it
    std::size_t line = 1;  // the first line it changed, from 1
    std::size_t added = 0, removed = 0;
    std::vector<meng::agent::TextHunk> hunks;
    std::string node;    // where it is seen ("": nowhere)
    double at = 0;       // seconds on the runtime's clock
    std::string commit;  // its commit in the design's history ("": none)
    friend bool operator==(const DesignStep& one, const DesignStep& other) noexcept;
};

struct DesignChanges {
    std::vector<DesignStep> steps;       // oldest first
    std::size_t added = 0, removed = 0;  // lines in and out of what is on disk, by what runs
    friend bool operator==(const DesignChanges& one, const DesignChanges& other) noexcept;
};

// What the view shows: the step chosen (0: the newest, as it comes) and whose steps are listed ("":
// everyone's).
struct ChangesShown {
    std::uint64_t chosen = 0;
    std::string who;
    friend bool operator==(const ChangesShown& one, const ChangesShown& other) noexcept;
};

// Each step of a design since its files were last written (LD4, D-469): who, in what words, which
// file and lines, seen where, taken back alone. The one account of them, kept by whoever shows
// the design's changes: design.changes answers it, and the mark, the card and the window show it.
class DesignSteps {
public:
    // A change of `path` from `before` to `after`; nothing where no line differs.
    void record(std::string who, std::string say, std::string path, std::string before,
                std::string after, std::string node, double at);
    // The commit ("" where none was made) of the steps recorded since the last call, and their
    // maker's words where the step said them (`say`: "" leaves them).
    void named(const std::string& commit, const std::string& say);
    void clear();
    void drop(std::string_view path);  // its file was written
    // The source `path` without step `id`: `current` with that step's lines as they were before it,
    // what came after it kept. Refused where later changes are in the same lines, or where the step
    // is not one listed.
    [[nodiscard]] std::expected<std::string, std::string> without(std::uint64_t id,
                                                                  std::string_view current) const;
    [[nodiscard]] const DesignStep* find(std::uint64_t id) const;
    [[nodiscard]] const std::vector<DesignStep>& all() const noexcept {
        return steps_;
    }
private:
    struct Texts {
        std::string before, after;
    };
    std::vector<DesignStep> steps_;
    std::vector<Texts> texts_;  // beside them
    std::uint64_t next_ = 1;
    std::size_t unnamed_ = 0;  // the last steps, which have no commit yet
};

// "+12 −3"; "" where nothing went in or out.
[[nodiscard]] std::string changes_said(std::size_t added, std::size_t removed);
// The title of a window of the changes of `application`: "Changes — Notes".
[[nodiscard]] std::string changes_window_title(std::string_view application);
// A participant as a person reads it: "ada" of "agent:ada", "You" of the person.
[[nodiscard]] std::string participant_said(std::string_view who);

struct ChangesMarkOptions {
    std::string id = "changes";
    Signal<DesignChanges> model;
    std::function<void()> on_press;
};
// The mark: the icon and `+n −m`, a button; nothing at all where nothing changed.
[[nodiscard]] Element changes_mark(ChangesMarkOptions options);

struct ChangesCardOptions {
    std::string id = "changes.card";
    Signal<DesignChanges> model;
    std::size_t at_most = 12;  // the newest steps
};
// The card: whose each step is, its words, file:line and their lines, newest first.
[[nodiscard]] Element changes_card(ChangesCardOptions options);

struct ChangesViewOptions {
    std::string id = "changes.view";
    Signal<DesignChanges> model;
    Signal<ChangesShown> shown;  // what is chosen and filtered; the view changes it
    // None: the control is not there.
    std::function<void(std::uint64_t step)> take_back;
    std::function<void(std::uint64_t step)> show_where;
};
// The view: the steps on one side, the chosen step's lines on the other with their numbers, a line
// added or removed told by a sign and a colour. It follows the newest until a step is chosen.
[[nodiscard]] Element changes_view(ChangesViewOptions options);

}  // namespace omui
