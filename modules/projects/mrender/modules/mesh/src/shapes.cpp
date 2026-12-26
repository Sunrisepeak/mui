module mrender.mesh;

import std;
import mlibs.geom;
import mlibs.math;
import mrender.scene;

namespace mrender::mesh {

namespace geom = mlibs::geom;
namespace math = mlibs::math;

namespace {

constexpr std::uint32_t nowhere = 0xffffffffu;
const geom::ClusteredMesh& nothing() {
    static const geom::ClusteredMesh none;
    return none;
}

}  // namespace

void Shapes::cut(std::span<const Standing> standing, scene::Scene& scene, const scene::View& view, int height, std::uint32_t first) {
    ++cuts_;
    // The eye, from the view: its turn is its first three columns, so the way back is by their rows.
    const auto across = [&](std::size_t axis) { return math::Vec3d{view.view.at(axis, 0), view.view.at(axis, 1), view.view.at(axis, 2)}; };
    const math::Vec3d moved = across(3), eye{-dot(across(0), moved), -dot(across(1), moved), -dot(across(2), moved)};
    const geom::Frustum seen = geom::Frustum::of(view.projection * view.view);
    asked_.pixels = view.projection.at(1, 1) * height * 0.5;
    asked_.nearest = 0;
    for (std::uint32_t side = 0; side < seen.count; ++side)  // the sides pass through the eye; the near one stands off it
        asked_.nearest = std::max(asked_.nearest, -(dot(math::widened(seen.planes[side].normal), eye) + static_cast<double>(seen.planes[side].distance)));

    place_of_.clear();
    for (const Standing& one : standing) {
        const auto* instance = scene.find(one.id);
        if (!instance || instance->hidden || !one.shape) continue;
        asked_.size = one.size, asked_.turn = one.turn, asked_.eye = eye - one.at;
        asked_.bounds.clear();
        for (std::uint32_t side = 0; side < seen.count; ++side) {
            const math::Vec3d inward = math::widened(seen.planes[side].normal);
            asked_.bounds.push_back({inward, static_cast<double>(seen.planes[side].distance) + dot(inward, one.at)});
        }
        Kept& kept = kept_[one.id];
        if (kept.shape != one.shape) kept.shape = one.shape, kept.drawn = nullptr;  // another shape: the last one's mesh is not its
        kept.drawn = kept.shape->drawn_for(asked_, std::move(kept.drawn));
        kept.cut = cuts_;
        place_of_.emplace_back(kept.drawn.get(), nowhere);
    }
    std::erase_if(kept_, [&](const auto& one) { return one.second.cut != cuts_; });

    // Each mesh once, to be looked up by.
    using Placed = std::pair<const geom::Drawn*, std::uint32_t>;
    std::ranges::sort(place_of_, {}, &Placed::first);
    const auto twice = std::ranges::unique(place_of_, {}, &Placed::first);
    place_of_.erase(twice.begin(), twice.end());
    const auto found_of = [&](const geom::Drawn* drawn) {
        const auto at = std::ranges::lower_bound(place_of_, drawn, {}, &Placed::first);
        return at != place_of_.end() && at->first == drawn ? at : place_of_.end();
    };
    // A mesh drawn before stays in its place; a new one takes a place nothing is drawn from now, or one more.
    for (std::size_t place = 0; place < places_.size(); ++place) {
        const auto found = found_of(places_[place].get());
        if (found != place_of_.end()) found->second = static_cast<std::uint32_t>(place);
        else if (places_[place]) places_[place] = nullptr, versions_[place] = ++placed_;
    }
    std::size_t next = 0;
    for (const Standing& one : standing) {
        const auto kept = kept_.find(one.id);
        if (kept == kept_.end()) continue;
        const std::shared_ptr<const geom::Drawn>& drawn = kept->second.drawn;
        std::uint32_t& place = found_of(drawn.get())->second;
        if (place == nowhere) {
            while (next < places_.size() && places_[next]) ++next;
            if (next == places_.size()) places_.emplace_back(), versions_.emplace_back();
            places_[next] = drawn, versions_[next] = ++placed_, place = static_cast<std::uint32_t>(next);
        }
        const scene::Instance& there = *scene.find(one.id);
        scene::Instance instance = there;
        instance.mesh = first + place;
        instance.bounds = drawn->bounds;
        // place · turn · size · middle, the sum of the two places in doubles.
        const math::Mat4 turned = math::rotation(one.turn) * math::scaling(math::narrowed(one.size));
        const auto column = [&](std::size_t axis) { return math::Vec3d{turned.at(axis, 0), turned.at(axis, 1), turned.at(axis, 2)}; };
        const math::Vec3d middle = column(0) * drawn->middle.x + column(1) * drawn->middle.y + column(2) * drawn->middle.z;
        instance.world = math::translation(math::narrowed(one.at + middle)) * turned;
        // Only what is another is said to the scene: its list of changes is what mirrors of it follow.
        const bool other = there.mesh != instance.mesh || there.bounds.low != instance.bounds.low || there.bounds.high != instance.bounds.high;
        const bool moved_to = there.world.values != instance.world.values;
        if (other) static_cast<void>(scene.set(instance));
        if (moved_to) static_cast<void>(scene.move(instance.id, instance.world));
    }
    while (!places_.empty() && !places_.back()) places_.pop_back(), versions_.pop_back();
    meshes_.clear();
    for (const auto& one : places_) meshes_.push_back(one ? &one->mesh : &nothing());
}

std::shared_ptr<const geom::Drawn> Shapes::drawn(scene::Id id) const noexcept {
    const auto kept = kept_.find(id);
    return kept == kept_.end() ? nullptr : kept->second.drawn;
}

std::optional<std::uint32_t> Shapes::part(const scene::Scene& scene, scene::Id id, const geom::Ray& ray) const {
    const auto kept = kept_.find(id);
    const auto* instance = scene.find(id);
    if (kept == kept_.end() || !instance) return std::nullopt;
    const geom::ClusteredMesh& drawn = kept->second.drawn->mesh;
    const auto corner = [&](std::uint32_t index) { return math::point(instance->world, drawn.mesh.positions[index]); };
    std::optional<std::uint32_t> part;
    float nearest = std::numeric_limits<float>::infinity();
    for (std::uint32_t triangle = 0; triangle < drawn.mesh.triangles(); ++triangle) {
        const std::uint32_t* corners = drawn.mesh.indices.data() + static_cast<std::size_t>(triangle) * 3;
        if (const auto away = geom::meet(ray, corner(corners[0]), corner(corners[1]), corner(corners[2])); away && *away < nearest) nearest = *away, part = geom::part_of(drawn, triangle);
    }
    return part;
}

}  // namespace mrender::mesh
