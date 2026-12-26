// omui.ui.base:number_input — a number one types or steps (contract
// `number_input`): the digits typed while it has focus (Enter or leaving
// keeps them, within min and max, on the step; Escape drops them), the −
// and + buttons and the arrow keys step it, and a drag across it scrubs it:
// the value follows the hand, a step every 4 px, told as it changes
// (`changed`) and kept once, when the hand lets go (`committed`). Without the
// buttons it is as narrow as it is made: its name before the number, its unit
// where there is room. Every
// change is an action of the history (S-12), taken back to the value it
// replaced exactly; a scrub is one.
export module omui.ui.base:number_input;

import std;
import omui.core;
import omui.view;
import :parts;
import :number_input_contract;

export namespace omui {

class NumberInput : public NumberInputContract<NumberInput> {
public:
    static constexpr bool draws_disabled = true;  // its own disabled state (the theme's muted colours)
    void mounted();
    void prop_changed(NumberInputProp p);
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    float baseline(MeasureContext& m, Size content);
    void paint(PaintContext& ctx) const;
    void paint_over(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    std::size_t effect_shapes(Size size, Rect content, std::span<mrender::EffectShape> out) const;

    ActResult increment(ActContext& ctx);
    ActResult decrement(ActContext& ctx);
    ActResult set_value(ActContext& ctx, const Value& value);

    // The value as shown: its digits after the point, and its unit.
    [[nodiscard]] std::string shown(bool unit = true) const;
    // A value within min and max, on the step (counted from min when it is finite, else from 0).
    [[nodiscard]] double kept(double v) const noexcept;

private:
    ActResult change(double v, bool exact = false);
    void commit_draft();
    [[nodiscard]] Rect minus_box(Size size) const;
    [[nodiscard]] Rect plus_box(Size size) const;

    void write();  // what is drawn, from the value or what is being typed
    // What its name before the number takes, the gap after it too.
    [[nodiscard]] float before(Services& services) const;

    mutable parts::Label text_, plain_, before_;  // the number with its unit, without it, and its name
    std::optional<std::string> draft_;  // what is being typed
    int  hover_ = 0;                    // -1 the minus, 1 the plus
    bool focused_ = false;
    // A press on the field itself: where it began and the value then; a scrub once it moved 3 px.
    float  press_x_ = 0;
    double pressed_from_ = 0;
    bool   pressing_ = false, scrubbing_ = false;
};

}  // namespace omui
