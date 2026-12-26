// mlibs.statechart.json (feature `json`) — a chart's structure as JSON, read and written. A domain that declares a
// kind of data holding a chart (hanim's `machine@1`) reads and writes that section with it; the kernel owns no kind.
//
//     {
//       "inputs": [{ "name": "hovered", "type": "boolean" }, { "name": "speed", "type": "number", "initial": 0 },
//                  { "name": "press", "type": "trigger" }],
//       "events": ["reset"],
//       "states": [{ "name": "idle" },
//                  { "name": "on", "initial": "high", "states": [{ "name": "low" }, { "name": "high" }] },
//                  { "name": "both", "parallel": true, "states": [ … regions … ] }],
//       "initial": "idle",
//       "transitions": [{ "from": "idle", "to": "on", "when": { "input": "hovered", "is": true } },
//                       { "from": "on", "to": "idle", "when": { "all": [{ "input": "speed", "<": 1 },
//                                                                         { "not": { "input": "hovered", "is": true } }] },
//                         "after": 0.25 },
//                       { "from": "*", "to": "idle", "on": "reset" }]
//     }
//
// A condition is one comparison (`==`, `!=`, `<`, `<=`, `>`, `>=` with a number, or with a name for a choice; `is`
// with a boolean; `fired`: true for a trigger), `all`, `any`, `not` of conditions, `true` (always) and `false`
// (never), or text (D-398): mlibs.expr's — `"speed >= 2 && !hovered"`, `"kind == 'walk'"`, `"speed > limit * 2"` —
// lowered to comparisons when it is only those (the same run as the structured form), else compiled to a predicate
// over the inputs; written back as the same text. A choice input lists its names (`"choices"`); a transition without
// `to` is internal. `from: "*"` is the chart (from every other state); `after` is seconds. Every problem is a
// `statechart.format` error at its JSON pointer, line and column.
export module mlibs.statechart.json;

import std;
import mlibs.json;
export import mlibs.statechart;

export namespace mlibs::statechart {

// The keys a domain adds beside the chart's own, which it reads itself (hanim's `play` on a state, `fade` on a
// transition, its own sections beside the chart's); any other key is refused.
struct Also {
    std::span<const std::string_view> chart, state, transition;
};
// The chart a section describes (`section` is a node of `document`).
[[nodiscard]] std::expected<Chart, Error> read(const mlibs::json::Document& document, const mlibs::json::Node& section, const Also& also = {});
// The same from a text that is the section itself.
[[nodiscard]] std::expected<Chart, Error> read(std::string_view text, std::string file = "chart.json");
// A chart as its section's JSON: what `read` reads back as the same chart (the same text written again).
[[nodiscard]] std::string write(const Chart& chart);

}  // namespace mlibs::statechart
