// mstudio.part:document — `part@1`, the file a part is kept in (`<name>.part.xdef.json`): mlibs.shape's steps, nothing
// more. An element and a constraint keep their numbers; a region is its text (`geom::text_of` and the parts' names).
//
//     {
//       "$format": "part@1",
//       "thickness": "thick",
//       "parameters": {"width": 120, "height": 80, "thick": 6},
//       "steps": [
//         {"name": "outline", "sketch": {"elements": [{"id": 1, "kind": "point", "at": [0, 0]}, …],
//                                        "constraints": [{"id": 9, "relation": "distance", "of": [1, 2], "value": "width"}]}},
//         {"how": "subtract", "region": {"path": "M24 20 A4 4 0 1 1 16 20 A4 4 0 1 1 24 20 Z", "parts": ["hole-1", "hole-1"]}}
//       ]
//     }
//
// Written in one form (members in this order, an element and a constraint a line each, whole numbers as integers), so that
// the same part is the same bytes and a change is its lines'.
export module mstudio.part:document;

import std;
import mlibs.json;
import mlibs.shape;

export namespace mstudio::part {

inline constexpr std::string_view file_suffix = ".part.xdef.json";

// What the text holds; else every problem with it, each with its place (`file` names it).
[[nodiscard]] std::expected<mlibs::shape::Steps, std::vector<mlibs::json::Problem>> read_part(std::string_view text, std::string file);
// The text of a part: read and written again, the same bytes.
[[nodiscard]] std::string write_part(const mlibs::shape::Steps& steps);

}  // namespace mstudio::part
