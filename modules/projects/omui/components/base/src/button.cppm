// omui.ui.base:button — performs an action when activated (contract
// `button`): four variants, hover and press feedback (a fast colour change,
// a snappy spring), keyboard focus ring, the verb it invokes classifying its
// effect (S-1).
export module omui.ui.base:button;

import std;
import omui.core;
import omui.view;
import :parts;
import :button_contract;

export namespace omui {

class Button : public ButtonContract<Button> {
public:
    static constexpr bool draws_disabled = true;  // its own disabled state (the theme's muted colours)
    void mounted();
    void prop_changed(ButtonProp p);
    void restyle();

    void style(const Theme& theme, mlibs::layout::Style& s) const;
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw,
                 mlibs::layout::Available ah);
    float baseline(MeasureContext& m, Size content);
    void paint(PaintContext& ctx) const;
    void paint_over(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    // Its surface for an effect: the rounded box it paints (a neon tube follows its corners).
    std::size_t effect_shapes(Size size, Rect content, std::span<mrender::EffectShape> out) const;

    ActResult activate(ActContext& ctx);

    struct Colors {
        Color base, hover, pressed, text;
        std::optional<Color> border;
    };
    [[nodiscard]] static Colors colors(const Theme& theme, ButtonVariant variant);

private:
    // Its words: before the label's the icon's, where that is no drawing (a character).
    [[nodiscard]] std::string caption() const;
    // Its icon's side beside words, or alone; and the room both take.
    [[nodiscard]] float icon_side(const Theme& theme) const;
    void name_icon();

    mutable parts::Label  label_;
    parts::Icon           icon_;
    mutable double hover_ = 0, press_ = 0;
    mutable float         corner_ = 8;  // the corners as last painted (the theme's button radius, else its medium)
};

}  // namespace omui
