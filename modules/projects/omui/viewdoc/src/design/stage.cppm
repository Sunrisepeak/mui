// omui.viewdoc.design:stage — documents drawn (VD2): each state of a document mounted in a headless runtime of its
// own, several of them in rows as one picture.
export module omui.viewdoc.design:stage;

import std;
import meng.agent;
import meng.agent.documents;
import mlibs.json;
import mrender.vector;
import omui.core;

namespace omui::viewdoc::design {

// One state a document is shown in: what its fixture says, or the blank one.
struct Fixture {
    std::string name;
    std::vector<std::string> theme;  // empty: the preview's own
    std::string language;
    double width = 640, height = 480;
    double scale = 1;
    std::string data = "{}";  // {"signals": {…}, "models": {…}}
};

// A document as it is shown: its value with each element naming its address (`built_at`), and the states asked.
struct Scene {
    std::string stem, file;
    std::string json;     // none: it does not read
    std::string problem;  // why, when it does not
    std::vector<Fixture> states;
};

}  // namespace omui::viewdoc::design

export namespace omui::viewdoc::design {

// A document drawn as a list a renderer with its own fonts draws, good until the next call.
struct Shown {
    const mrender::DisplayList* list = nullptr;
    double width = 0, height = 0;
    Color background;
};

}  // namespace omui::viewdoc::design

namespace omui::viewdoc::design {

class Stages {
public:
    explicit Stages(std::vector<std::string> theme);
    ~Stages();

    // The size of the board at scale 1, from its states alone.
    [[nodiscard]] static std::pair<double, double> extent(const Scene& scene);
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> picture(const Scene& scene, double time, double scale);
    // The same as a display list for a renderer with its own fonts: glyphs as paths.
    [[nodiscard]] std::expected<Shown, std::string> display(const Scene& scene, double time);
    // What drew the point: the node's address, then those it is inside.
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(const Scene& scene, double x, double y, double time);
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignBox>, std::string> boxes(const Scene& scene, double time);
    // What a node's property is now, in the first state (JSON); none: the node is not shown.
    [[nodiscard]] std::optional<std::string> now(const Scene& scene, std::string_view address, std::string_view property);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The states `asked` of a document in `directory` ("" its "default", or the blank one; "*" every fixture; else names
// between commas, `light` and `dark` there without a fixture).
// `read`: each fixture file as it was read while its text is the same.
[[nodiscard]] std::expected<std::vector<Fixture>, std::string> states_of(const std::filesystem::path& directory, std::string_view stem, std::string_view asked,
                                                                         meng::agent::documents::Kept<std::vector<Fixture>>& read);
// The hash of the texts of every fixture of a document.
[[nodiscard]] std::uint64_t fixtures_hash(const std::filesystem::path& directory, std::string_view stem);
// A document's value with each element naming its address (`built_at`), as JSON.
[[nodiscard]] std::string with_addresses(const mlibs::json::Node& root, std::string_view stem);

}  // namespace omui::viewdoc::design
