// mlibs.lottie's reader: JSON (through mlibs.json) into the model. A member of the specification
// with the wrong shape is a problem at its pointer; a member the model has no field for is kept in
// its object's `extra`, as written.
module mlibs.lottie;

import std;
import mlibs.json;

namespace mlibs::lottie {

const std::string* Extra::find(std::string_view key) const noexcept {
    for (const auto& [name, text] : members)
        if (name == key)
            return &text;
    return nullptr;
}

const Precomposition* Animation::precomposition(std::string_view id) const noexcept {
    for (const auto& asset : assets)
        if (asset.id == id)
            if (const auto* precomposition = std::get_if<Precomposition>(&asset.kind))
                return precomposition;
    return nullptr;
}

namespace {

using json::Node;

class Reader {
public:
    explicit Reader(const json::Document& document) : document_(document) {}

    std::vector<json::Problem> problems;

    void problem(const Node& at, std::string message, std::string hint = {}) {
        problems.push_back(document_.problem(at, std::move(message), std::move(hint)));
    }

    // The members of `object` the model has no field for.
    static Extra rest(const Node& object, std::initializer_list<std::string_view> known) {
        Extra extra;
        for (const auto& [key, member] : object.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                extra.members.emplace_back(key, member.dump());
        return extra;
    }

    bool object(const Node& node, std::string_view what) {
        if (node.is_object())
            return true;
        problem(node, std::format("{} is an object", what), "{ … }");
        return false;
    }

    // A member that must be there.
    Node required(const Node& object, std::string_view key, std::string_view what) {
        const Node member = object[key];
        if (!member)
            problem(object, std::format("`{}` is required: {}", key, what));
        return member;
    }

    std::optional<double> number(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (const auto value = node.number())
            return value;
        problem(node, std::format("{} is a number", what));
        return std::nullopt;
    }

    std::optional<int> integer(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (const auto value = node.number();
            value && std::floor(*value) == *value && std::abs(*value) <= 2147483647.0)
            return static_cast<int>(*value);
        problem(node, std::format("{} is an integer", what));
        return std::nullopt;
    }

    std::optional<std::string> text(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (auto value = node.text())
            return value;
        problem(node, std::format("{} is a string", what));
        return std::nullopt;
    }

    // values/int-boolean: 0 or 1 (true and false are read as players read them).
    std::optional<bool> flag(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (const auto value = node.boolean())
            return value;
        if (const auto value = node.number(); value && (*value == 0 || *value == 1))
            return *value == 1;
        problem(node, std::format("{} is 0 or 1", what));
        return std::nullopt;
    }

    std::optional<Vector> vector(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (!node.is_array()) {
            problem(node, std::format("{} is an array of numbers", what), "[0, 0]");
            return std::nullopt;
        }
        Vector out;
        for (const auto& item : node.items()) {
            const auto value = item.number();
            if (!value) {
                problem(item, std::format("{} holds numbers", what));
                return std::nullopt;
            }
            out.push_back(*value);
        }
        return out;
    }

    template <class E>
    std::optional<E> constant(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if constexpr (std::is_same_v<std::underlying_type_t<E>, char>) {
            const auto value = node.text();
            if (value && value->size() == 1)
                return static_cast<E>((*value)[0]);
            problem(node, std::format("{} is a one-letter string", what));
            return std::nullopt;
        } else {
            const auto value = integer(node, what);
            if (!value)
                return std::nullopt;
            return static_cast<E>(*value);
        }
    }

    // ---- values

    std::optional<Color> color(const Node& node, std::string_view what) {
        const auto components = vector(node, what);
        if (!components)
            return std::nullopt;
        if (components->size() < 3 || components->size() > 4) {
            problem(node, std::format("{} has three or four components, from 0 to 1", what),
                    "[1, 0.5, 0]");
            return std::nullopt;
        }
        Color out{(*components)[0], (*components)[1], (*components)[2], std::nullopt};
        if (components->size() == 4)
            out.alpha = (*components)[3];
        return out;
    }

    std::optional<std::vector<Point>> points(const Node& node, std::string_view what) {
        if (!node.is_array()) {
            problem(node, std::format("{} is an array of points", what), "[[0, 0], [10, 0]]");
            return std::nullopt;
        }
        std::vector<Point> out;
        for (const auto& item : node.items()) {
            const auto value = vector(item, "a point");
            if (!value)
                return std::nullopt;
            if (value->size() < 2) {
                problem(item, "a point has two coordinates", "[0, 0]");
                return std::nullopt;
            }
            out.push_back({(*value)[0], (*value)[1]});
        }
        return out;
    }

    std::optional<Bezier> bezier(const Node& node) {
        if (!object(node, "a bezier"))
            return std::nullopt;
        Bezier out;
        out.at = node.pointer();
        if (const auto closed = node["c"]) {
            if (const auto value = closed.boolean())
                out.closed = *value;
            else
                problem(closed, "`c` (closed) is a boolean");
        }
        const auto vertices = points(required(node, "v", "the vertices"), "`v` (the vertices)");
        const auto in = points(required(node, "i", "the in tangents"), "`i` (the in tangents)");
        const auto out_tangents =
            points(required(node, "o", "the out tangents"), "`o` (the out tangents)");
        if (!vertices || !in || !out_tangents)
            return std::nullopt;
        if (in->size() != vertices->size() || out_tangents->size() != vertices->size()) {
            problem(node, "a bezier has one in and one out tangent for each vertex");
            return std::nullopt;
        }
        out.vertices = *vertices;
        out.in_tangents = *in;
        out.out_tangents = *out_tangents;
        out.extra = rest(node, {"c", "v", "i", "o"});
        return out;
    }

    // ---- properties

    std::optional<Easing> easing(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (!object(node, what))
            return std::nullopt;
        Easing out;
        for (const auto& [key, into] : {std::pair{"x", &out.x}, std::pair{"y", &out.y}}) {
            const Node coordinate = required(node, key, "a coordinate of the easing handle");
            if (!coordinate)
                return std::nullopt;
            if (const auto single = coordinate.number())
                into->push_back(*single);
            else if (const auto many = vector(coordinate, "an easing coordinate"))
                *into = *many;
            else
                return std::nullopt;
        }
        out.extra = rest(node, {"x", "y"});
        return out;
    }

    // How each kind of property reads its values: `k` when not animated, `s` in a keyframe.
    std::optional<double> value_of(const Node& node, double*, bool keyframe) {
        if (const auto value = node.number())
            return value;
        if (node.is_array() && node.size() >= 1)
            if (const auto first = node[std::size_t{0}].number())
                return first;
        problem(node,
                keyframe ? "a keyframe of a scalar holds an array of one number"
                         : "a scalar is a number",
                keyframe ? "[0]" : "0");
        return std::nullopt;
    }
    std::optional<Vector> value_of(const Node& node, Vector*, bool) {
        if (const auto value = node.number())
            return Vector{*value};
        return vector(node, "a vector");
    }
    std::optional<Color> value_of(const Node& node, Color*, bool) {
        return color(node, "a colour");
    }
    std::optional<Bezier> value_of(const Node& node, Bezier*, bool keyframe) {
        if (keyframe) {
            if (node.is_array() && node.size() == 1)
                return bezier(node[std::size_t{0}]);
            if (node.is_object())
                return bezier(node);
            problem(node, "a keyframe of a path holds an array of one bezier",
                    "[{ \"c\": true, \"v\": […], \"i\": […], \"o\": […] }]");
            return std::nullopt;
        }
        return bezier(node);
    }

    template <class T>
    std::optional<Keyframe<T>> keyframe(const Node& node) {
        if (!object(node, "a keyframe"))
            return std::nullopt;
        Keyframe<T> out;
        out.at = node.pointer();
        const auto time =
            number(required(node, "t", "the keyframe's time, in frames"), "`t` (the time)");
        if (!time)
            return std::nullopt;
        out.time = *time;
        if (const Node start = node["s"]) {
            auto value = value_of(start, static_cast<T*>(nullptr), true);
            if (!value)
                return std::nullopt;
            out.value = std::move(*value);
        }
        out.hold = flag(node["h"], "`h` (hold)").value_or(false);
        out.in = easing(node["i"], "`i` (the in easing)");
        out.out = easing(node["o"], "`o` (the out easing)");
        out.tangent_in = vector(node["ti"], "`ti` (the in tangent)");
        out.tangent_out = vector(node["to"], "`to` (the out tangent)");
        out.extra = rest(node, {"t", "s", "h", "i", "o", "ti", "to"});
        return out;
    }

    template <class T>
    std::optional<Property<T>> property(const Node& node, std::string_view what) {
        if (!node)
            return std::nullopt;
        if (!object(node, what))
            return std::nullopt;
        Property<T> out;
        out.at = node.pointer();
        out.slot = text(node["sid"], "`sid` (a slot's id)");
        out.expression = text(node["x"], "`x` (an expression)");
        const Node frames = node["k"];
        if (const Node animated = node["a"])
            out.animated = flag(animated, "`a` (animated)").value_or(false);
        else
            out.animated = frames.is_array() && frames.size() > 0 &&
                           frames[std::size_t{0}].is_object() && frames[std::size_t{0}]["t"];
        if (!frames) {
            if (!out.slot) {
                problem(node, std::format("`k` is required of {}: its value, or its keyframes when "
                                          "`a` is 1",
                                          what));
                return std::nullopt;
            }
        } else if (out.animated) {
            if (!frames.is_array()) {
                problem(frames, std::format("the keyframes of {} are an array", what));
                return std::nullopt;
            }
            for (const auto& item : frames.items()) {
                auto frame = keyframe<T>(item);
                if (!frame)
                    return std::nullopt;
                out.keyframes.push_back(std::move(*frame));
            }
        } else {
            auto value = value_of(frames, static_cast<T*>(nullptr), false);
            if (!value)
                return std::nullopt;
            out.value = std::move(*value);
        }
        out.extra = rest(node, {"a", "k", "sid", "x"});
        return out;
    }

    template <class T>
    bool required_property(const Node& object, std::string_view key, std::string_view what,
                           Property<T>& into) {
        const Node member = required(object, key, what);
        if (!member)
            return false;
        auto value = property<T>(member, what);
        if (!value)
            return false;
        into = std::move(*value);
        return true;
    }

    template <class T>
    bool optional_property(const Node& object, std::string_view key, std::string_view what,
                           std::optional<Property<T>>& into) {
        const Node member = object[key];
        if (!member)
            return true;
        auto value = property<T>(member, what);
        if (!value)
            return false;
        into = std::move(*value);
        return true;
    }

    std::optional<GradientProperty> gradient_property(const Node& node) {
        if (!object(node, "a gradient's colours"))
            return std::nullopt;
        GradientProperty out;
        out.at = node.pointer();
        const auto count =
            integer(required(node, "p", "how many colour stops"), "`p` (how many colour stops)");
        if (!count)
            return std::nullopt;
        out.count = *count;
        if (!required_property(node, "k", "the gradient's stops", out.stops))
            return std::nullopt;
        out.extra = rest(node, {"p", "k"});
        return out;
    }

    // ---- helpers

    std::optional<Transform> transform(const Node& node,
                                       std::initializer_list<std::string_view> also_known = {}) {
        Transform out;
        out.at = node.pointer();
        if (const Node position = node["p"]) {
            if (position.is_object() && position["s"].boolean().value_or(false) && position["x"]) {
                SplitPosition split;
                split.at = position.pointer();
                if (!required_property(position, "x", "the position's x", split.x))
                    return std::nullopt;
                if (!required_property(position, "y", "the position's y", split.y))
                    return std::nullopt;
                if (!optional_property(position, "z", "the position's z", split.z))
                    return std::nullopt;
                split.extra = rest(position, {"s", "x", "y", "z"});
                out.position = std::move(split);
            } else {
                auto value = property<Vector>(position, "the position");
                if (!value)
                    return std::nullopt;
                out.position = std::move(*value);
            }
        }
        if (!optional_property(node, "a", "the anchor point", out.anchor))
            return std::nullopt;
        if (!optional_property(node, "s", "the scale", out.scale))
            return std::nullopt;
        if (!optional_property(node, "r", "the rotation", out.rotation))
            return std::nullopt;
        if (!optional_property(node, "o", "the opacity", out.opacity))
            return std::nullopt;
        if (!optional_property(node, "sk", "the skew", out.skew))
            return std::nullopt;
        if (!optional_property(node, "sa", "the skew's axis", out.skew_axis))
            return std::nullopt;
        std::vector<std::string_view> known{"a", "p", "s", "r", "o", "sk", "sa"};
        known.insert(known.end(), also_known.begin(), also_known.end());
        for (const auto& [key, member] : node.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                out.extra.members.emplace_back(key, member.dump());
        return out;
    }

    std::optional<Mask> mask(const Node& node) {
        if (!object(node, "a mask"))
            return std::nullopt;
        Mask out;
        out.at = node.pointer();
        out.mode = constant<MaskMode>(node["mode"], "`mode` (the mask's mode)");
        if (!optional_property(node, "o", "the mask's opacity", out.opacity))
            return std::nullopt;
        if (!required_property(node, "pt", "the mask's path", out.shape))
            return std::nullopt;
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        out.extra = rest(node, {"mode", "o", "pt", "nm"});
        return out;
    }

    std::optional<Marker> marker(const Node& node) {
        if (!object(node, "a marker"))
            return std::nullopt;
        Marker out;
        out.at = node.pointer();
        out.comment = text(node["cm"], "`cm` (the comment)").value_or("");
        out.time = number(node["tm"], "`tm` (the time)").value_or(0);
        out.duration = number(node["dr"], "`dr` (the duration)").value_or(0);
        out.extra = rest(node, {"cm", "tm", "dr"});
        return out;
    }

    // ---- shapes

    std::optional<Dash> dash(const Node& node) {
        if (!object(node, "a dash"))
            return std::nullopt;
        Dash out;
        out.at = node.pointer();
        out.type = constant<DashType>(node["n"], "`n` (the dash's type)");
        if (!optional_property(node, "v", "the dash's length", out.length))
            return std::nullopt;
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        out.extra = rest(node, {"n", "v", "nm"});
        return out;
    }

    bool stroke_style(const Node& node, StrokeStyle& into) {
        if (!required_property(node, "w", "the stroke's width", into.width))
            return false;
        into.cap = constant<LineCap>(node["lc"], "`lc` (the line cap)");
        into.join = constant<LineJoin>(node["lj"], "`lj` (the line join)");
        into.miter_limit = number(node["ml"], "`ml` (the miter limit)");
        if (!optional_property(node, "ml2", "the animated miter limit", into.animated_miter_limit))
            return false;
        if (const Node dashes = node["d"]) {
            if (!dashes.is_array()) {
                problem(dashes, "`d` (the dashes) is an array");
                return false;
            }
            for (const auto& item : dashes.items()) {
                auto one = dash(item);
                if (!one)
                    return false;
                into.dashes.push_back(std::move(*one));
            }
        }
        return true;
    }

    bool gradient_style(const Node& node, GradientStyle& into) {
        const Node colours = required(node, "g", "the gradient's colours");
        if (!colours)
            return false;
        auto gradient = gradient_property(colours);
        if (!gradient)
            return false;
        into.gradient = std::move(*gradient);
        if (!required_property(node, "s", "the gradient's start", into.start))
            return false;
        if (!required_property(node, "e", "the gradient's end", into.end))
            return false;
        const auto type =
            constant<GradientType>(required(node, "t", "the gradient's type: 1 linear, 2 radial"),
                                   "`t` (the gradient's type)");
        if (!type)
            return false;
        into.type = *type;
        if (!optional_property(node, "h", "the highlight's length", into.highlight_length))
            return false;
        if (!optional_property(node, "a", "the highlight's angle", into.highlight_angle))
            return false;
        return true;
    }

    std::optional<std::vector<Shape>> shapes(const Node& node, std::string_view what) {
        if (!node.is_array()) {
            problem(node, std::format("{} are an array of shapes", what));
            return std::nullopt;
        }
        std::vector<Shape> out;
        for (const auto& item : node.items()) {
            auto one = shape(item);
            if (!one)
                return std::nullopt;
            out.push_back(std::move(*one));
        }
        return out;
    }

    static constexpr int most_groups = 64;
    int groups_ = 0;  // the groups open as a shape is read

    // What every shape says of itself.
    std::optional<Shape> named_shape(const Node& node) {
        if (!object(node, "a shape"))
            return std::nullopt;
        Shape out;
        out.at = node.pointer();
        const auto type = text(required(node, "ty", "the shape's type (\"gr\", \"sh\", \"fl\", …)"),
                               "`ty` (the shape's type)");
        if (!type)
            return std::nullopt;
        out.type = *type;
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        out.hidden = node["hd"].boolean().value_or(false);
        if (node["hd"] && !node["hd"].is_boolean())
            problem(node["hd"], "`hd` (hidden) is a boolean");
        return out;
    }
    // Every other key, kept as it is written.
    static void rest_of(const Node& node, std::span<const std::string_view> known, Shape& out) {
        for (const auto& [key, member] : node.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                out.extra.members.emplace_back(key, member.dump());
    }

    std::optional<Shape> shape(const Node& node) {
        return node["ty"].text() == "gr" ? group(node) : figure(node);
    }

    // A group: shapes in a shape, so in few words — the frames of this function are what a deep file takes of the stack.
    // A file from elsewhere may nest without end, and a thread's stack may be 512 KB.
    std::optional<Shape> group(const Node& node) {
        if (groups_ == most_groups) {
            problem(node, std::format("groups nest {} deep at most", most_groups));
            return std::nullopt;
        }
        auto out = std::make_unique<std::optional<Shape>>(named_shape(node));
        if (!*out)
            return std::nullopt;
        auto made = std::make_unique<Group>();
        if (const Node count = node["np"])
            made->property_count = number(count, "`np` (the number of properties)");
        if (const Node items = node["it"]) {
            ++groups_;
            auto children = shapes(items, "a group's items");
            --groups_;
            if (!children)
                return std::nullopt;
            made->items = std::move(*children);
        }
        constexpr std::array<std::string_view, 5> known{"ty", "nm", "hd", "np", "it"};
        rest_of(node, known, **out);
        (*out)->kind = std::move(*made);
        return std::move(*out);
    }

    std::optional<Shape> figure(const Node& node) {
        auto begun = named_shape(node);
        if (!begun)
            return std::nullopt;
        Shape out = std::move(*begun);
        std::vector<std::string_view> known{"ty", "nm", "hd"};
        const auto direction = [&] {
            out.direction = constant<ShapeDirection>(node["d"], "`d` (the direction)");
            known.push_back("d");
        };
        const auto opacity = [&](ScalarProperty& into) {
            known.push_back("o");
            return required_property(node, "o", "the opacity", into);
        };
        const std::string& kind = out.type;
        if (kind == "sh") {
            Path path;
            direction();
            if (!required_property(node, "ks", "the path's bezier", path.shape))
                return std::nullopt;
            known.push_back("ks");
            out.kind = std::move(path);
        } else if (kind == "rc") {
            Rectangle rectangle;
            direction();
            if (!required_property(node, "p", "the rectangle's centre", rectangle.position))
                return std::nullopt;
            if (!required_property(node, "s", "the rectangle's size", rectangle.size))
                return std::nullopt;
            if (!optional_property(node, "r", "the rectangle's roundness", rectangle.roundness))
                return std::nullopt;
            known.insert(known.end(), {"p", "s", "r"});
            out.kind = std::move(rectangle);
        } else if (kind == "el") {
            Ellipse ellipse;
            direction();
            if (!required_property(node, "p", "the ellipse's centre", ellipse.position))
                return std::nullopt;
            if (!required_property(node, "s", "the ellipse's size", ellipse.size))
                return std::nullopt;
            known.insert(known.end(), {"p", "s"});
            out.kind = std::move(ellipse);
        } else if (kind == "sr") {
            PolyStar star;
            direction();
            if (!required_property(node, "p", "the star's centre", star.position))
                return std::nullopt;
            if (!required_property(node, "or", "the outer radius", star.outer_radius))
                return std::nullopt;
            if (!required_property(node, "os", "the outer roundness", star.outer_roundness))
                return std::nullopt;
            if (!required_property(node, "r", "the rotation", star.rotation))
                return std::nullopt;
            if (!required_property(node, "pt", "the number of points", star.points))
                return std::nullopt;
            star.star_type = constant<StarType>(node["sy"], "`sy` (1 star, 2 polygon)");
            if (!optional_property(node, "ir", "the inner radius", star.inner_radius))
                return std::nullopt;
            if (!optional_property(node, "is", "the inner roundness", star.inner_roundness))
                return std::nullopt;
            known.insert(known.end(), {"p", "or", "os", "r", "pt", "sy", "ir", "is"});
            out.kind = std::move(star);
        } else if (kind == "fl") {
            Fill fill;
            if (!opacity(fill.opacity))
                return std::nullopt;
            if (!required_property(node, "c", "the fill's colour", fill.color))
                return std::nullopt;
            fill.rule = constant<FillRule>(node["r"], "`r` (the fill rule)");
            known.insert(known.end(), {"c", "r"});
            out.kind = std::move(fill);
        } else if (kind == "st") {
            Stroke stroke;
            if (!opacity(stroke.opacity))
                return std::nullopt;
            if (!required_property(node, "c", "the stroke's colour", stroke.color))
                return std::nullopt;
            if (!stroke_style(node, stroke.style))
                return std::nullopt;
            known.insert(known.end(), {"c", "w", "lc", "lj", "ml", "ml2", "d"});
            out.kind = std::move(stroke);
        } else if (kind == "gf") {
            GradientFill fill;
            if (!opacity(fill.opacity))
                return std::nullopt;
            if (!gradient_style(node, fill.gradient))
                return std::nullopt;
            fill.rule = constant<FillRule>(node["r"], "`r` (the fill rule)");
            known.insert(known.end(), {"g", "s", "e", "t", "h", "a", "r"});
            out.kind = std::move(fill);
        } else if (kind == "gs") {
            GradientStroke stroke;
            if (!opacity(stroke.opacity))
                return std::nullopt;
            if (!gradient_style(node, stroke.gradient))
                return std::nullopt;
            if (!stroke_style(node, stroke.style))
                return std::nullopt;
            known.insert(known.end(),
                         {"g", "s", "e", "t", "h", "a", "w", "lc", "lj", "ml", "ml2", "d"});
            out.kind = std::move(stroke);
        } else if (kind == "tr") {
            ShapeTransform shape_transform;
            auto value = transform(node, {"ty", "nm", "hd"});
            if (!value)
                return std::nullopt;
            shape_transform.transform = std::move(*value);
            out.kind = std::move(shape_transform);
            return out;  // the transform keeps the shape's other members
        } else if (kind == "tm") {
            TrimPath trim;
            if (!required_property(node, "s", "the trim's start", trim.start))
                return std::nullopt;
            if (!required_property(node, "e", "the trim's end", trim.end))
                return std::nullopt;
            if (!required_property(node, "o", "the trim's offset", trim.offset))
                return std::nullopt;
            trim.multiple =
                constant<TrimMultiple>(node["m"], "`m` (1 simultaneously, 2 individually)");
            known.insert(known.end(), {"s", "e", "o", "m"});
            out.kind = std::move(trim);
        } else if (kind == "rp") {
            Repeater repeater;
            if (!required_property(node, "c", "the number of copies", repeater.copies))
                return std::nullopt;
            if (!required_property(node, "o", "the copies' offset", repeater.offset))
                return std::nullopt;
            repeater.composite = integer(node["m"], "`m` (1 the later copies below, 2 above)");
            if (const Node each = node["tr"]) {
                if (!object(each, "`tr` (each copy's transform)"))
                    return std::nullopt;
                auto value = transform(each, {"so", "eo"});
                if (!value)
                    return std::nullopt;
                repeater.transform = std::move(*value);
                if (!optional_property(each, "so", "the first copy's opacity",
                                       repeater.start_opacity))
                    return std::nullopt;
                if (!optional_property(each, "eo", "the last copy's opacity", repeater.end_opacity))
                    return std::nullopt;
            }
            known.insert(known.end(), {"c", "o", "m", "tr"});
            out.kind = std::move(repeater);
        } else if (kind == "mm") {
            out.kind = MergePaths{integer(node["mm"], "`mm` (the merge's mode)")};
            known.push_back("mm");
        } else if (kind == "op") {
            OffsetPath offset;
            if (!required_property(node, "a", "the offset's amount", offset.amount))
                return std::nullopt;
            offset.join = constant<LineJoin>(node["lj"], "`lj` (the line join)");
            if (!optional_property(node, "ml", "the miter limit", offset.miter_limit))
                return std::nullopt;
            known.insert(known.end(), {"a", "lj", "ml"});
            out.kind = std::move(offset);
        } else if (kind == "pb") {
            PuckerBloat pucker;
            if (!required_property(node, "a", "the pucker or bloat's amount", pucker.amount))
                return std::nullopt;
            known.push_back("a");
            out.kind = std::move(pucker);
        } else if (kind == "rd") {
            RoundedCorners rounded;
            if (!required_property(node, "r", "the corners' radius", rounded.radius))
                return std::nullopt;
            known.push_back("r");
            out.kind = std::move(rounded);
        } else if (kind == "zz") {
            ZigZag zig_zag;
            if (!required_property(node, "r", "the ridges a segment", zig_zag.frequency))
                return std::nullopt;
            if (!required_property(node, "s", "the zig-zag's size", zig_zag.amplitude))
                return std::nullopt;
            if (!optional_property(node, "pt", "the zig-zag's points", zig_zag.point_type))
                return std::nullopt;
            known.insert(known.end(), {"r", "s", "pt"});
            out.kind = std::move(zig_zag);
        } else if (kind == "tw") {
            Twist twist;
            if (!required_property(node, "a", "the twist's angle", twist.angle))
                return std::nullopt;
            if (!optional_property(node, "c", "the twist's centre", twist.center))
                return std::nullopt;
            known.insert(known.end(), {"a", "c"});
            out.kind = std::move(twist);
        } else {
            out.kind = UnknownShape{};
        }
        rest_of(node, known, out);
        return out;
    }

    // ---- layers

    std::optional<std::vector<Layer>> layers(const Node& node, std::string_view what) {
        if (!node.is_array()) {
            problem(node, std::format("{} are an array of layers", what));
            return std::nullopt;
        }
        std::vector<Layer> out;
        for (const auto& item : node.items()) {
            auto one = layer(item);
            if (!one)
                return std::nullopt;
            out.push_back(std::move(*one));
        }
        return out;
    }

    std::optional<Layer> layer(const Node& node) {
        if (!object(node, "a layer"))
            return std::nullopt;
        Layer out;
        out.at = node.pointer();
        const auto type = integer(required(node, "ty",
                                           "the layer's type (0 precomposition, 1 solid, 2 image, "
                                           "3 null, 4 shape)"),
                                  "`ty` (the layer's type)");
        const auto in_point =
            number(required(node, "ip", "the frame the layer starts at"), "`ip` (the in point)");
        const auto out_point =
            number(required(node, "op", "the frame the layer ends at"), "`op` (the out point)");
        if (!type || !in_point || !out_point)
            return std::nullopt;
        out.type = *type;
        out.in_point = *in_point;
        out.out_point = *out_point;
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        if (const Node hidden = node["hd"]) {
            if (const auto value = hidden.boolean())
                out.hidden = *value;
            else
                problem(hidden, "`hd` (hidden) is a boolean");
        }
        out.index = integer(node["ind"], "`ind` (the layer's index)");
        out.parent = integer(node["parent"], "`parent` (the parent's index)");
        if (const Node transform_node = node["ks"]) {
            if (!object(transform_node, "`ks` (the layer's transform)"))
                return std::nullopt;
            auto value = transform(transform_node);
            if (!value)
                return std::nullopt;
            out.transform = std::move(*value);
        }
        out.auto_orient = flag(node["ao"], "`ao` (auto-orient)").value_or(false);
        out.matte_mode = constant<MatteMode>(node["tt"], "`tt` (the matte mode)");
        out.matte_parent = integer(node["tp"], "`tp` (the matte's layer)");
        out.blend_mode = integer(node["bm"], "`bm` (the blend mode)");
        out.three_d = flag(node["ddd"], "`ddd` (3D)");
        out.matte_target = flag(node["td"], "`td` (a matte for the next layer)");
        if (const Node effects = node["ef"]) {
            if (!effects.is_array()) {
                problem(effects, "`ef` (the effects) is an array");
                return std::nullopt;
            }
            for (const auto& item : effects.items()) {
                auto one = effect(item);
                if (!one)
                    return std::nullopt;
                out.effects.push_back(std::move(*one));
            }
        }
        if (const Node masks = node["masksProperties"]) {
            if (!masks.is_array()) {
                problem(masks, "`masksProperties` is an array of masks");
                return std::nullopt;
            }
            for (const auto& item : masks.items()) {
                auto one = mask(item);
                if (!one)
                    return std::nullopt;
                out.masks.push_back(std::move(*one));
            }
        }
        std::vector<std::string_view> known{"ty",     "ip",  "op", "nm", "hd", "ind",
                                            "parent", "ks",  "ao", "tt", "tp", "masksProperties",
                                            "bm",     "ddd", "td", "ef"};
        switch (out.type) {
            case static_cast<int>(LayerType::precomposition):
                {
                    PrecompositionLayer precomposition;
                    const auto reference =
                        text(required(node, "refId", "the id of the precomposition it shows"),
                             "`refId`");
                    if (!reference)
                        return std::nullopt;
                    precomposition.reference = *reference;
                    precomposition.width = integer(node["w"], "`w` (the width)");
                    precomposition.height = integer(node["h"], "`h` (the height)");
                    precomposition.stretch = number(node["sr"], "`sr` (the time stretch)");
                    precomposition.start_time = number(node["st"], "`st` (the start time)");
                    if (!optional_property(node, "tm", "the time remap", precomposition.time_remap))
                        return std::nullopt;
                    known.insert(known.end(), {"refId", "w", "h", "sr", "st", "tm"});
                    out.kind = std::move(precomposition);
                    break;
                }
            case static_cast<int>(LayerType::solid):
                {
                    SolidLayer solid;
                    const auto width =
                        integer(required(node, "sw", "the solid's width"), "`sw` (the width)");
                    const auto height =
                        integer(required(node, "sh", "the solid's height"), "`sh` (the height)");
                    const auto color = text(required(node, "sc", "the solid's colour, \"#rrggbb\""),
                                            "`sc` (the colour)");
                    if (!width || !height || !color)
                        return std::nullopt;
                    solid.width = *width;
                    solid.height = *height;
                    solid.color = *color;
                    known.insert(known.end(), {"sw", "sh", "sc"});
                    out.kind = std::move(solid);
                    break;
                }
            case static_cast<int>(LayerType::image):
                {
                    ImageLayer image;
                    const auto reference =
                        text(required(node, "refId", "the id of the image it shows"), "`refId`");
                    if (!reference)
                        return std::nullopt;
                    image.reference = *reference;
                    known.push_back("refId");
                    out.kind = std::move(image);
                    break;
                }
            case static_cast<int>(LayerType::null):
                out.kind = NullLayer{};
                break;
            case static_cast<int>(LayerType::shape):
                {
                    ShapeLayer shape_layer;
                    auto items =
                        shapes(required(node, "shapes", "the layer's shapes"), "a layer's shapes");
                    if (!items)
                        return std::nullopt;
                    shape_layer.shapes = std::move(*items);
                    known.push_back("shapes");
                    out.kind = std::move(shape_layer);
                    break;
                }
            case 5:
                {
                    auto text_layer = text_data(required(node, "t", "the text layer's data"));
                    if (!text_layer)
                        return std::nullopt;
                    known.push_back("t");
                    out.kind = std::move(*text_layer);
                    break;
                }
            default:
                out.kind = UnknownLayer{};
                break;
        }
        for (const auto& [key, member] : node.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                out.extra.members.emplace_back(key, member.dump());
        return out;
    }

    // ---- beyond the specification: effects and text

    std::optional<EffectValue> effect_value(const Node& node) {
        if (!object(node, "an effect's value"))
            return std::nullopt;
        EffectValue out;
        out.at = node.pointer();
        out.type = integer(node["ty"], "`ty` (the value's type)").value_or(0);
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        std::vector<std::string_view> known{"ty", "nm"};
        // `v` by the value's type; a value of a type the model does not read is kept as written.
        if (const Node value = node["v"]; value && value.is_object() && value["k"]) {
            const Node first = value["k"];
            const bool keyframed =
                first.is_array() && first.size() > 0 && first[std::size_t{0}].is_object();
            const Node sample = keyframed ? first[std::size_t{0}]["s"] : first;
            if (out.type == 2 && sample.is_array() && sample.size() >= 3) {
                out.color = property<Color>(value, "an effect's colour");
                if (!out.color)
                    return std::nullopt;
                known.push_back("v");
            } else if (out.type == 3 && sample.is_array()) {
                out.point = property<Vector>(value, "an effect's point");
                if (!out.point)
                    return std::nullopt;
                known.push_back("v");
            } else if (sample.is_number() || (sample.is_array() && sample.size() == 1 &&
                                              sample[std::size_t{0}].is_number())) {
                out.scalar = property<double>(value, "an effect's value");
                if (!out.scalar)
                    return std::nullopt;
                known.push_back("v");
            }
        }
        for (const auto& [key, member] : node.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                out.extra.members.emplace_back(key, member.dump());
        return out;
    }

    std::optional<Effect> effect(const Node& node) {
        if (!object(node, "an effect"))
            return std::nullopt;
        Effect out;
        out.at = node.pointer();
        out.type = integer(node["ty"], "`ty` (the effect's type)").value_or(0);
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        out.enabled = flag(node["en"], "`en` (enabled)");
        if (const Node values = node["ef"]) {
            if (!values.is_array()) {
                problem(values, "`ef` (the effect's values) is an array");
                return std::nullopt;
            }
            for (const auto& item : values.items()) {
                auto one = effect_value(item);
                if (!one)
                    return std::nullopt;
                out.values.push_back(std::move(*one));
            }
        }
        out.extra = rest(node, {"ty", "nm", "en", "ef"});
        return out;
    }

    std::optional<TextDocument> text_document(const Node& node) {
        if (!object(node, "a text document"))
            return std::nullopt;
        TextDocument out;
        out.at = node.pointer();
        out.text = text(node["t"], "`t` (the text)").value_or("");
        out.font = text(node["f"], "`f` (the font's name)").value_or("");
        out.size = number(node["s"], "`s` (the size)").value_or(0);
        if (const Node fill = node["fc"])
            out.fill = color(fill, "`fc` (the fill's colour)");
        if (const Node stroke = node["sc"])
            out.stroke = color(stroke, "`sc` (the stroke's colour)");
        out.stroke_width = number(node["sw"], "`sw` (the stroke's width)");
        if (const Node over = node["of"])
            out.stroke_over_fill = over.boolean();
        out.justify = integer(node["j"], "`j` (the justification)");
        out.tracking = number(node["tr"], "`tr` (the tracking)");
        out.line_height = number(node["lh"], "`lh` (the line height)");
        out.baseline_shift = number(node["ls"], "`ls` (the baseline shift)");
        out.box_size = vector(node["sz"], "`sz` (the box's size)");
        out.box_position = vector(node["ps"], "`ps` (the box's position)");
        out.caps = integer(node["ca"], "`ca` (the caps)");
        std::vector<std::string_view> known{"t",  "f",  "s",  "fc", "sc", "sw", "j",
                                            "tr", "lh", "ls", "sz", "ps", "ca"};
        if (out.stroke_over_fill)
            known.push_back("of");
        for (const auto& [key, member] : node.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                out.extra.members.emplace_back(key, member.dump());
        return out;
    }

    std::optional<TextLayer> text_data(const Node& node) {
        if (!node)
            return std::nullopt;
        if (!object(node, "`t` (the text's data)"))
            return std::nullopt;
        TextLayer out;
        out.at = node.pointer();
        const Node documents = required(node, "d", "the text's documents");
        if (!documents || !object(documents, "`d` (the text's documents)"))
            return std::nullopt;
        const Node frames = required(documents, "k", "the documents' keyframes");
        if (!frames)
            return std::nullopt;
        if (!frames.is_array()) {
            problem(frames, "the documents' keyframes are an array");
            return std::nullopt;
        }
        for (const auto& item : frames.items()) {
            if (!object(item, "a text keyframe"))
                return std::nullopt;
            TextKeyframe frame;
            frame.at = item.pointer();
            frame.time = number(item["t"], "`t` (the time)").value_or(0);
            auto document = text_document(required(item, "s", "the document"));
            if (!document)
                return std::nullopt;
            frame.document = std::move(*document);
            frame.extra = rest(item, {"t", "s"});
            out.documents.push_back(std::move(frame));
        }
        out.document_extra = rest(documents, {"k"});
        out.extra = rest(node, {"d"});
        return out;
    }

    // ---- assets and the animation

    std::optional<Asset> asset(const Node& node) {
        if (!object(node, "an asset"))
            return std::nullopt;
        Asset out;
        out.at = node.pointer();
        const auto id =
            text(required(node, "id", "the asset's id, which layers name in `refId`"), "`id`");
        if (!id)
            return std::nullopt;
        out.id = *id;
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        std::vector<std::string_view> known{"id", "nm"};
        if (const Node list = node["layers"]) {
            auto items = layers(list, "a precomposition's layers");
            if (!items)
                return std::nullopt;
            out.kind = Precomposition{std::move(*items)};
            known.push_back("layers");
        } else if (const Node path = node["p"]) {
            Image image;
            const auto where = text(path, "`p` (the image's file name or data URL)");
            if (!where)
                return std::nullopt;
            image.path = *where;
            image.width = number(node["w"], "`w` (the width)");
            image.height = number(node["h"], "`h` (the height)");
            image.directory = text(node["u"], "`u` (the image's directory)");
            image.embedded = flag(node["e"], "`e` (embedded)");
            known.insert(known.end(), {"p", "w", "h", "u", "e"});
            out.kind = std::move(image);
        } else {
            out.kind = UnknownAsset{};
        }
        for (const auto& [key, member] : node.members())
            if (!std::ranges::contains(known, std::string_view(key)))
                out.extra.members.emplace_back(key, member.dump());
        return out;
    }

    std::optional<Animation> animation(const Node& node) {
        if (!object(node, "an animation"))
            return std::nullopt;
        Animation out;
        const auto frame_rate = number(required(node, "fr", "the frame rate, in frames a second"),
                                       "`fr` (the frame rate)");
        const auto in_point =
            number(required(node, "ip", "the first frame"), "`ip` (the in point)");
        const auto out_point =
            number(required(node, "op", "the frame after the last"), "`op` (the out point)");
        const auto width = integer(required(node, "w", "the width"), "`w` (the width)");
        const auto height = integer(required(node, "h", "the height"), "`h` (the height)");
        if (frame_rate && *frame_rate <= 0)
            problem(node["fr"], "the frame rate is above 0");
        out.version = integer(node["ver"], "`ver` (the specification's version)");
        out.three_d = flag(node["ddd"], "`ddd` (3D)");
        if (const Node fonts = node["fonts"]) {
            if (!object(fonts, "`fonts`"))
                return std::nullopt;
            if (const Node list = fonts["list"]) {
                if (!list.is_array())
                    problem(list, "`fonts.list` is an array of fonts");
                else
                    for (const auto& item : list.items()) {
                        if (!object(item, "a font"))
                            continue;
                        Font font;
                        font.at = item.pointer();
                        font.name = text(item["fName"], "`fName` (the font's name)").value_or("");
                        font.family = text(item["fFamily"], "`fFamily` (the family)").value_or("");
                        font.style = text(item["fStyle"], "`fStyle` (the style)").value_or("");
                        font.ascent = number(item["ascent"], "`ascent`");
                        font.path = text(item["fPath"], "`fPath` (where the font is)");
                        font.origin = integer(item["origin"], "`origin`");
                        font.extra =
                            rest(item, {"fName", "fFamily", "fStyle", "ascent", "fPath", "origin"});
                        out.fonts.push_back(std::move(font));
                    }
            }
            out.fonts_extra = rest(fonts, {"list"});
        }
        out.name = text(node["nm"], "`nm` (the name)").value_or("");
        if (const Node list = node["assets"]) {
            if (!list.is_array())
                problem(list, "`assets` is an array");
            else
                for (const auto& item : list.items())
                    if (auto one = asset(item))
                        out.assets.push_back(std::move(*one));
        }
        if (const Node list = node["markers"]) {
            if (!list.is_array())
                problem(list, "`markers` is an array");
            else
                for (const auto& item : list.items())
                    if (auto one = marker(item))
                        out.markers.push_back(std::move(*one));
        }
        if (const Node slots = node["slots"]) {
            if (!slots.is_object())
                problem(slots, "`slots` is an object of slots by id");
            else
                for (const auto& [id, slot_node] : slots.members()) {
                    if (!object(slot_node, "a slot"))
                        continue;
                    Slot slot{id, {}, slot_node.pointer(), rest(slot_node, {"p"})};
                    const Node property = required(slot_node, "p", "the slot's property");
                    if (!property)
                        continue;
                    slot.property = property.dump();
                    out.slots.push_back(std::move(slot));
                }
        }
        if (auto items = layers(required(node, "layers", "the animation's layers"),
                                "the animation's layers"))
            out.layers = std::move(*items);
        if (!frame_rate || !in_point || !out_point || !width || !height || !problems.empty())
            return std::nullopt;
        out.frame_rate = *frame_rate;
        out.in_point = *in_point;
        out.out_point = *out_point;
        out.width = *width;
        out.height = *height;
        out.extra = rest(node, {"ver", "nm", "fr", "ip", "op", "w", "h", "assets", "markers",
                                "slots", "layers", "ddd", "fonts"});
        return out;
    }
private:
    const json::Document& document_;
};

}  // namespace

std::expected<Animation, std::vector<json::Problem>> read(std::string_view text, std::string file) {
    auto document = json::Document::parse(text, std::move(file));
    if (!document)
        return std::unexpected(std::vector<json::Problem>{document.error()});
    Reader reader(*document);
    auto animation = reader.animation(document->root());
    if (!animation || !reader.problems.empty()) {
        if (reader.problems.empty())
            reader.problem(document->root(), "the animation could not be read");
        return std::unexpected(std::move(reader.problems));
    }
    return std::move(*animation);
}

template <class T>
std::expected<Property<T>, std::vector<json::Problem>> read_slot(const Slot& slot) {
    auto document = json::Document::parse(slot.property, std::format("slot `{}`", slot.id));
    if (!document)
        return std::unexpected(std::vector<json::Problem>{document.error()});
    Reader reader(*document);
    auto property = reader.property<T>(document->root(), "the slot's property");
    if (!property || !reader.problems.empty()) {
        if (reader.problems.empty())
            reader.problem(document->root(), "the slot's property could not be read");
        return std::unexpected(std::move(reader.problems));
    }
    return std::move(*property);
}

template std::expected<Property<double>, std::vector<json::Problem>> read_slot<double>(const Slot&);
template std::expected<Property<Vector>, std::vector<json::Problem>> read_slot<Vector>(const Slot&);
template std::expected<Property<Color>, std::vector<json::Problem>> read_slot<Color>(const Slot&);
template std::expected<Property<Bezier>, std::vector<json::Problem>> read_slot<Bezier>(const Slot&);

}  // namespace mlibs::lottie
