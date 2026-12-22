// `part@1` (`:document`): a part written, read and written again is the same bytes; its numbers and a region's text are
// kept; and every problem of a file is told with its place, at its JSON pointer.
import std;
import mstudio.part;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace part = mstudio::part;
namespace shape = mlibs::shape;
namespace geom = mlibs::geom;
using shape::Id, shape::Relation;

namespace {

shape::Steps plate() {
    shape::Sketch outline;
    const Id a = outline.point({0, 0}), b = outline.point({120, 0}), c = outline.point({120, 80}), d = outline.point({0, 80});
    const Id lower = outline.line(a, b, "front"), right = outline.line(b, c, "right"), upper = outline.line(c, d, "back"), left = outline.line(d, a, "left");
    outline.constrain(Relation::horizontal, lower), outline.constrain(Relation::horizontal, upper);
    outline.constrain(Relation::vertical, right), outline.constrain(Relation::vertical, left);
    outline.dimension(Relation::distance, "width", a, b), outline.dimension(Relation::distance, 80, a, d);
    outline.constrain(Relation::fixed, a);
    const Id middle = outline.point({10.5, 10.25});
    outline.circle(middle, 4, "hole-1");
    const Id start = outline.point({60, 40}), end = outline.point({64, 40}), centre = outline.point({62, 40});
    outline.arc(centre, start, end, true, "slot"), outline.line(end, start);
    shape::Steps out{.steps = {{outline, geom::Combine::unite, "outline"}, {geom::disc({100.125, 60}, 0.1, "vent"), geom::Combine::subtract}}, .thickness = "thick"};
    out.set("width", 120), out.set("thick", 6);
    return out;
}
std::string problems_of(std::string_view text) {
    const auto read = part::read_part(text, "a.part.xdef.json");
    if (read) return "read";
    std::string out;
    for (const auto& problem : read.error()) out += problem.text() + "\n";
    return out;
}

}  // namespace

static UTest cases{"mstudio.part document", [] {

    "written, read, written: the same bytes, the numbers and the names kept"_test = [] {
        const shape::Steps steps = plate();
        const std::string text = part::write_part(steps);
        const auto read = part::read_part(text, "plate.part.xdef.json");
        expect(read.has_value()) << (read ? "" : problems_of(text));
        if (!read) return;
        expect(part::write_part(*read) == text) << part::write_part(*read);
        const auto& sketch = std::get<shape::Sketch>(read->steps[0].drawn);
        expect(sketch == std::get<shape::Sketch>(steps.steps[0].drawn)) << "elements and constraints keep their numbers";
        expect(read->steps[1].how == geom::Combine::subtract && std::get<geom::Region>(read->steps[1].drawn) == std::get<geom::Region>(steps.steps[1].drawn));
        expect(read->thickness == steps.thickness && read->parameters == steps.parameters && read->steps[0].name == "outline");
        expect(text.starts_with("{\n  \"$format\": \"part@1\",") && text.ends_with("}\n"));
        expect(text.contains("{\"id\": 1, \"kind\": \"point\", \"at\": [0, 0]}")) << text;
        expect(text.contains("\"at\": [10.5, 10.25]") && text.contains("\"radius\": 4") && text.contains("\"clockwise\": true"));
        const std::string empty = part::write_part({});
        expect(part::write_part(*part::read_part(empty, "e.part.xdef.json")) == empty);
    };

    "every problem at its pointer, all of them at once"_test = [] {
        const std::string text = R"({
  "$format": "part@2",
  "thickness": "deep",
  "colour": "red",
  "steps": [
    {"how": "add", "sketch": {"elements": [{"id": 1, "kind": "point", "at": [0]}, {"id": 1, "kind": "point", "at": [1, 1]}, {"id": 2, "kind": "line", "of": [1, 7]}, {"id": 3, "kind": "spline"}],
                              "constraints": [{"id": 4, "relation": "level", "of": [2]}, {"id": 5, "relation": "horizontal", "of": [2], "value": 3}, {"id": 6, "relation": "distance", "of": [1, 9], "value": "gap"}]}},
    {"region": {"path": "M0 0 L10 0", "parts": ["edge"]}},
    {}
  ]
})";
        const std::string said = problems_of(text);
        for (const std::string_view wanted : {"/$format: ", "/colour: `colour` is no member of a part", "/steps/0/how: `add` is no way of combining", "/steps/0/sketch/elements/0/at: a place is [x, y]",
                                              "/steps/0/sketch/elements/1/id: 1 is the number of another", "/steps/0/sketch/elements/2/of/1: 7 is not a point", "/steps/0/sketch/elements/3/kind: `spline`",
                                              "/steps/0/sketch/constraints/0/relation: `level` is no relation", "/steps/0/sketch/constraints/1/value: a horizontal takes no value",
                                              "/steps/0/sketch/constraints/2/of/1: there is no element 9", "/steps/0/sketch/constraints/2/value: there is no parameter `gap`", "/steps/1/region/path: at byte",
                                              "/steps/2: a step draws a `sketch` or a `region`", "/thickness: there is no parameter `deep`"})
            expect(said.contains(wanted)) << wanted << "\n" << said;
        expect(said.contains("a.part.xdef.json:2:") && problems_of("{").contains("a.part.xdef.json:1:"));
    };
}};
