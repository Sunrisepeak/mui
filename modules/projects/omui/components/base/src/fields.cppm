// omui.ui.base:fields — a typed value edited the way its type is (the design 2026-12-20 §7, its plan's O1).
//
// The widget for each property type a design service declares (`meng.agent.design@1`): a number or an integer (a
// number input, with its unit and bounds), a boolean (a toggle), a text (a text box), a vector or a rotation (a number
// input a component), a colour (a colour picker), a duration (seconds), an ease, a choice (a select of its words), a
// reference (a combobox of the addresses offered), an object (its members, a row each, by their values), a list or
// other JSON (its text). The value goes in and comes out as JSON
// — as `props` gives it and a property's `write` request takes it — so any domain's properties share one set of
// widgets, and an edit is the request an agent would send. A change is reported once it is committed (Enter, a
// choice made, the input left), not at every keystroke.
//
//     omui::field({.id = "radius", .type = "number", .value = "12", .unit = "px", .minimum = 0,
//                  .on_changed = [](std::string json) { … }})
export module omui.ui.base:fields;

import std;
import omui.core;
import omui.view;

export namespace omui {

struct FieldOptions {
    std::string id;
    // number integer boolean text vector color duration ease choice reference rotation list json
    std::string type = "json";
    std::string value = "null";                  // JSON
    std::string fallback;                        // what applies while the value is null, as JSON: shown, quietly, until there is one
    std::vector<std::string> values;             // a choice's words, an ease's curves, a reference's addresses
    std::string unit;
    std::optional<double> minimum, maximum;
    std::string label;                           // the accessible name
    bool disabled = false;
    std::function<void(std::string)> on_changed;  // the value committed, as JSON
    // Told as the value moves before it is committed (a number dragged): a gesture under way, what an editor holds
    // the property for while it lasts.
    std::function<void(std::string)> on_editing;
};

[[nodiscard]] Element field(FieldOptions options, std::source_location where = std::source_location::current());

// The component names of a vector of `size` (x y z w; more: 0 1 2 …), as `field` labels them.
[[nodiscard]] std::string component_name(std::size_t index, std::size_t size);

}  // namespace omui
