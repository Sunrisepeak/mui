// mstudio.designer:steps — each step of the design since its files were last written (LD4, D-469):
// who, in what words, which file and lines, seen where. The one account of them: design.changes
// answers it, and the mark, the card and the window of changes show it (omui.ui.base's model).
module mstudio.designer:steps;

import std;
import omui.core;
import omui.view;
import omui.ui.base;

namespace mstudio::designer {

class Steps {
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
    [[nodiscard]] const omui::DesignStep* find(std::uint64_t id) const;
    [[nodiscard]] const std::vector<omui::DesignStep>& all() const noexcept {
        return steps_;
    }
private:
    struct Texts {
        std::string before, after;
    };
    std::vector<omui::DesignStep> steps_;
    std::vector<Texts> texts_;  // beside them
    std::uint64_t next_ = 1;
    std::size_t unnamed_ = 0;  // the last steps, which have no commit yet
};

}  // namespace mstudio::designer
