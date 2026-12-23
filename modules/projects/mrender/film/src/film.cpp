module mrender.film;

import std;
import mlibs.geom;
import mlibs.math;
import :passes;

namespace mrender::film {

Film::Film() : passes_(reference()) {}
Film::Film(std::unique_ptr<Passes> passes) noexcept : passes_(std::move(passes)) {}
std::expected<Film, std::string> Film::on(mlibs::rhi::Device& device, const Settings& settings) {
    return on_device(device, settings).transform([](std::unique_ptr<Passes> passes) { return Film(std::move(passes)); });
}
Film::Film(Film&& other) noexcept = default;
Film& Film::operator=(Film&& other) noexcept = default;
Film::~Film() = default;

Done Film::begin(int width, int height) {
    if (width <= 0 || height <= 0) return std::unexpected(std::string("a picture of no pixels"));
    exposed_ = 0, weight_ = 1;
    return passes_->begin(width, height);
}

Done Film::expose(const Instant& instant, float weight) {
    Passes& passes = *passes_;
    // The instant before goes in with the others: what is exposed once, whole, is developed as it is.
    if (exposed_ > 0)
        if (auto kept = passes.keep(weight_); !kept) return kept;
    ++exposed_, weight_ = weight;
    if (auto drawn = passes.world(instant); !drawn) return drawn;
    if (!instant.points.empty())
        if (auto drawn = passes.points(instant); !drawn) return drawn;
    for (const Halo& halo : instant.halos)
        if (halo.reach > 0 && halo.share > 0) passes.halo(halo);
    for (const Plane& plane : instant.planes) {
        if (!plane.list || plane.list->empty()) continue;
        if (auto laid = passes.plane(plane, instant.lamps); !laid) return laid;
    }
    return {};
}

Done Film::develop(const Develop& how, mlibs::rhi::Texture onto) {
    if (exposed_ == 0) return std::unexpected(std::string("nothing was exposed: `expose` an instant first"));
    if (exposed_ > 1 || weight_ != 1)
        if (auto kept = passes_->keep(weight_); !kept) return kept;
    exposed_ = 0;
    return passes_->develop(how, onto);
}

Done Film::copy(raster::Surface& picture) { return passes_->copy(picture); }
mlibs::rhi::Texture Film::texture() const noexcept { return passes_->texture(); }
const mesh::Targets* Film::targets() const noexcept { return passes_->targets(); }
const Told& Film::last() const noexcept { return passes_->last(); }

std::optional<Halo> halo_of(const scene::View& view, Vec3 at, float reach, Vec3 colour, float share, int width, int height) noexcept {
    const Vec3 in = mlibs::math::point(view.view, at);
    if (!(in.z < 0)) return std::nullopt;
    const float across = view.projection.at(0, 0) * in.x / -in.z, down = view.projection.at(1, 1) * in.y / -in.z;
    return Halo{.at = {(across * 0.5f + 0.5f) * static_cast<float>(width), (0.5f - down * 0.5f) * static_cast<float>(height)},
                .reach = view.projection.at(1, 1) * reach / -in.z * static_cast<float>(height) / 2,
                .colour = colour,
                .share = share};
}

std::span<const mlibs::geom::Bvh* const> Trees::of(const World& world) {
    trees_.assign(world.meshes.size(), nullptr);
    if (kept_.size() < world.meshes.size()) kept_.resize(world.meshes.size());
    if (!world.scene) return trees_;
    for (const scene::Instance& thing : world.scene->instances()) {
        if (thing.hidden || !thing.casts || thing.mesh >= world.meshes.size() || !world.meshes[thing.mesh] || trees_[thing.mesh]) continue;
        const mlibs::geom::ClusteredMesh* mesh = world.meshes[thing.mesh];
        const std::uint64_t version = thing.mesh < world.versions.size() ? world.versions[thing.mesh] : 0;
        Kept& kept = kept_[thing.mesh];
        if (!kept.tree || kept.mesh != mesh || kept.version != version) kept = {mesh, version, std::make_unique<mlibs::geom::Bvh>(mlibs::geom::bvh_of(mesh->mesh))};
        trees_[thing.mesh] = kept.tree.get();
    }
    return trees_;
}

}  // namespace mrender::film
