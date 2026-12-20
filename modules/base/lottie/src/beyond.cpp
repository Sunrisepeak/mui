// mlibs.lottie: what an animation uses beyond the specification, where it is.
module mlibs.lottie;

import std;

namespace mlibs::lottie {

namespace {

class Walker {
public:
    std::vector<Beyond> found;

    void note(std::string_view at, std::string feature) {
        found.push_back({std::string(at), std::move(feature)});
    }

    template <class T>
    void property(const Property<T>& value) {
        if (value.expression)
            note(value.at, "expression");
    }
    template <class T>
    void property(const std::optional<Property<T>>& value) {
        if (value)
            property(*value);
    }

    void transform(const Transform& value) {
        property(value.anchor);
        if (value.position) {
            if (const auto* whole = std::get_if<PositionProperty>(&*value.position)) {
                property(*whole);
            } else {
                const auto& split = std::get<SplitPosition>(*value.position);
                property(split.x);
                property(split.y);
                property(split.z);
            }
        }
        property(value.scale);
        property(value.rotation);
        property(value.opacity);
        property(value.skew);
        property(value.skew_axis);
    }

    void stroke_style(const StrokeStyle& style) {
        property(style.width);
        property(style.animated_miter_limit);
        for (const auto& dash : style.dashes)
            property(dash.length);
    }

    void gradient_style(const GradientStyle& style) {
        property(style.gradient.stops);
        property(style.start);
        property(style.end);
        property(style.highlight_length);
        property(style.highlight_angle);
    }

    void shape(const Shape& value) {
        std::visit(
            [&](const auto& kind) {
                using Kind = std::decay_t<decltype(kind)>;
                if constexpr (std::is_same_v<Kind, Group>) {
                    for (const auto& item : kind.items)
                        shape(item);
                } else if constexpr (std::is_same_v<Kind, Path>) {
                    property(kind.shape);
                } else if constexpr (std::is_same_v<Kind, Rectangle>) {
                    property(kind.position);
                    property(kind.size);
                    property(kind.roundness);
                } else if constexpr (std::is_same_v<Kind, Ellipse>) {
                    property(kind.position);
                    property(kind.size);
                } else if constexpr (std::is_same_v<Kind, PolyStar>) {
                    property(kind.position);
                    property(kind.outer_radius);
                    property(kind.outer_roundness);
                    property(kind.rotation);
                    property(kind.points);
                    property(kind.inner_radius);
                    property(kind.inner_roundness);
                } else if constexpr (std::is_same_v<Kind, Fill>) {
                    property(kind.opacity);
                    property(kind.color);
                } else if constexpr (std::is_same_v<Kind, Stroke>) {
                    property(kind.opacity);
                    property(kind.color);
                    stroke_style(kind.style);
                } else if constexpr (std::is_same_v<Kind, GradientFill>) {
                    property(kind.opacity);
                    gradient_style(kind.gradient);
                } else if constexpr (std::is_same_v<Kind, GradientStroke>) {
                    property(kind.opacity);
                    gradient_style(kind.gradient);
                    stroke_style(kind.style);
                } else if constexpr (std::is_same_v<Kind, ShapeTransform>) {
                    transform(kind.transform);
                } else if constexpr (std::is_same_v<Kind, TrimPath>) {
                    property(kind.start);
                    property(kind.end);
                    property(kind.offset);
                } else if constexpr (std::is_same_v<Kind, Repeater>) {
                    note(value.at, "repeater");
                    property(kind.copies);
                    property(kind.offset);
                    transform(kind.transform);
                    property(kind.start_opacity);
                    property(kind.end_opacity);
                } else if constexpr (std::is_same_v<Kind, MergePaths>) {
                    note(value.at, "merge paths");
                } else if constexpr (std::is_same_v<Kind, OffsetPath>) {
                    note(value.at, "offset path");
                    property(kind.amount);
                    property(kind.miter_limit);
                } else if constexpr (std::is_same_v<Kind, PuckerBloat>) {
                    note(value.at, "pucker and bloat");
                    property(kind.amount);
                } else if constexpr (std::is_same_v<Kind, RoundedCorners>) {
                    note(value.at, "rounded corners");
                    property(kind.radius);
                } else if constexpr (std::is_same_v<Kind, ZigZag>) {
                    note(value.at, "zig-zag");
                    property(kind.frequency);
                    property(kind.amplitude);
                    property(kind.point_type);
                } else if constexpr (std::is_same_v<Kind, Twist>) {
                    note(value.at, "twist");
                    property(kind.angle);
                    property(kind.center);
                } else if constexpr (std::is_same_v<Kind, UnknownShape>) {
                    note(value.at, std::format("a shape of type \"{}\"", value.type));
                }
            },
            value.kind);
    }

    // A matte's source marked `td`, as players mark it, beside the specification's `tp` naming it,
    // is the specification's practice (its own example does so); `td` alone is the older
    // convention.
    void layers(const std::vector<Layer>& list) {
        std::vector<int> sources;
        for (const auto& item : list)
            if (item.matte_parent)
                sources.push_back(*item.matte_parent);
        for (const auto& item : list)
            layer(item, item.index && std::ranges::contains(sources, *item.index));
    }

    void layer(const Layer& value, bool named_as_matte) {
        if (std::holds_alternative<TextLayer>(value.kind))
            note(value.at, "text layer");
        if (std::holds_alternative<UnknownLayer>(value.kind))
            note(value.at, std::format("a layer of type {}", value.type));
        if (value.blend_mode && *value.blend_mode != 0)
            note(value.at, "blend mode");
        if (value.three_d.value_or(false))
            note(value.at, "3D layer");
        if (value.matte_target.value_or(false) && !named_as_matte)
            note(value.at, "matte target (td)");
        if (value.transform)
            transform(*value.transform);
        for (const auto& mask : value.masks) {
            if (mask.mode && *mask.mode != MaskMode::none && *mask.mode != MaskMode::add &&
                *mask.mode != MaskMode::subtract && *mask.mode != MaskMode::intersect)
                note(mask.at, "mask mode beyond add, subtract and intersect");
            property(mask.opacity);
            property(mask.shape);
        }
        for (const auto& effect : value.effects) {
            note(effect.at, "effect");
            for (const auto& item : effect.values) {
                property(item.scalar);
                property(item.point);
                property(item.color);
            }
        }
        if (const auto* shapes = std::get_if<ShapeLayer>(&value.kind))
            for (const auto& item : shapes->shapes)
                shape(item);
        if (const auto* precomposition = std::get_if<PrecompositionLayer>(&value.kind))
            property(precomposition->time_remap);
    }
};

}  // namespace

std::vector<Beyond> beyond_specification(const Animation& animation) {
    Walker walker;
    if (animation.three_d.value_or(false))
        walker.note("/ddd", "3D");
    if (!animation.fonts.empty() || !animation.fonts_extra.empty())
        walker.note("/fonts", "fonts");
    if (animation.extra.find("chars"))
        walker.note("/chars", "glyphs (chars)");
    for (const auto& asset : animation.assets) {
        if (std::holds_alternative<UnknownAsset>(asset.kind))
            walker.note(asset.at, "an asset of a kind the specification does not name");
        if (const auto* precomposition = std::get_if<Precomposition>(&asset.kind))
            walker.layers(precomposition->layers);
    }
    walker.layers(animation.layers);
    return std::move(walker.found);
}

}  // namespace mlibs::lottie
