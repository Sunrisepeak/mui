// mstudio.part's files read: each part, its sketches solved, its outline or what keeps it from one. Internal.
module mstudio.part:state;

import std;
import meng.agent.documents;
import mlibs.geom;
import mlibs.shape;
import :document;

namespace mstudio::part {

namespace shape = mlibs::shape;

struct Loaded {
    std::string                  name, file;  // `file` its file's name
    std::string                  text;
    std::optional<shape::Steps>  steps;       // none: the file does not read
    std::string                  wrong;       // why not, each problem a line
    std::vector<std::optional<shape::Solved>> sketches;  // one for each step: a sketch's solved (none: a region, or unsolved)
    std::optional<shape::Evaluated> made;     // the outline and the thickness
    std::string                  incomplete;  // why there is none yet
};

inline constexpr std::array<std::string_view, 4> kind_names{"point", "line", "arc", "circle"};
[[nodiscard]] constexpr std::string_view kind_name(shape::Kind kind) { return kind_names[static_cast<std::size_t>(kind)]; }

// The face an element draws, by its name or its kind and number, after its step's name.
[[nodiscard]] std::string face_name(const shape::Step& step, const shape::Element& element) {
    std::string name = element.name.empty() ? std::format("{}-{}", kind_name(element.kind), element.id) : element.name;
    return step.name.empty() ? name : step.name + "." + name;
}
// The part's faces: its top and bottom, then its walls (none: it has no outline).
[[nodiscard]] std::vector<std::string> faces_of(const Loaded& part) {
    std::vector<std::string> out;
    if (!part.made || part.made->region.contours.empty()) return out;
    out = {"top", "bottom"};
    out.insert(out.end(), part.made->region.parts.begin(), part.made->region.parts.end());
    return out;
}
// How long a wall is, all its edges together.
[[nodiscard]] double length_of(const Loaded& part, std::string_view face) {
    double out = 0;
    for (const mlibs::geom::Contour& contour : part.made->region.contours)
        for (std::size_t edge = 0; edge < contour.edges.size(); ++edge)
            if (part.made->region.parts[contour.edges[edge].part] == face) out += mlibs::geom::length(contour, edge);
    return out;
}
// Whether a constraint has a value.
[[nodiscard]] constexpr bool valued(shape::Relation relation) {
    return relation == shape::Relation::distance || relation == shape::Relation::radius || relation == shape::Relation::angle;
}

// The sketch of a step with the part's parameters.
[[nodiscard]] shape::Sketch dimensioned(const shape::Steps& steps, const shape::Sketch& sketch) {
    shape::Sketch out = sketch;
    for (const shape::Parameter& parameter : steps.parameters) out.set(parameter.name, parameter.value);
    return out;
}

[[nodiscard]] Loaded loaded(std::string name, std::string file, std::string text) {
    Loaded out{.name = std::move(name), .file = std::move(file), .text = std::move(text), .steps = {}, .wrong = {}, .sketches = {}, .made = {}, .incomplete = {}};
    auto read = read_part(out.text, out.file);
    if (!read) {
        for (const auto& problem : read.error()) out.wrong += problem.text() + "\n";
        return out;
    }
    out.steps = std::move(*read);
    for (const shape::Step& step : out.steps->steps) {
        std::optional<shape::Solved> solved;
        if (const auto* sketch = std::get_if<shape::Sketch>(&step.drawn))
            if (auto answer = shape::solve(dimensioned(*out.steps, *sketch))) solved = std::move(*answer);
        out.sketches.push_back(std::move(solved));
    }
    if (auto made = shape::evaluate(*out.steps)) out.made = std::move(*made);
    else out.incomplete = made.error().reason;
    return out;
}

struct Files {
    meng::agent::documents::Folder folder;
    std::map<std::string, Loaded>  parts;  // by name
};

}  // namespace mstudio::part
