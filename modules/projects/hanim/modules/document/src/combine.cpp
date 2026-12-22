// Objects made of other objects' outlines (`combine`): what each segment of a stage shows, the outlines found from the
// others at a moment and kept until one of them changes, and morphs with such an outline at an end.
//
// The engine animates a stand-in for a combination (its place, paint, opacity and drawing on are the track's, as any
// object's). Where a frame is asked for, the outline is put in its place (FrameView::reshaped), so that what draws,
// samples and exports a frame takes one path. A morph is prepared once, when the stage is made: from a combination it
// begins with the outline that combination has as the step begins; into one it arrives at the outline it has as the step
// ends, and keeps it.
module hanim.document;

import std;
import mlibs.geom;
import mlibs.geom.outline;

namespace hanim::document {

namespace {

namespace geom = mlibs::geom;
constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

// An outline in an object's own space, as a frame holds one: of its one part.
struct Outline {
    std::vector<MorphContourInfo> contours;
    std::vector<ShapeCubic> cubics;
    void clear() { contours.clear(), cubics.clear(); }
    void assign(std::span<const MorphContourInfo> of, std::span<const ShapeCubic> with) {
        contours.assign(of.begin(), of.end()), cubics.assign(with.begin(), with.end());
    }
};

Vec2 mixed(Vec2 from, Vec2 to, double part) noexcept { return {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part}; }

// A path (closed contours of lines, quadratics and cubics) as cubics; a contour of no area to see (a sliver where two
// outlines only touch) is left out.
void cubics_of(const geom::PathData& path, Outline& out) {
    out.clear();
    Vec2 start{}, current{};
    std::size_t point = 0, begun = 0;
    const auto take = [&] {
        const geom::Point& next = path.points[point++];
        return Vec2{next.x, next.y};
    };
    const auto line = [&](Vec2 to) {
        if (to != current) out.cubics.push_back({current, mixed(current, to, 1.0 / 3), mixed(current, to, 2.0 / 3), to});
        current = to;
    };
    const auto close = [&] {
        line(start);
        double twice = 0;  // the area of the control polygon, twice
        const auto cross = [](Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; };
        for (std::size_t index = begun; index < out.cubics.size(); ++index) {
            const ShapeCubic& cubic = out.cubics[index];
            twice += cross(cubic.start, cubic.control1) + cross(cubic.control1, cubic.control2) + cross(cubic.control2, cubic.end);
        }
        if (std::abs(twice) < 2e-3) out.cubics.resize(begun);
        else if (out.cubics.size() > begun) out.contours.push_back({0, out.contours.size(), begun, out.cubics.size() - begun, true});
        begun = out.cubics.size();
    };
    for (const geom::PathVerb verb : path.verbs) {
        switch (verb) {
            case geom::PathVerb::move: start = current = take(); break;
            case geom::PathVerb::line: line(take()); break;
            case geom::PathVerb::quad: {
                const Vec2 control = take(), end = take();
                out.cubics.push_back({current, mixed(current, control, 2.0 / 3), mixed(end, control, 2.0 / 3), end});
                current = end;
                break;
            }
            case geom::PathVerb::cubic: {
                const Vec2 first = take(), second = take(), end = take();
                out.cubics.push_back({current, first, second, end});
                current = end;
                break;
            }
            case geom::PathVerb::close: close(); break;
        }
    }
}

struct Morphing;
// What an object shows in a segment of its track.
struct Source {
    enum class Is : std::uint8_t {
        own,   // the engine's: its own outline, or the shape a morph made it
        live,  // a combination, as its objects are at the moment
        kept,  // the outline a morph into a combination left it with
    };
    Is is = Is::own;
    std::size_t combination = none;    // live: which (an object's index)
    std::shared_ptr<Morphing> from;    // kept: the morph that left it
};
// A morph with a combination at an end: prepared once (when first asked for), sampled as the track's frames are.
struct Morphing {
    std::size_t segment = 0, object = 0, target = none;  // target: the combination morphed into (none: a shape)
    double start = 0;                                    // of the program's course
    Source before;
    bool ready = false;
    PreparedObjectAnimation plan;
    std::vector<FramePart> parts;
    std::vector<ShapeCubic> cubics;
    std::vector<double> values;
    Outline outline;  // as last sampled
    Outline leaves;   // the combination's outline it arrives at, which the object keeps
};
struct Segment {
    Source source;
    std::shared_ptr<Morphing> morph;  // set: the source is what the morph goes from, before it begins
    [[nodiscard]] bool own() const noexcept { return !morph && source.is == Source::Is::own; }
};

struct Combination {
    geom::Combine how = geom::Combine::unite;
    std::string id;
    Vec2 origin{};
    std::vector<std::vector<std::size_t>> of;  // for each name of `of`, its objects
    // The operands' outlines in this object's space, an object each, as now and as what is kept was found from them.
    std::vector<geom::PathData> now, kept;
    double fineness = 0;  // the tolerance the kept outline was found within (0: none yet)
    Outline outline;
};

}  // namespace

struct Combining {
    PreparedProgram plan;
    ObjectRegistry registry;                               // the outlines morphed into, captured
    std::vector<Segment> segments;                         // by the plan's segment
    std::vector<std::optional<Combination>> combinations;  // by object
    std::vector<char> pinned;                              // by object
    struct Shown {
        std::vector<FramePart> parts;
        Outline squashed;
        std::vector<std::array<double, 6>> world;
    };
    std::vector<Shown> shown;  // by object: a frame whose outline was replaced borrows these
    std::size_t combined = 0;
};

std::vector<std::size_t> objects_of(const std::vector<ObjectSpec>& objects, std::string_view name) {
    std::vector<std::size_t> found;
    for (std::size_t index = 0; index < objects.size(); ++index) {
        const std::string_view id = objects[index].id;
        if (id == name || (id.size() > name.size() && id.starts_with(name) && id[name.size()] == '.')) found.push_back(index);
    }
    return found;
}

namespace {

// An outline kept as an object a morph goes into: `of`'s part with `outline` for its contours.
std::expected<Snapshot, std::string> captured(ObjectRegistry& registry, const Snapshot& of, const Outline& outline) {
    const CapturedPart& part = of.parts().front();
    PartDescription made{.id = std::string(part.id), .local = part.local, .contours = {}, .fill = part.fill, .stroke = part.stroke};
    std::vector<ShapeSegment> segments;
    for (const MorphContourInfo& contour : outline.contours) {
        const auto cubics = std::span(outline.cubics).subspan(contour.first_cubic, contour.cubic_count);
        segments.clear();
        for (const ShapeCubic& cubic : cubics) segments.push_back(ShapeSegment::cubic(cubic.control1, cubic.control2, cubic.end));
        auto copied = Contour::copy({cubics.front().start, segments, true}, segments.size());
        if (!copied) return std::unexpected(std::string(describe(copied.error()).text));
        made.contours.push_back(std::move(*copied));
    }
    const auto object = registry.create({{std::move(made)}});
    if (!object) return std::unexpected(std::string(describe(object.error()).text));
    auto snapshot = registry.capture(*object);
    if (!snapshot) return std::unexpected(std::string(describe(snapshot.error()).text));
    return std::move(*snapshot);
}

// Finds what a combination and a morph of it show: the stage's playback read at the moments asked for.
class Finder {
public:
    Finder(Combining& combining, Engine& engine, PlaybackRef playback, const Stage& stage, const Stage::Seek& seek, std::optional<double>& at, double pixels)
        : combining_(combining), engine_(engine), playback_(playback), stage_(stage), seek_(seek), at_(at), pixels_(pixels) {}

    // The object's frame at `time` of the program, its outline replaced where its segment says.
    std::expected<EngineFrame, std::string> frame(std::size_t object, double time) {
        const double moment = stage_.moment_of(object, time);
        auto frame = read(object, moment);
        if (!frame || combining_.segments[frame->segment_index].own() || frame->geometry.parts.empty()) return frame;
        const Segment& segment = combining_.segments[frame->segment_index];
        const Transform2D local = frame->geometry.parts.front().local;
        const double scale = std::max(std::abs(local.sx), std::abs(local.sy));
        const double progress = frame->geometry.progress;
        const Outline* outline = nullptr;
        if (segment.morph && natural(moment) >= segment.morph->start) {
            Morphing& morph = *segment.morph;
            if (auto ready = prepare(morph); !ready) return std::unexpected(ready.error());
            const auto sampled = morph.plan.sample(progress, {morph.parts, morph.cubics, morph.values});
            if (!sampled) return std::unexpected("its morph cannot be sampled: " + sampled.error().text());
            morph.outline.assign(sampled->contours, sampled->cubics);
            outline = &morph.outline;
        } else {
            const Source& source = segment.morph ? segment.morph->before : segment.source;
            if (source.is == Source::Is::own) return frame;
            auto found = of(source, time, scale);
            if (!found) return std::unexpected(found.error());
            outline = *found;
        }
        frame = read(object, moment);  // finding it moved the playback
        if (!frame) return frame;
        replace(object, *frame, *outline);
        return frame;
    }

    // The outline a source other than the engine's is at `time`.
    std::expected<const Outline*, std::string> of(const Source& source, double time, double scale) {
        if (source.is == Source::Is::live) return combined(source.combination, time, scale);
        if (auto ready = prepare(*source.from); !ready) return std::unexpected(ready.error());
        return &source.from->leaves;
    }

    // A morph made ready: from what its object shows as the step begins, into what it becomes — a combination's outline
    // as the step ends, or the shape itself.
    std::expected<void, std::string> prepare(Morphing& morph) {
        if (morph.ready) return {};
        const PreparedSegment& planned = combining_.plan.segments()[morph.segment];
        const double start = planned.start.count(), end = start + planned.options.duration.count();
        const auto scale_of = [](const Transform2D& local) { return std::max(std::abs(local.sx), std::abs(local.sy)); };
        const FrameRequirements needs = planned.animation.requirements();
        std::vector<FramePart> parts(needs.parts), shaped;
        std::vector<ShapeCubic> cubics(needs.cubics);
        std::vector<double> values(needs.values);
        auto source = planned.animation.sample(0, {parts, cubics, values});
        if (!source) return std::unexpected(source.error().text());
        if (morph.before.is != Source::Is::own) {
            const auto outline = of(morph.before, start, scale_of(source->parts.front().local));
            if (!outline) return std::unexpected(outline.error());
            shaped.assign(source->parts.begin(), source->parts.end());
            shaped.front().info.first_contour = 0, shaped.front().info.contour_count = (*outline)->contours.size(), shaped.front().info.base = {};
            source->parts = shaped;
            source->contours = (*outline)->contours;
            source->cubics = (*outline)->cubics;
            source->ends = {};
        }
        Snapshot target = planned.animation.to();
        if (morph.target != none) {
            const auto outline = combined(morph.target, end, scale_of(target.parts().front().local));
            if (!outline) return std::unexpected(outline.error());
            morph.leaves = **outline;
            auto made = captured(combining_.registry, target, morph.leaves);
            if (!made) return std::unexpected(made.error());
            target = std::move(*made);
        }
        MorphOptions options;
        options.shape.max_input_segments = 4096, options.shape.max_output_segments = 16384;
        auto plan = PreparedObjectAnimation::retarget(*source, std::move(target), options);
        if (!plan) return std::unexpected(plan.error().text());
        morph.plan = std::move(*plan);
        const FrameRequirements requirements = morph.plan.requirements();
        morph.parts.resize(requirements.parts), morph.cubics.resize(requirements.cubics), morph.values.resize(requirements.values);
        morph.ready = true;
        return {};
    }

    // A combination's outline at `time`, in its object's space: found again only when an operand's outline there, or how
    // finely it is seen, has changed.
    std::expected<const Outline*, std::string> combined(std::size_t object, double time, double scale) {
        Combination& combination = *combining_.combinations[object];
        const bool pinned = combining_.pinned[object];
        // Within 0.1 pixel where it is seen: told apart to half that, in steps of two, so that a zoom that goes on
        // does not find it again at every frame.
        const geom::Affine view = stage_.view(stage_.turned_back(time));
        const double seen = std::max(1e-6, pixels_ * scale * (pinned ? 1.0 : static_cast<double>(view.max_scale())));
        const double fineness = std::ldexp(1.0, std::clamp(std::ilogb(0.05 / seen), -10, -2));
        std::size_t slot = 0;
        for (const auto& operand : combination.of)
            for (const std::size_t one : operand)
                if (auto gathered = gather(one, time, object, view, combination.now[slot++]); !gathered) return std::unexpected(gathered.error());
        const auto same = [](const geom::PathData& a, const geom::PathData& b) { return a.verbs == b.verbs && a.points == b.points; };
        if (combination.fineness == fineness && std::ranges::equal(combination.now, combination.kept, same)) return &combination.outline;

        const geom::OutlineOptions options{.tolerance = static_cast<float>(fineness), .grid = std::min(1.0 / 4096, fineness / 64)};
        geom::PathData whole, part;
        slot = 0;
        for (std::size_t name = 0; name < combination.of.size(); ++name) {
            // An operand of many objects (a split text's letters) is all of them together.
            geom::PathData together = combination.now[slot++];
            for (std::size_t one = 1; one < combination.of[name].size(); ++one) {
                auto joined = geom::combine_curves(together.view(), combination.now[slot++].view(), geom::Combine::unite, geom::FillRule::nonzero, options);
                if (!joined) return std::unexpected(std::format("`{}`: {}", combination.id, joined.error()));
                together = std::move(joined->path);
            }
            if (name == 0) {
                whole = std::move(together);
                continue;
            }
            auto made = geom::combine_curves(whole.view(), together.view(), combination.how, geom::FillRule::nonzero, options);
            if (!made) return std::unexpected(std::format("`{}`: {}", combination.id, made.error()));
            whole = std::move(made->path);
        }
        cubics_of(whole, combination.outline);
        combination.kept.swap(combination.now);
        combination.fineness = fineness;
        ++combining_.combined;
        return &combination.outline;
    }

    // The frame of an object's track at a moment (the playback put there when it is not).
    std::expected<EngineFrame, std::string> read(std::size_t object, double moment) {
        if (at_ != moment) {
            if (auto sought = seek_(seconds(moment)); !sought) return std::unexpected(sought.error());
            at_ = moment;
        }
        auto frame = engine_.frame(playback_, *stage_.cast.track_of[object]);
        if (!frame) return std::unexpected(frame.error().text());
        return *frame;
    }

    // The program's one course at a moment (a loop plays it again and again).
    [[nodiscard]] double natural(double moment) const noexcept {
        const TimeMap* map = combining_.plan.time_map();
        if (!map) return moment;
        const auto mapped = sample_time(*map, seconds(0), combining_.plan.natural_duration(), seconds(moment));
        return mapped ? mapped->position.count() : -1;
    }

private:
    // Where an operand is at `time`, as a path in the space of the combination `into`. None of it before it is on the
    // stage.
    std::expected<void, std::string> gather(std::size_t object, double time, std::size_t into, const geom::Affine& view, geom::PathData& out) {
        out.verbs.clear(), out.points.clear();
        const double moment = stage_.moment_of(object, time);
        if (!stage_.cast.track_of[object] || !stage_.cast.on_stage(object, seconds(moment))) return {};
        const bool pinned = combining_.pinned[into];
        const Vec2 origin = combining_.combinations[into]->origin;
        auto found = frame(object, time);
        if (!found) return std::unexpected(found.error());
        const FrameView& geometry = found->geometry;
        // The view moves what is not pinned: seen from where the combination is drawn.
        std::optional<geom::AffineD> through;
        if (combining_.pinned[object] != pinned) {
            const geom::AffineD by{view.a, view.b, view.c, view.d, view.e, view.f};
            through = pinned ? std::optional(by) : by.inverse();
        }
        std::vector<std::array<double, 6>>& world = combining_.shown[object].world;
        world.resize(geometry.parts.size());
        for (std::size_t part = 0; part < geometry.parts.size(); ++part) {
            const std::array<double, 6> m = geometry.parts[part].local.matrix();
            const std::size_t parent = geometry.parts[part].info.parent;
            if (parent < part) {
                const auto& o = world[parent];
                world[part] = {o[0] * m[0] + o[2] * m[1],        o[1] * m[0] + o[3] * m[1],
                               o[0] * m[2] + o[2] * m[3],        o[1] * m[2] + o[3] * m[3],
                               o[0] * m[4] + o[2] * m[5] + o[4], o[1] * m[4] + o[3] * m[5] + o[5]};
            } else {
                world[part] = m;
            }
            const std::array<double, 6>& w = world[part];
            const auto placed = [&](Vec2 p) {
                double x = w[0] * p.x + w[2] * p.y + w[4], y = w[1] * p.x + w[3] * p.y + w[5];
                if (through) {
                    const auto [across, down] = through->apply(x, y);
                    x = across, y = down;
                }
                return geom::Point{static_cast<float>(x - origin.x), static_cast<float>(y - origin.y)};
            };
            const MorphPartInfo& info = geometry.parts[part].info;
            for (std::size_t index = info.first_contour; index < info.first_contour + info.contour_count; ++index) {
                const MorphContourInfo& contour = geometry.contours[index];
                const auto cubics = geometry.cubics.subspan(contour.first_cubic, contour.cubic_count);
                if (cubics.empty()) continue;
                out.verbs.push_back(geom::PathVerb::move);
                out.points.push_back(placed(cubics.front().start));
                for (const ShapeCubic& cubic : cubics) {
                    out.verbs.push_back(geom::PathVerb::cubic);
                    out.points.push_back(placed(cubic.control1)), out.points.push_back(placed(cubic.control2)), out.points.push_back(placed(cubic.end));
                }
                out.verbs.push_back(geom::PathVerb::close);
            }
        }
        return {};
    }

    // The frame of an object's one part with `outline` for its own, squashed as its part is.
    void replace(std::size_t object, EngineFrame& frame, const Outline& outline) {
        Combining::Shown& shown = combining_.shown[object];
        FrameView& view = frame.geometry;
        shown.parts.assign(view.parts.begin(), view.parts.end());
        FramePart& part = shown.parts.front();
        part.info.first_contour = 0, part.info.contour_count = outline.contours.size(), part.info.base = {};
        const Outline* drawn = &outline;
        if (const auto squash = view.value(0, ch::squash.id); squash && !part.info.deformers.empty() && ((*squash)[0] != 1 || (*squash)[1] != 1)) {
            double bottom = 0;  // about where the outline as it stands touches down
            for (const ShapeCubic& cubic : outline.cubics)
                bottom = std::max({bottom, cubic.start.y, cubic.control1.y, cubic.control2.y});
            shown.squashed.assign(outline.contours, outline.cubics);
            deform_points(DeformKind::scale, {0, bottom}, {(*squash)[0], (*squash)[1]}, shown.squashed.cubics);
            drawn = &shown.squashed;
        }
        view.parts = shown.parts;
        view.contours = drawn->contours;
        view.cubics = drawn->cubics;
        view.ends = {};
        view.reshaped = true;
    }

    Combining& combining_;
    Engine& engine_;
    PlaybackRef playback_;
    const Stage& stage_;
    const Stage::Seek& seek_;
    std::optional<double>& at_;
    double pixels_;
};

// The morph a segment plays: the object its step goes into, by the step's label.
std::map<std::string, std::string> morphs_of(const Document& document) {
    std::map<std::string, std::string> into;  // a morph's pointer → what it morphs into
    const auto collect = [&](this const auto& self, const StepSpec& step) -> void {
        if (step.kind == StepKind::morph) into[step.where] = step.into;
        for (const auto& item : step.items) self(item);
    };
    collect(document.program);
    return into;
}

}  // namespace

std::expected<std::shared_ptr<Combining>, Problems> combining_of(const CombineContext& context) {
    const auto& [document, plan, engine, playback, stage, seek] = context;
    const std::vector<ObjectSpec>& objects = document.objects;
    auto combining = std::make_shared<Combining>();
    combining->plan = plan;
    combining->segments.resize(plan.segments().size());
    combining->combinations.resize(objects.size());
    combining->shown.resize(objects.size());
    for (std::size_t index = 0; index < objects.size(); ++index) {
        const ShapeSpec& shape = objects[index].shape;
        combining->pinned.push_back(objects[index].pinned);
        if (shape.kind != ShapeKind::combine) continue;
        Combination combination{.how = shape.how, .id = objects[index].id, .origin = shape.origin, .of = {}, .now = {}, .kept = {}, .outline = {}};
        std::size_t count = 0;
        for (const auto& name : shape.of) count += combination.of.emplace_back(objects_of(objects, name)).size();
        combination.now.resize(count), combination.kept.resize(count);
        combining->combinations[index] = std::move(combination);
    }
    const std::map<std::string, std::string> into = morphs_of(document);
    const auto index_of = [&](const std::string& id) { return static_cast<std::size_t>(std::ranges::find(objects, id, &ObjectSpec::id) - objects.begin()); };

    // Every track walked: what each segment shows, and the morphs that have a combination at an end. The morph of one
    // plan (a loop's later courses replay the first's) is one.
    std::vector<std::shared_ptr<Morphing>> morphs;
    std::map<const void*, std::shared_ptr<Morphing>> planned_once;
    for (std::size_t object = 0; object < objects.size(); ++object) {
        if (!stage.cast.track_of[object]) continue;
        const auto& track = plan.tracks()[*stage.cast.track_of[object]];
        Source shows;
        if (objects[object].shape.kind == ShapeKind::combine) shows = {.is = Source::Is::live, .combination = object, .from = {}};
        for (std::size_t index = track.first_segment; index < track.first_segment + track.segment_count; ++index) {
            const PreparedSegment& planned = plan.segments()[index];
            Segment& segment = combining->segments[index];
            segment.source = shows;
            std::size_t target = none;
            for (std::size_t node = planned.node; node != invalid_program_index; node = plan.nodes()[node].parent)
                if (const auto found = into.find(plan.nodes()[node].label); found != into.end()) {
                    target = index_of(found->second);
                    break;
                }
            if (target == none) continue;
            const bool to_combination = objects[target].shape.kind == ShapeKind::combine;
            if (shows.is == Source::Is::own && !to_combination) continue;
            auto& morph = planned_once[planned.animation.identity()];
            if (!morph) {
                morph = std::make_shared<Morphing>();
                morph->segment = index, morph->object = object, morph->target = to_combination ? target : none;
                morph->start = planned.start.count();
                morph->before = shows;
                morphs.push_back(morph);
            }
            segment.morph = morph;
            shows = {};
            if (to_combination) shows = {.is = Source::Is::kept, .combination = none, .from = morph};
        }
    }

    // Each prepared now, so that a moment asked for later has nothing left to make: what cannot be morphed is said here.
    auto registry = ObjectRegistry::make();
    if (!registry) return std::unexpected(Problems{{"/program", std::string(describe(registry.error()).text)}});
    combining->registry = std::move(*registry);
    std::optional<double> at;
    Finder finder{*combining, engine, playback, stage, seek, at, 1.0};
    for (const auto& morph : morphs)
        if (auto ready = finder.prepare(*morph); !ready)
            return std::unexpected(Problems{{plan.nodes()[plan.segments()[morph->segment].node].label,
                                             std::format("`{}` cannot be morphed: {}", objects[morph->object].id, ready.error())}});
    return combining;
}

std::size_t Stage::combined() const noexcept { return combining_ ? combining_->combined : 0; }

std::expected<EngineFrame, std::string> Stage::frame(Engine& engine, PlaybackRef playback, std::size_t object, double time, const Seek& seek,
                                                     std::optional<double>& at, double pixels) const {
    if (!combining_) {
        if (const double moment = moment_of(object, time); at != moment) {
            if (auto sought = seek(seconds(moment)); !sought) return std::unexpected(sought.error());
            at = moment;
        }
        auto frame = engine.frame(playback, *cast.track_of[object]);
        if (!frame) return std::unexpected(frame.error().text());
        return *frame;
    }
    Finder finder{*combining_, engine, playback, *this, seek, at, pixels};
    return finder.frame(object, time);
}

}  // namespace hanim::document
