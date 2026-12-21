// A document made in an Engine: its shapes made objects (formulas and graphs by the host's extensions), the world
// by its extension, its steps a hanim Program; a prepared playback's cast; a moment recorded into a display list.
module hanim.document;

import std;
import mlibs.geom;

namespace hanim::document {

namespace {

constexpr double circle_handle = 0.5522847498307936;  // a quarter circle's cubic handle, of its radius

// The cubics of an ellipse of radii rx, ry about the origin, from its top, clockwise.
std::vector<ShapeSegment> ellipse_arcs(double rx, double ry) {
    const double kx = rx * circle_handle, ky = ry * circle_handle;
    return {ShapeSegment::cubic({kx, -ry}, {rx, -ky}, {rx, 0}), ShapeSegment::cubic({rx, ky}, {kx, ry}, {0, ry}),
            ShapeSegment::cubic({-kx, ry}, {-rx, ky}, {-rx, 0}), ShapeSegment::cubic({-rx, -ky}, {-kx, -ry}, {0, -ry})};
}

// A shape's one closed contour, about its origin; and its lowest point (where a drop lands).
std::expected<std::pair<std::vector<Contour>, double>, std::string> contour_of(const ShapeSpec& shape) {
    if (shape.kind == ShapeKind::path) {
        const auto data = mlibs::geom::parse_path_data(shape.data);
        if (!data) return std::unexpected(data.error().message);
        auto imported = import_path(data->view());
        if (!imported) return std::unexpected(imported.error().text());
        std::vector<Contour> contours;
        for (auto& contour : imported->contours) contours.push_back(std::move(contour.geometry));
        double bottom = 0;
        for (const auto& point : data->points) bottom = std::max(bottom, static_cast<double>(point.y));
        if (contours.empty()) return std::unexpected(std::string("the path draws nothing"));
        return std::pair{std::move(contours), bottom};
    }
    Vec2 start{};
    std::vector<ShapeSegment> segments;
    double bottom = 0;
    switch (shape.kind) {
    case ShapeKind::path:
    case ShapeKind::formula:
    case ShapeKind::graph: return std::unexpected(std::string("not one contour: an object of many parts"));
    case ShapeKind::rect: {
        const double w = shape.size.x / 2, h = shape.size.y / 2, r = shape.radius, k = r * (1 - circle_handle);
        bottom = h;
        start = {-w + r, -h};
        segments.push_back(ShapeSegment::line({w - r, -h}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({w - k, -h}, {w, -h + k}, {w, -h + r}));
        segments.push_back(ShapeSegment::line({w, h - r}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({w, h - k}, {w - k, h}, {w - r, h}));
        segments.push_back(ShapeSegment::line({-w + r, h}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({-w + k, h}, {-w, h - k}, {-w, h - r}));
        segments.push_back(ShapeSegment::line({-w, -h + r}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({-w, -h + k}, {-w + k, -h}, {-w + r, -h}));
        break;
    }
    case ShapeKind::circle:
        start = {0, -shape.radius};
        segments = ellipse_arcs(shape.radius, shape.radius);
        bottom = shape.radius;
        break;
    case ShapeKind::ellipse:
        start = {0, -shape.size.y};
        segments = ellipse_arcs(shape.size.x, shape.size.y);
        bottom = shape.size.y;
        break;
    case ShapeKind::polygon:
        start = shape.points.front();
        for (std::size_t index = 1; index < shape.points.size(); ++index) segments.push_back(ShapeSegment::line(shape.points[index]));
        for (const auto point : shape.points) bottom = std::max(bottom, point.y);
        break;
    case ShapeKind::star:
        for (int index = 0; index < shape.count * 2; ++index) {
            const double angle = -std::numbers::pi / 2 + std::numbers::pi * index / shape.count;
            const double radius = index % 2 ? shape.inner : shape.radius;
            const Vec2 point{radius * std::cos(angle), radius * std::sin(angle)};
            if (index == 0) start = point;
            else segments.push_back(ShapeSegment::line(point));
            bottom = std::max(bottom, point.y);
        }
        break;
    }
    auto contour = Contour::copy({start, segments, true});
    if (!contour) return std::unexpected(std::string("its outline could not be made"));
    return std::pair{std::vector<Contour>{std::move(*contour)}, bottom};
}

// A document's colour (sRGB) as the light a material's base is (linear): hanim's conversion.
Vec3 linear_of(const Rgba& colour) { return {srgb_to_linear(colour.r), srgb_to_linear(colour.g), srgb_to_linear(colour.b)}; }

// The objects a step animates (a morph's target is not one).
void animated(const StepSpec& step, std::set<std::string>& out) {
    if (!step.object.empty()) out.insert(step.object);
    if (!step.with.empty()) out.insert(step.with);
    for (const auto& id : step.objects) out.insert(id);
    for (const auto& item : step.items) animated(item, out);
}
void morphs(const StepSpec& step, std::vector<const StepSpec*>& out) {
    if (step.kind == StepKind::morph) out.push_back(&step);
    for (const auto& item : step.items) morphs(item, out);
}
void dropped(const StepSpec& step, std::set<std::string>& out) {
    if (step.kind == StepKind::drop || step.kind == StepKind::drop_in) out.insert(step.object);
    for (const auto& item : step.items) dropped(item, out);
}

struct Builder {
    const Document& document;
    const std::map<std::string, ObjectRef>& refs;
    std::map<std::string, Rgba> fills;  // each object's fill as the steps so far leave it (fade_to keeps its colour)
    Problems problems;
    std::optional<ObjectRef> world;     // the world's object: a part a node

    ObjectRef ref(const std::string& id) const { return refs.at(id); }

    anim::BoundAnimation timed(anim::BoundAnimation animation, const StepSpec& step) const {
        if (step.spring) return animation.spring(*step.spring);
        return animation.duration(step.duration.value_or(seconds(0.5))).easing(step.ease.value_or(ease::in_out_cubic));
    }
    // A recipe's options: the step's timing where it says, the recipe's own otherwise; the object's one part.
    anim::RecipeOptions recipe(const StepSpec& step) const { return {.duration = step.duration, .easing = step.ease, .part = "shape"}; }
    anim::RecipeOptions feedback(const StepSpec& step) const {
        anim::RecipeOptions options;
        if (step.duration) options.duration = *step.duration;
        if (step.ease) options.easing = *step.ease;
        return options;
    }
    std::vector<Program> all(const std::vector<StepSpec>& items) {
        std::vector<Program> out;
        for (const auto& item : items) out.push_back(program(item));
        return out;
    }
    // Each step under its JSON pointer (hanim::labelled): the plan read back
    // says which step of the document governs a moment (hanim at).
    Program program(const StepSpec& step) {
        Program made = unlabelled(step);
        return step.where.empty() || step.kind == StepKind::marker ? made : labelled(std::move(made), step.where);
    }
    Program unlabelled(const StepSpec& step) {
        switch (step.kind) {
        case StepKind::sequence: return sequence(std::span<const Program>(all(step.items)));
        case StepKind::parallel: return parallel(std::span<const Program>(all(step.items)));
        case StepKind::stagger: return stagger(step.step, std::span<const Program>(all(step.items)));
        case StepKind::wait: return wait(step.duration.value_or(seconds(0.5)));
        case StepKind::loop: return loop(program(step.items.front()), step.count, step.alternate);
        case StepKind::marker: return marker(step.name);
        case StepKind::move_to: return timed(anim::move_to(ref(step.object), step.vector), step);
        case StepKind::move_by: return timed(anim::move_by(ref(step.object), step.vector), step);
        case StepKind::rotate_to: return timed(anim::rotate_to(ref(step.object), step.number), step);
        case StepKind::rotate_by: return timed(anim::rotate_by(ref(step.object), step.number), step);
        case StepKind::scale_to: return timed(anim::scale_to(ref(step.object), step.vector), step);
        case StepKind::scale_by: return timed(anim::scale_by(ref(step.object), step.vector), step);
        case StepKind::fill_to:
            fills[step.object] = *step.color;
            return timed(anim::fill_to(ref(step.object), *step.color), step);
        case StepKind::fade_to: {
            Rgba color = fills.contains(step.object) ? fills[step.object] : Rgba{1, 1, 1, 1};
            color.a = static_cast<float>(step.number);
            fills[step.object] = color;
            return timed(anim::fill_to(ref(step.object), color), step);
        }
        case StepKind::morph: return timed(anim::morph(ref(step.object), ref(step.into)), step);
        case StepKind::drop: return anim::drop(part(ref(step.object), "shape"), step.vector, step.drop);
        case StepKind::pulse: return anim::pulse(ref(step.object), step.vector, feedback(step));
        case StepKind::shake: return anim::shake(ref(step.object), step.vector, feedback(step));
        case StepKind::wobble: return anim::wobble(ref(step.object), step.number, feedback(step));
        case StepKind::arc_to: return anim::arc_to(ref(step.object), step.vector, step.number, recipe(step));
        case StepKind::swap: return anim::swap(ref(step.object), ref(step.with), step.vector, step.number, recipe(step));
        default:
            // A recipe of hanim's library, by its name (its parameter and a loop's course as read).
            if (auto made = anim::recipe(step_name(step.kind), ref(step.object), {.number = step.number, .vector = step.vector, .period = step.period, .count = step.count},
                                         recipe(step)))
                return std::move(*made);
            break;
        case StepKind::place_to: return timed(anim::to(part(*world, step.node), ch::node_translation = step.point), step);
        case StepKind::turn_to: return timed(anim::to(part(*world, step.node), ch::node_rotation = step.turn), step);
        case StepKind::scale3_to: return timed(anim::to(part(*world, step.node), ch::node_scale = step.point), step);
        case StepKind::color3_to: return timed(anim::to(part(*world, step.node), ch::base_colour = linear_of(step.color.value_or(Rgba{1, 1, 1, 1}))), step);
        case StepKind::turn_through: return anim::turn_through(part(*world, step.node), step.turns, step.duration.value_or(seconds(1)));
        // The camera's course is the studio's (Studio::camera): the program holds its time.
        case StepKind::camera_orbit: return wait(step.duration.value_or(seconds(4)));
        case StepKind::camera_dolly:
        case StepKind::camera_look: return wait(step.duration.value_or(seconds(1.5)));
        case StepKind::reorder: {
            std::vector<ObjectInput> moving;
            for (const auto& id : step.objects) moving.emplace_back(ref(id));
            return anim::reorder(moving, step.offsets, step.step, recipe(step));
        }
        }
        return wait(seconds(0));
    }
};

// The first step each object takes, in the document's order.
void first_steps(const StepSpec& step, std::map<std::string, StepKind>& out) {
    if (!step.object.empty()) out.try_emplace(step.object, step.kind);
    if (!step.with.empty()) out.try_emplace(step.with, step.kind);
    for (const auto& id : step.objects) out.try_emplace(id, step.kind);
    for (const auto& item : step.items) first_steps(item, out);
}
// The engine's default limits fit a document written by hand; a larger one (a generated scene of hundreds of
// objects) gets them in proportion to its program, so what a document can say is not capped by a host's default.
std::size_t nodes_of(const Program& program) {
    std::size_t count = 1;
    for (const Program& child : program.children()) count += nodes_of(child);
    return count;
}
ProgramLimits limits_for(const Program& program) {
    ProgramLimits limits;
    const std::size_t factor = (2 * nodes_of(program) + limits.max_nodes - 1) / limits.max_nodes;
    if (factor > 1)
        for (std::size_t* limit : {&limits.max_nodes, &limits.max_tracks, &limits.max_segments, &limits.max_total_parts, &limits.max_scopes,
                                   &limits.max_total_property_channels, &limits.max_total_route_segments})
            *limit *= factor;
    return limits;
}

bool entrance(StepKind kind) {
    const anim::RecipeInfo* recipe = anim::find_recipe(step_name(kind));
    return recipe && recipe->kind == anim::RecipeKind::entrance;
}

}  // namespace

std::expected<Built, Problems> build(Engine& engine, const Document& document, const Extensions& extensions) {
    std::set<std::string> moving, falling;
    animated(document.program, moving);
    dropped(document.program, falling);
    Problems problems;
    Built built;
    std::map<std::string, ObjectRef> refs;
    std::map<std::string, Rgba> fills;
    // Formulas morphed into formulas are made as their match (the extension's): the same parts at both ends.
    std::map<std::string, std::size_t> index_of;
    for (std::size_t index = 0; index < document.objects.size(); ++index) index_of.emplace(document.objects[index].id, index);
    std::map<std::string, ObjectDescription> matched;
    std::map<std::string, std::string> partner;
    std::vector<const StepSpec*> morph_steps;
    morphs(document.program, morph_steps);
    for (const StepSpec* step : morph_steps) {
        if (!index_of.contains(step->object) || !index_of.contains(step->into)) continue;
        const auto& from = document.objects[index_of.at(step->object)];
        const auto& into = document.objects[index_of.at(step->into)];
        const bool from_formula = from.shape.kind == ShapeKind::formula, into_formula = into.shape.kind == ShapeKind::formula;
        if (from_formula != into_formula) {
            problems.push_back({step->where, "a formula morphs into a formula (their terms correspond by structure), a shape into a shape"});
            continue;
        }
        if (!from_formula) continue;
        const auto taken = [&](const std::string& id, const std::string& other) { return partner.contains(id) && partner.at(id) != other; };
        if (taken(from.id, into.id) || taken(into.id, from.id)) {
            problems.push_back({step->where, "a formula morphs with one other formula: make a copy for another"});
            continue;
        }
        if (partner.contains(from.id)) continue;
        if (!extensions.formulas) {
            problems.push_back({step->where, "formulas are set by a host with formulas (hanim.studio: `hanim document.render`)"});
            continue;
        }
        auto pair = extensions.formulas(from, into);
        if (!pair) {
            const std::string& where = pair.error().where;
            problems.push_back({where == "from" ? std::format("/objects/{}/shape", index_of.at(from.id))
                                : where == "into" ? std::format("/objects/{}/shape", index_of.at(into.id))
                                                  : step->where,
                                pair.error().text});
            continue;
        }
        partner[from.id] = into.id, partner[into.id] = from.id;
        matched[from.id] = std::move(pair->first);
        matched[into.id] = std::move(pair->second);
    }
    for (std::size_t index = 0; index < document.objects.size(); ++index) {
        const auto& spec = document.objects[index];
        const std::string where = std::format("/objects/{}", index);
        const Transform2D placed{.tx = spec.at.x, .ty = spec.at.y, .sx = spec.scale.x, .sy = spec.scale.y, .rotate = spec.rotation};
        if (spec.shape.kind == ShapeKind::formula || spec.shape.kind == ShapeKind::graph) {
            // Many parts: its root `shape` stands where the object does, the others inside it.
            const bool formula = spec.shape.kind == ShapeKind::formula;
            std::expected<ObjectDescription, std::string> description = std::unexpected(std::string());
            if (const auto found = matched.find(spec.id); found != matched.end()) description = found->second;
            else if (formula && extensions.formula) description = extensions.formula(spec);
            else if (!formula && extensions.graph) description = extensions.graph(spec);
            else description = std::unexpected(std::string(formula ? "a formula is set by a host with formulas (hanim.studio: `hanim document.render`); here, draw it as a path"
                                                                   : "a graph is drawn by a host with hanim.math (hanim.studio: `hanim document.render`); here, draw it as paths"));
            if (!description) {
                problems.push_back({where + "/shape", description.error()});
                continue;
            }
            description->parts.front().local = placed;
            auto made = engine.create_object(*description);
            if (!made) {
                problems.push_back({where, std::string(describe(made.error()).name)});
                continue;
            }
            refs.emplace(spec.id, *made);
            built.refs.push_back(*made);
            if (spec.fill) fills.emplace(spec.id, *spec.fill);
            continue;
        }
        auto contour = contour_of(spec.shape);
        if (!contour) {
            problems.push_back({where + "/shape", contour.error()});
            continue;
        }
        // One part an object, the same id for all: a morph pairs parts by id.
        PartDescription part{.id = "shape", .local = placed, .contours = contour->first, .fill = spec.fill, .stroke = spec.stroke};
        if (falling.contains(spec.id)) part.deformers.push_back(deform::squash({0, contour->second}));
        auto made = engine.create_object({{std::move(part)}});
        if (!made) {
            problems.push_back({where, std::string(describe(made.error()).name)});
            continue;
        }
        refs.emplace(spec.id, *made);
        built.refs.push_back(*made);
        if (spec.fill) fills.emplace(spec.id, *spec.fill);
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    // The world: its object, whose parts are its nodes, each node at its rest at once.
    std::vector<Program> world_start;
    if (document.world) {
        if (!extensions.world) return std::unexpected(Problems{{"/world", "a world is drawn by a host with a 3D scene (hanim.studio: `hanim document.render`); here, the plane's objects alone"}});
        auto made = extensions.world(engine, document);
        if (!made) return std::unexpected(std::move(made.error()));
        built.world = made->object;
        world_start = std::move(made->start);
    }
    // What stands still is held where it is, behind what moves; a hidden one is drawn only while it moves.
    Builder builder{document, refs, fills, {}, built.world};
    std::vector<Program> scene;
    for (const auto& spec : document.objects)
        if (!moving.contains(spec.id) && !spec.hidden)
            scene.push_back(anim::move_to(refs.at(spec.id), spec.at).duration(seconds(0)));
    scene.push_back(builder.program(document.program));
    Program program = scene.size() == 1 ? scene.front() : parallel(std::span<const Program>(scene));
    if (!world_start.empty()) program = sequence({parallel(std::span<const Program>(world_start)), program});
    built.limits = limits_for(program);
    built.program = std::move(program);
    return built;
}

Cast Cast::of(const Document& document, std::span<const ObjectRef> refs, const PreparedProgram& plan) {
    Cast cast;
    const auto tracks = plan.tracks();
    cast.track_of.assign(document.objects.size(), std::nullopt);
    cast.enters_at.assign(document.objects.size(), -std::numeric_limits<double>::infinity());
    std::map<std::string, StepKind> first;
    first_steps(document.program, first);
    for (std::size_t index = 0; index < document.objects.size() && index < refs.size(); ++index)
        for (std::size_t track = 0; track < tracks.size(); ++track)
            if (tracks[track].object == refs[index]) {
                cast.track_of[index] = track;
                if (const auto found = first.find(document.objects[index].id); found != first.end() && entrance(found->second))
                    cast.enters_at[index] = plan.segments()[tracks[track].first_segment].start.count();
            }
    return cast;
}

std::expected<void, std::string> Recorder::record(Engine& engine, PlaybackRef playback, const Cast& cast, seconds time, mrender::DisplayList& list) {
    list.clear();
    for (std::size_t index = 0; index < cast.track_of.size(); ++index) {
        if (!cast.track_of[index] || !cast.on_stage(index, time)) continue;
        const auto frame = engine.frame(playback, *cast.track_of[index]);
        if (!frame || !frame->animation) return std::unexpected(frame ? std::string("no frame") : frame.error().text());
        auto bound = bindings_.find(frame->segment_index);
        if (bound == bindings_.end()) {
            auto made = frame->effects ? vector_render::PreparedVector::bind(*frame->animation, *frame->effects) : vector_render::PreparedVector::bind(*frame->animation);
            if (!made) return std::unexpected("it cannot be drawn: " + made.error().text());
            bound = bindings_.emplace(frame->segment_index, std::move(*made)).first;
        }
        const auto needs = bound->second.requirements();
        world_.resize(std::max(world_.size(), needs.world_transforms));
        parameters_.resize(std::max(parameters_.size(), needs.backend_parameters));
        layers_.resize(std::max(layers_.size(), needs.effect_layers));
        list.begin_node(static_cast<std::uint32_t>(index + 1));
        const auto recorded = bound->second.record(frame->geometry, frame->effect_values, list, {&recording_, world_, parameters_, layers_});
        if (!recorded) return std::unexpected("drawing failed: " + recorded.error().text());
        list.end_node();
    }
    return {};
}

std::expected<Player, Problems> Player::open(Document document, const Extensions& extensions) {
    auto engine = Engine::make();
    if (!engine) return std::unexpected(Problems{{"", "no engine: " + engine.error().text()}});
    Player player(std::move(document), std::move(*engine));
    auto built = build(player.engine_, player.document_, extensions);
    if (!built) return std::unexpected(std::move(built.error()));
    auto plan = player.engine_.prepare(built->program, built->limits);
    if (!plan) return std::unexpected(Problems{{"/program", plan.error().text()}});
    player.plan_ = std::move(*plan);
    auto playback = player.engine_.play(player.plan_);
    if (!playback) return std::unexpected(Problems{{"/program", playback.error().text()}});
    player.playback_ = *playback;
    if (auto paused = player.engine_.pause(player.playback_); !paused) return std::unexpected(Problems{{"/program", paused.error().text()}});
    player.cast_ = Cast::of(player.document_, built->refs, player.plan_);
    return player;
}

std::expected<void, std::string> Player::record(seconds time, mrender::DisplayList& list) {
    const seconds end = plan_.duration();
    const seconds at = std::isfinite(end.count()) ? std::clamp(time, seconds(0), end) : std::max(time, seconds(0));
    if (auto sought = engine_.seek(playback_, at); !sought) return std::unexpected(sought.error().text());
    return recorder_.record(engine_, playback_, cast_, at, list);
}

}  // namespace hanim::document
