// mstudio.part's files read: each part, its sketches solved, its outline or what keeps it from one. Internal.
module mstudio.part:state;

import std;
import mlibs.shape;
import :document;

namespace mstudio::part {

namespace shape = mlibs::shape;

struct Loaded {
    std::string                  name, file;  // `file` from the project, '/' between
    std::string                  text;
    std::optional<shape::Steps>  steps;       // none: the file does not read
    std::string                  wrong;       // why not, each problem a line
    std::vector<std::optional<shape::Solved>> sketches;  // one for each step: a sketch's solved (none: a region, or unsolved)
    std::optional<shape::Evaluated> made;     // the outline and the thickness
    std::string                  incomplete;  // why there is none yet
};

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
    std::filesystem::path         project;  // empty: the files are those given (`version`)
    std::map<std::string, Loaded> parts;    // by name
};

}  // namespace mstudio::part
