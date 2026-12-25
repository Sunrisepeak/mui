// What a document draws: paints as a renderer draws them, and the rendering tree — containers and
// what draws, through nested viewports and <use>, past what only other elements refer to.
module mlibs.svg;

import std;
import mlibs.geom;

namespace mlibs::svg {

namespace {

geom::AffineD inverse_or_zero(const geom::AffineD& matrix) {
    return matrix.inverse().value_or(geom::AffineD{0, 0, 0, 0, 0, 0});
}

bool is_shape(Kind kind) {
    using enum Kind;
    return kind == path || kind == rect || kind == circle || kind == ellipse || kind == line ||
           kind == polyline || kind == polygon;
}

struct Walker {
    const Document& document;
    std::vector<Drawn> tree;
    std::vector<std::size_t> instancing;  // the <use> elements being expanded
    std::vector<Style> contexts;          // their styles, context paints resolved
    std::vector<std::size_t> uses;        // their nodes in the tree

    // A context paint: the innermost <use>'s; none outside one.
    Paint resolved(const Paint& paint) const {
        if (paint.kind == Paint::Kind::context_fill)
            return contexts.empty() ? Paint{} : contexts.back().fill;
        if (paint.kind == Paint::Kind::context_stroke)
            return contexts.empty() ? Paint{} : contexts.back().stroke;
        return paint;
    }

    std::size_t add(std::size_t element, std::size_t parent, const geom::AffineD& local,
                    Style style) {
        style.fill = resolved(style.fill);
        style.stroke = resolved(style.stroke);
        tree.push_back({.element = element,
                        .parent = parent,
                        .instance = uses.empty() ? none : uses.back(),
                        .local = local,
                        .style = std::move(style)});
        return tree.size() - 1;
    }

    // An element to come to, or a <use> to leave. `prefix`: what comes between the parent node's user
    // space and this element's own step (a <use>'s placement); `inherited`: in an instance, the
    // instance parent's style.
    struct Step {
        std::size_t at = 0, parent = none;
        geom::AffineD prefix = {};
        std::shared_ptr<const Style> inherited = {};
        bool leaves = false;
    };
    std::vector<Step> steps;  // the next one last: as deep as the document allows, on any thread's stack

    void walk(std::size_t root) {
        steps.push_back({.at = root});
        while (!steps.empty()) {
            const Step step = std::move(steps.back());
            steps.pop_back();
            if (step.leaves) {
                uses.pop_back();
                contexts.pop_back();
                instancing.pop_back();
            } else {
                come_to(step.at, step.parent, step.prefix, step.inherited);
            }
        }
    }

    void then(std::span<const std::size_t> children, std::size_t parent,
              const std::shared_ptr<const Style>& inherited) {
        for (const std::size_t child : children | std::views::reverse)
            steps.push_back({.at = child, .parent = parent, .inherited = inherited});
    }

    void come_to(std::size_t at, std::size_t parent, const geom::AffineD& prefix,
                 const std::shared_ptr<const Style>& inherited) {
        const Element& element = document.elements[at];
        const Style style = inherited ? document.style_in(at, *inherited) : document.style(at);
        if (!style.display)
            return;
        // This element's own step: what to_root adds below its parent.
        const geom::AffineD own =
            element.parent == none
                ? document.to_root(at)
                : inverse_or_zero(document.to_root(element.parent)) * document.to_root(at);
        if (own.a * own.d - own.b * own.c == 0)
            return;  // a transform that cannot be inverted: nothing of it drawn
        const geom::AffineD local = prefix * own;
        switch (element.kind) {
            case Kind::svg:
            case Kind::g:
            case Kind::a: {
                const std::size_t node = add(at, parent, local, style);
                then(element.children, node,
                     inherited ? std::make_shared<const Style>(style) : nullptr);
                break;
            }
            case Kind::use: {
                const auto placed = document.use(at);
                if (!placed || std::ranges::contains(instancing, at))
                    break;
                const std::size_t node = add(at, parent, local, style);
                steps.push_back({.leaves = true});
                instancing.push_back(at);
                Style context = style;
                context.fill = resolved(style.fill);
                context.stroke = resolved(style.stroke);
                contexts.push_back(std::move(context));
                uses.push_back(node);
                const Element& target = document.elements[placed->target];
                if (target.kind == Kind::symbol || target.kind == Kind::svg) {
                    // Its viewport is the placement; its children drawn in it (`display` does
                    // not apply to a symbol: one is drawn only through a <use>, always).
                    const auto held =
                        std::make_shared<const Style>(document.style_in(placed->target, style));
                    const std::size_t holder = add(placed->target, node, placed->transform, *held);
                    then(target.children, holder, held);
                } else {
                    steps.push_back({.at = placed->target,
                                     .parent = node,
                                     .prefix = placed->transform,
                                     .inherited = std::make_shared<const Style>(style)});
                }
                break;
            }
            case Kind::text:
                if (style.visible)
                    add(at, parent, local, style);
                break;
            case Kind::image:
                add(at, parent, local, style);
                break;
            default:
                if (is_shape(element.kind) && style.visible && document.outline(at))
                    add(at, parent, local, style);
                break;
        }
    }
};

}  // namespace

Painted Document::painted(const Paint& paint, float opacity, std::size_t at) const {
    Painted out;
    out.opacity = opacity;
    const auto fallback = [&] {
        if (paint.fallback && paint.color.a > 0) {
            out.kind = Painted::Kind::color;
            out.color = paint.color;
            out.color.a = 1;
            out.opacity *= paint.color.a;
        }
    };
    const auto own_box = bounding_box(at);
    const bool flat = !own_box || own_box->width <= 0 || own_box->height <= 0;
    switch (paint.kind) {
        case Paint::Kind::color:
            out.kind = Painted::Kind::color;
            out.color = paint.color;
            out.color.a = 1;
            out.opacity *= paint.color.a;
            break;
        case Paint::Kind::server:
            if (auto gradient = this->gradient(paint.server)) {
                if (gradient->stops.empty() ||
                    (gradient->units == Units::object_bounding_box && flat)) {
                    fallback();
                    break;
                }
                if (gradient->stops.size() == 1 || (gradient->radial && gradient->r <= 0)) {
                    const Stop& last = gradient->stops.back();
                    out.kind = Painted::Kind::color;
                    out.color = last.color;
                    out.color.a = 1;
                    out.opacity *= last.opacity * last.color.a;
                    break;
                }
                out.kind = gradient->radial ? Painted::Kind::radial : Painted::Kind::linear;
                std::vector<Stop> stops;
                for (std::size_t index = 0; index < gradient->stops.size(); ++index) {
                    const auto& written = gradient->stops;
                    const bool inside = index > 0 && index + 1 < written.size() &&
                                        written[index - 1].offset == written[index].offset &&
                                        written[index + 1].offset == written[index].offset;
                    if (inside)
                        continue;
                    Stop stop = written[index];
                    stop.opacity *= stop.color.a;
                    stop.color.a = 1;
                    stops.push_back(stop);
                }
                gradient->stops = std::move(stops);
                out.gradient = std::move(*gradient);
            } else if (auto pattern = this->pattern(paint.server)) {
                if (pattern->units == Units::object_bounding_box && flat) {
                    fallback();
                } else {
                    out.kind = Painted::Kind::pattern;
                    out.pattern = std::move(*pattern);
                }
            } else {
                fallback();
            }
            break;
        default:
            break;
    }
    return out;
}

std::vector<Drawn> Document::drawn() const {
    Walker walker{.document = *this};
    if (!elements.empty())
        walker.walk(0);
    return std::move(walker.tree);
}

}  // namespace mlibs::svg
