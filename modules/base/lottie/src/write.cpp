// mlibs.lottie's writer: the model back to JSON. The model's members come in the specification's
// order; then each object's kept members, as they were read. Numbers are written in their shortest
// form that reads back as the same double.
module mlibs.lottie;

import std;
import mlibs.json;
import mlibs.quote;

namespace mlibs::lottie {

namespace {

class Writer {
public:
    explicit Writer(bool pretty) : pretty_(pretty) {}

    std::string out;

    void open_object() {
        open('{');
    }
    void close_object() {
        close('}');
    }
    void open_array() {
        open('[');
    }
    void close_array() {
        close(']');
    }

    void key(std::string_view name) {
        separate();
        out += mlibs::quote::json(name);
        out += pretty_ ? ": " : ":";
        pending_value_ = true;
    }

    // Before an array's element.
    void item() {
        separate();
        pending_value_ = true;
    }

    void number(double value) {
        begin_value();
        if (!std::isfinite(value))
            out += "0";  // JSON has no other spelling for them
        else
            out += std::format("{}", value);
    }
    void integer(std::int64_t value) {
        begin_value();
        out += std::format("{}", value);
    }
    void boolean(bool value) {
        begin_value();
        out += value ? "true" : "false";
    }
    void text(std::string_view value) {
        begin_value();
        out += mlibs::quote::json(value);
    }
    void raw(std::string_view json_text) {
        begin_value();
        out += json_text;
    }

    void extra(const Extra& kept) {
        for (const auto& [name, json_text] : kept.members) {
            key(name);
            raw(json_text);
        }
    }

    void numbers(std::span<const double> values) {
        open_array();
        for (const double value : values) {
            item();
            number(value);
        }
        close_array();
    }
private:
    void begin_value() {
        if (!pending_value_ && !first_.empty())
            separate();
        pending_value_ = false;
    }
    void open(char bracket) {
        begin_value();
        out += bracket;
        first_.push_back(true);
    }
    void close(char bracket) {
        const bool empty = first_.back();
        first_.pop_back();
        if (!empty)
            newline();
        out += bracket;
    }
    void separate() {
        if (!first_.back())
            out += ',';
        first_.back() = false;
        newline();
    }
    void newline() {
        if (!pretty_)
            return;
        out += '\n';
        out.append(2 * first_.size(), ' ');
    }

    bool pretty_;
    bool pending_value_ = false;
    std::vector<bool> first_;
};

// ---- values

void write_value(Writer& writer, double value, bool keyframe) {
    if (keyframe) {
        writer.open_array();
        writer.item();
        writer.number(value);
        writer.close_array();
    } else {
        writer.number(value);
    }
}
void write_value(Writer& writer, const Vector& value, bool) {
    writer.numbers(value);
}
void write_value(Writer& writer, const Color& value, bool) {
    writer.open_array();
    for (const double component : {value.red, value.green, value.blue}) {
        writer.item();
        writer.number(component);
    }
    if (value.alpha) {
        writer.item();
        writer.number(*value.alpha);
    }
    writer.close_array();
}

void write_points(Writer& writer, std::string_view name, const std::vector<Point>& points) {
    writer.key(name);
    writer.open_array();
    for (const auto& point : points) {
        writer.item();
        writer.numbers(point);
    }
    writer.close_array();
}

void write_bezier(Writer& writer, const Bezier& bezier) {
    writer.open_object();
    writer.key("c");
    writer.boolean(bezier.closed);
    write_points(writer, "v", bezier.vertices);
    write_points(writer, "i", bezier.in_tangents);
    write_points(writer, "o", bezier.out_tangents);
    writer.extra(bezier.extra);
    writer.close_object();
}
void write_value(Writer& writer, const Bezier& value, bool keyframe) {
    if (keyframe) {
        writer.open_array();
        writer.item();
        write_bezier(writer, value);
        writer.close_array();
    } else {
        write_bezier(writer, value);
    }
}

template <class E>
void write_constant(Writer& writer, std::string_view name, const std::optional<E>& value) {
    if (!value)
        return;
    writer.key(name);
    if constexpr (std::is_same_v<std::underlying_type_t<E>, char>)
        writer.text(std::string(1, static_cast<char>(*value)));
    else
        writer.integer(static_cast<int>(*value));
}

void write_optional_integer(Writer& writer, std::string_view name,
                            const std::optional<int>& value) {
    if (!value)
        return;
    writer.key(name);
    writer.integer(*value);
}
void write_optional_flag(Writer& writer, std::string_view name, const std::optional<bool>& value) {
    if (!value)
        return;
    writer.key(name);
    writer.integer(*value ? 1 : 0);
}

// ---- properties

void write_easing(Writer& writer, std::string_view name, const std::optional<Easing>& easing) {
    if (!easing)
        return;
    writer.key(name);
    writer.open_object();
    writer.key("x");
    writer.numbers(easing->x);
    writer.key("y");
    writer.numbers(easing->y);
    writer.extra(easing->extra);
    writer.close_object();
}

template <class T>
void write_property(Writer& writer, const Property<T>& property) {
    writer.open_object();
    if (property.slot) {
        writer.key("sid");
        writer.text(*property.slot);
    }
    if (property.value || !property.keyframes.empty() || property.animated) {
        writer.key("a");
        writer.integer(property.animated ? 1 : 0);
        writer.key("k");
        if (property.animated) {
            writer.open_array();
            for (const auto& frame : property.keyframes) {
                writer.item();
                writer.open_object();
                writer.key("t");
                writer.number(frame.time);
                if (frame.value) {
                    writer.key("s");
                    write_value(writer, *frame.value, true);
                }
                if (frame.hold) {
                    writer.key("h");
                    writer.integer(1);
                }
                write_easing(writer, "i", frame.in);
                write_easing(writer, "o", frame.out);
                if (frame.tangent_in) {
                    writer.key("ti");
                    writer.numbers(*frame.tangent_in);
                }
                if (frame.tangent_out) {
                    writer.key("to");
                    writer.numbers(*frame.tangent_out);
                }
                writer.extra(frame.extra);
                writer.close_object();
            }
            writer.close_array();
        } else if (property.value) {
            write_value(writer, *property.value, false);
        } else {
            writer.numbers({});
        }
    }
    if (property.expression) {
        writer.key("x");
        writer.text(*property.expression);
    }
    writer.extra(property.extra);
    writer.close_object();
}

template <class T>
void write_property(Writer& writer, std::string_view name, const Property<T>& property) {
    writer.key(name);
    write_property(writer, property);
}
template <class T>
void write_property(Writer& writer, std::string_view name,
                    const std::optional<Property<T>>& property) {
    if (property)
        write_property(writer, name, *property);
}

void write_gradient_property(Writer& writer, const GradientProperty& gradient) {
    writer.key("g");
    writer.open_object();
    writer.key("p");
    writer.integer(gradient.count);
    write_property(writer, "k", gradient.stops);
    writer.extra(gradient.extra);
    writer.close_object();
}

// ---- helpers

// A transform's members, into the object already open (a layer's `ks`, or a shape's `tr`).
void write_transform_members(Writer& writer, const Transform& transform) {
    write_property(writer, "a", transform.anchor);
    if (transform.position) {
        if (const auto* whole = std::get_if<PositionProperty>(&*transform.position)) {
            write_property(writer, "p", *whole);
        } else {
            const auto& split = std::get<SplitPosition>(*transform.position);
            writer.key("p");
            writer.open_object();
            writer.key("s");
            writer.boolean(true);
            write_property(writer, "x", split.x);
            write_property(writer, "y", split.y);
            write_property(writer, "z", split.z);
            writer.extra(split.extra);
            writer.close_object();
        }
    }
    write_property(writer, "s", transform.scale);
    write_property(writer, "r", transform.rotation);
    write_property(writer, "o", transform.opacity);
    write_property(writer, "sk", transform.skew);
    write_property(writer, "sa", transform.skew_axis);
    writer.extra(transform.extra);
}

void write_mask(Writer& writer, const Mask& mask) {
    writer.open_object();
    if (!mask.name.empty()) {
        writer.key("nm");
        writer.text(mask.name);
    }
    write_constant(writer, "mode", mask.mode);
    write_property(writer, "o", mask.opacity);
    write_property(writer, "pt", mask.shape);
    writer.extra(mask.extra);
    writer.close_object();
}

// ---- shapes

void write_stroke_style(Writer& writer, const StrokeStyle& style) {
    write_property(writer, "w", style.width);
    write_constant(writer, "lc", style.cap);
    write_constant(writer, "lj", style.join);
    if (style.miter_limit) {
        writer.key("ml");
        writer.number(*style.miter_limit);
    }
    write_property(writer, "ml2", style.animated_miter_limit);
    if (!style.dashes.empty()) {
        writer.key("d");
        writer.open_array();
        for (const auto& dash : style.dashes) {
            writer.item();
            writer.open_object();
            if (!dash.name.empty()) {
                writer.key("nm");
                writer.text(dash.name);
            }
            write_constant(writer, "n", dash.type);
            write_property(writer, "v", dash.length);
            writer.extra(dash.extra);
            writer.close_object();
        }
        writer.close_array();
    }
}

void write_gradient_style(Writer& writer, const GradientStyle& style) {
    write_gradient_property(writer, style.gradient);
    write_property(writer, "s", style.start);
    write_property(writer, "e", style.end);
    writer.key("t");
    writer.integer(static_cast<int>(style.type));
    write_property(writer, "h", style.highlight_length);
    write_property(writer, "a", style.highlight_angle);
}

void write_shapes(Writer& writer, std::string_view name, const std::vector<Shape>& shapes);

void write_shape(Writer& writer, const Shape& shape) {
    writer.open_object();
    writer.key("ty");
    writer.text(shape.type);
    if (!shape.name.empty()) {
        writer.key("nm");
        writer.text(shape.name);
    }
    if (shape.hidden) {
        writer.key("hd");
        writer.boolean(true);
    }
    write_constant(writer, "d", shape.direction);
    std::visit(
        [&](const auto& kind) {
            using Kind = std::decay_t<decltype(kind)>;
            if constexpr (std::is_same_v<Kind, Group>) {
                if (kind.property_count) {
                    writer.key("np");
                    writer.number(*kind.property_count);
                }
                write_shapes(writer, "it", kind.items);
            } else if constexpr (std::is_same_v<Kind, Path>) {
                write_property(writer, "ks", kind.shape);
            } else if constexpr (std::is_same_v<Kind, Rectangle>) {
                write_property(writer, "p", kind.position);
                write_property(writer, "s", kind.size);
                write_property(writer, "r", kind.roundness);
            } else if constexpr (std::is_same_v<Kind, Ellipse>) {
                write_property(writer, "p", kind.position);
                write_property(writer, "s", kind.size);
            } else if constexpr (std::is_same_v<Kind, PolyStar>) {
                write_property(writer, "p", kind.position);
                write_property(writer, "or", kind.outer_radius);
                write_property(writer, "os", kind.outer_roundness);
                write_property(writer, "r", kind.rotation);
                write_property(writer, "pt", kind.points);
                write_constant(writer, "sy", kind.star_type);
                write_property(writer, "ir", kind.inner_radius);
                write_property(writer, "is", kind.inner_roundness);
            } else if constexpr (std::is_same_v<Kind, Fill>) {
                write_property(writer, "o", kind.opacity);
                write_property(writer, "c", kind.color);
                write_constant(writer, "r", kind.rule);
            } else if constexpr (std::is_same_v<Kind, Stroke>) {
                write_property(writer, "o", kind.opacity);
                write_property(writer, "c", kind.color);
                write_stroke_style(writer, kind.style);
            } else if constexpr (std::is_same_v<Kind, GradientFill>) {
                write_property(writer, "o", kind.opacity);
                write_gradient_style(writer, kind.gradient);
                write_constant(writer, "r", kind.rule);
            } else if constexpr (std::is_same_v<Kind, GradientStroke>) {
                write_property(writer, "o", kind.opacity);
                write_gradient_style(writer, kind.gradient);
                write_stroke_style(writer, kind.style);
            } else if constexpr (std::is_same_v<Kind, ShapeTransform>) {
                write_transform_members(writer, kind.transform);
            } else if constexpr (std::is_same_v<Kind, TrimPath>) {
                write_property(writer, "s", kind.start);
                write_property(writer, "e", kind.end);
                write_property(writer, "o", kind.offset);
                write_constant(writer, "m", kind.multiple);
            } else if constexpr (std::is_same_v<Kind, Repeater>) {
                write_property(writer, "c", kind.copies);
                write_property(writer, "o", kind.offset);
                write_optional_integer(writer, "m", kind.composite);
                writer.key("tr");
                writer.open_object();
                write_transform_members(writer, kind.transform);
                write_property(writer, "so", kind.start_opacity);
                write_property(writer, "eo", kind.end_opacity);
                writer.close_object();
            } else if constexpr (std::is_same_v<Kind, MergePaths>) {
                write_optional_integer(writer, "mm", kind.mode);
            } else if constexpr (std::is_same_v<Kind, OffsetPath>) {
                write_property(writer, "a", kind.amount);
                write_constant(writer, "lj", kind.join);
                write_property(writer, "ml", kind.miter_limit);
            } else if constexpr (std::is_same_v<Kind, PuckerBloat>) {
                write_property(writer, "a", kind.amount);
            } else if constexpr (std::is_same_v<Kind, RoundedCorners>) {
                write_property(writer, "r", kind.radius);
            } else if constexpr (std::is_same_v<Kind, ZigZag>) {
                write_property(writer, "r", kind.frequency);
                write_property(writer, "s", kind.amplitude);
                write_property(writer, "pt", kind.point_type);
            } else if constexpr (std::is_same_v<Kind, Twist>) {
                write_property(writer, "a", kind.angle);
                write_property(writer, "c", kind.center);
            }
        },
        shape.kind);
    writer.extra(shape.extra);
    writer.close_object();
}

void write_shapes(Writer& writer, std::string_view name, const std::vector<Shape>& shapes) {
    writer.key(name);
    writer.open_array();
    for (const auto& shape : shapes) {
        writer.item();
        write_shape(writer, shape);
    }
    writer.close_array();
}

// ---- beyond the specification: effects and text

void write_effect(Writer& writer, const Effect& effect) {
    writer.open_object();
    writer.key("ty");
    writer.integer(effect.type);
    if (!effect.name.empty()) {
        writer.key("nm");
        writer.text(effect.name);
    }
    write_optional_flag(writer, "en", effect.enabled);
    if (!effect.values.empty()) {
        writer.key("ef");
        writer.open_array();
        for (const auto& value : effect.values) {
            writer.item();
            writer.open_object();
            writer.key("ty");
            writer.integer(value.type);
            if (!value.name.empty()) {
                writer.key("nm");
                writer.text(value.name);
            }
            write_property(writer, "v", value.scalar);
            write_property(writer, "v", value.point);
            write_property(writer, "v", value.color);
            writer.extra(value.extra);
            writer.close_object();
        }
        writer.close_array();
    }
    writer.extra(effect.extra);
    writer.close_object();
}

void write_text(Writer& writer, const TextLayer& text) {
    writer.key("t");
    writer.open_object();
    writer.key("d");
    writer.open_object();
    writer.key("k");
    writer.open_array();
    for (const auto& frame : text.documents) {
        writer.item();
        writer.open_object();
        writer.key("t");
        writer.number(frame.time);
        writer.key("s");
        writer.open_object();
        const auto& document = frame.document;
        writer.key("t");
        writer.text(document.text);
        writer.key("f");
        writer.text(document.font);
        writer.key("s");
        writer.number(document.size);
        if (document.fill) {
            writer.key("fc");
            write_value(writer, *document.fill, false);
        }
        if (document.stroke) {
            writer.key("sc");
            write_value(writer, *document.stroke, false);
        }
        const auto optional_number = [&](std::string_view name,
                                         const std::optional<double>& value) {
            if (!value)
                return;
            writer.key(name);
            writer.number(*value);
        };
        optional_number("sw", document.stroke_width);
        if (document.stroke_over_fill) {
            writer.key("of");
            writer.boolean(*document.stroke_over_fill);
        }
        write_optional_integer(writer, "j", document.justify);
        optional_number("tr", document.tracking);
        optional_number("lh", document.line_height);
        optional_number("ls", document.baseline_shift);
        if (document.box_size) {
            writer.key("sz");
            writer.numbers(*document.box_size);
        }
        if (document.box_position) {
            writer.key("ps");
            writer.numbers(*document.box_position);
        }
        write_optional_integer(writer, "ca", document.caps);
        writer.extra(document.extra);
        writer.close_object();
        writer.extra(frame.extra);
        writer.close_object();
    }
    writer.close_array();
    writer.extra(text.document_extra);
    writer.close_object();
    writer.extra(text.extra);
    writer.close_object();
}

// ---- layers

void write_layers(Writer& writer, const std::vector<Layer>& layers);

void write_layer(Writer& writer, const Layer& layer) {
    writer.open_object();
    writer.key("ty");
    writer.integer(layer.type);
    if (!layer.name.empty()) {
        writer.key("nm");
        writer.text(layer.name);
    }
    if (layer.hidden) {
        writer.key("hd");
        writer.boolean(true);
    }
    if (layer.index) {
        writer.key("ind");
        writer.integer(*layer.index);
    }
    if (layer.parent) {
        writer.key("parent");
        writer.integer(*layer.parent);
    }
    writer.key("ip");
    writer.number(layer.in_point);
    writer.key("op");
    writer.number(layer.out_point);
    if (layer.transform) {
        writer.key("ks");
        writer.open_object();
        write_transform_members(writer, *layer.transform);
        writer.close_object();
    }
    if (layer.auto_orient) {
        writer.key("ao");
        writer.integer(1);
    }
    write_constant(writer, "tt", layer.matte_mode);
    if (layer.matte_parent) {
        writer.key("tp");
        writer.integer(*layer.matte_parent);
    }
    write_optional_integer(writer, "bm", layer.blend_mode);
    write_optional_flag(writer, "ddd", layer.three_d);
    write_optional_flag(writer, "td", layer.matte_target);
    if (!layer.effects.empty()) {
        writer.key("ef");
        writer.open_array();
        for (const auto& effect : layer.effects) {
            writer.item();
            write_effect(writer, effect);
        }
        writer.close_array();
    }
    if (!layer.masks.empty()) {
        writer.key("masksProperties");
        writer.open_array();
        for (const auto& mask : layer.masks) {
            writer.item();
            write_mask(writer, mask);
        }
        writer.close_array();
    }
    std::visit(
        [&](const auto& kind) {
            using Kind = std::decay_t<decltype(kind)>;
            if constexpr (std::is_same_v<Kind, PrecompositionLayer>) {
                writer.key("refId");
                writer.text(kind.reference);
                if (kind.width) {
                    writer.key("w");
                    writer.integer(*kind.width);
                }
                if (kind.height) {
                    writer.key("h");
                    writer.integer(*kind.height);
                }
                if (kind.stretch) {
                    writer.key("sr");
                    writer.number(*kind.stretch);
                }
                if (kind.start_time) {
                    writer.key("st");
                    writer.number(*kind.start_time);
                }
                write_property(writer, "tm", kind.time_remap);
            } else if constexpr (std::is_same_v<Kind, SolidLayer>) {
                writer.key("sw");
                writer.integer(kind.width);
                writer.key("sh");
                writer.integer(kind.height);
                writer.key("sc");
                writer.text(kind.color);
            } else if constexpr (std::is_same_v<Kind, ImageLayer>) {
                writer.key("refId");
                writer.text(kind.reference);
            } else if constexpr (std::is_same_v<Kind, ShapeLayer>) {
                write_shapes(writer, "shapes", kind.shapes);
            } else if constexpr (std::is_same_v<Kind, TextLayer>) {
                write_text(writer, kind);
            }
        },
        layer.kind);
    writer.extra(layer.extra);
    writer.close_object();
}

void write_layers(Writer& writer, const std::vector<Layer>& layers) {
    writer.key("layers");
    writer.open_array();
    for (const auto& layer : layers) {
        writer.item();
        write_layer(writer, layer);
    }
    writer.close_array();
}

void write_asset(Writer& writer, const Asset& asset) {
    writer.open_object();
    writer.key("id");
    writer.text(asset.id);
    if (!asset.name.empty()) {
        writer.key("nm");
        writer.text(asset.name);
    }
    if (const auto* precomposition = std::get_if<Precomposition>(&asset.kind)) {
        write_layers(writer, precomposition->layers);
    } else if (const auto* image = std::get_if<Image>(&asset.kind)) {
        if (image->width) {
            writer.key("w");
            writer.number(*image->width);
        }
        if (image->height) {
            writer.key("h");
            writer.number(*image->height);
        }
        if (image->directory) {
            writer.key("u");
            writer.text(*image->directory);
        }
        writer.key("p");
        writer.text(image->path);
        if (image->embedded) {
            writer.key("e");
            writer.integer(*image->embedded ? 1 : 0);
        }
    }
    writer.extra(asset.extra);
    writer.close_object();
}

}  // namespace

std::string write(const Animation& animation, const WriteOptions& options) {
    Writer writer(options.pretty);
    writer.open_object();
    if (animation.version) {
        writer.key("ver");
        writer.integer(*animation.version);
    }
    if (!animation.name.empty()) {
        writer.key("nm");
        writer.text(animation.name);
    }
    writer.key("fr");
    writer.number(animation.frame_rate);
    writer.key("ip");
    writer.number(animation.in_point);
    writer.key("op");
    writer.number(animation.out_point);
    writer.key("w");
    writer.integer(animation.width);
    writer.key("h");
    writer.integer(animation.height);
    if (!animation.assets.empty()) {
        writer.key("assets");
        writer.open_array();
        for (const auto& asset : animation.assets) {
            writer.item();
            write_asset(writer, asset);
        }
        writer.close_array();
    }
    if (!animation.markers.empty()) {
        writer.key("markers");
        writer.open_array();
        for (const auto& marker : animation.markers) {
            writer.item();
            writer.open_object();
            writer.key("cm");
            writer.text(marker.comment);
            writer.key("tm");
            writer.number(marker.time);
            writer.key("dr");
            writer.number(marker.duration);
            writer.extra(marker.extra);
            writer.close_object();
        }
        writer.close_array();
    }
    if (!animation.slots.empty()) {
        writer.key("slots");
        writer.open_object();
        for (const auto& slot : animation.slots) {
            writer.key(slot.id);
            writer.open_object();
            writer.key("p");
            writer.raw(slot.property);
            writer.extra(slot.extra);
            writer.close_object();
        }
        writer.close_object();
    }
    write_layers(writer, animation.layers);
    write_optional_flag(writer, "ddd", animation.three_d);
    if (!animation.fonts.empty() || !animation.fonts_extra.empty()) {
        writer.key("fonts");
        writer.open_object();
        if (!animation.fonts.empty()) {
            writer.key("list");
            writer.open_array();
            for (const auto& font : animation.fonts) {
                writer.item();
                writer.open_object();
                writer.key("fName");
                writer.text(font.name);
                writer.key("fFamily");
                writer.text(font.family);
                writer.key("fStyle");
                writer.text(font.style);
                if (font.ascent) {
                    writer.key("ascent");
                    writer.number(*font.ascent);
                }
                if (font.path) {
                    writer.key("fPath");
                    writer.text(*font.path);
                }
                write_optional_integer(writer, "origin", font.origin);
                writer.extra(font.extra);
                writer.close_object();
            }
            writer.close_array();
        }
        writer.extra(animation.fonts_extra);
        writer.close_object();
    }
    writer.extra(animation.extra);
    writer.close_object();
    if (options.pretty)
        writer.out += '\n';
    return std::move(writer.out);
}

}  // namespace mlibs::lottie
