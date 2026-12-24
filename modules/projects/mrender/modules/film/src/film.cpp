module mrender.film;

import std;
import mlibs.geom;
import mlibs.math;
import mlibs.trace;
import :passes;

namespace mrender::film {
namespace {

// Whether a lamp reaches anywhere at all: one that does not lights nothing, not the pixel it is on either.
bool reaches(const Lamp& lamp) noexcept { return lamp.reach * lamp.reach > 0; }

// The lamps a plane is lit by, in their order: of more than it can be, those that give the most light the farthest.
std::span<const Lamp> strongest(std::span<const Lamp> all, std::vector<Lamp>& kept) {
    std::span<const Lamp> lamps = all;
    std::vector<Lamp> reaching;
    if (!std::ranges::all_of(all, reaches)) {
        std::ranges::copy_if(all, std::back_inserter(reaching), reaches);
        lamps = reaching;
    }
    if (lamps.size() <= most_lamps) {
        if (reaching.empty()) return lamps;
        kept = std::move(reaching);
        return kept;
    }
    const auto gives = [&](std::size_t which) { return lamps[which].reach * lamps[which].reach * std::max({lamps[which].colour.x, lamps[which].colour.y, lamps[which].colour.z}); };
    std::vector<std::size_t> order(lamps.size());
    std::ranges::iota(order, std::size_t{0});
    std::ranges::stable_sort(order, std::ranges::greater{}, gives);
    order.resize(most_lamps);
    std::ranges::sort(order);
    kept.clear();
    for (const std::size_t which : order) kept.push_back(lamps[which]);
    return kept;
}

}  // namespace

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
    exposed_ = 0, weight_ = 1, begun_ = false;
    if (auto begun = passes_->begin(width, height); !begun) return begun;
    begun_ = true;
    return {};
}

Done Film::expose(const Instant& instant, float weight) {
    if (!begun_) return std::unexpected(std::string("no picture: `begin` one first"));
    Passes& passes = *passes_;
    // Where a picture's time goes, a span each (on a device: making its commands ready).
    const auto timed = [](const char* what) { return mlibs::trace::Span(what, "mrender.film"); };
    // The instant before goes in with the others: what is exposed once, whole, is developed as it is.
    if (exposed_ > 0) {
        const auto span = timed("film.keep");
        if (auto kept = passes.keep(weight_, exposed_ == 1); !kept) return kept;
    }
    ++exposed_, weight_ = weight;
    {
        const auto span = timed("film.world");
        if (auto drawn = passes.world(instant); !drawn) return drawn;
    }
    if (!instant.points.empty()) {
        const auto span = timed("film.points");
        if (auto drawn = passes.points(instant); !drawn) return drawn;
    }
    for (const Halo& halo : instant.halos)
        if (halo.reach > 0 && halo.share > 0) passes.halo(halo);
    std::vector<Lamp> kept;
    const std::span<const Lamp> lamps = strongest(instant.lamps, kept);
    for (const Plane& plane : instant.planes) {
        if (!plane.list || plane.list->empty()) continue;
        const auto span = timed("film.plane");
        if (auto laid = passes.plane(plane, lamps); !laid) return laid;
    }
    return {};
}

Done Film::develop(const Develop& how, mlibs::rhi::Texture onto) {
    if (exposed_ == 0) return std::unexpected(std::string("nothing was exposed: `expose` an instant first"));
    const bool summed = exposed_ > 1 || weight_ != 1;
    if (summed)
        if (auto kept = passes_->keep(weight_, exposed_ == 1); !kept) return kept;
    exposed_ = 0;  // shown: what is exposed next is the next picture
    const mlibs::trace::Span span("film.develop", "mrender.film");
    return passes_->develop(how, summed, onto);
}

Done Film::copy(raster::Surface& picture) {
    const mlibs::trace::Span span("film.copy", "mrender.film");  // on a device: what is drawn waited for and read back
    return passes_->copy(picture);
}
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

std::span<const Place> Places::look(const World& world) {
    held_.resize(std::max(held_.size(), world.meshes.size()));
    now_.assign(held_.size(), Place::empty);
    for (std::size_t which = 0; which < held_.size(); ++which) {
        Held& held = held_[which];
        const mlibs::geom::ClusteredMesh* mesh = which < world.meshes.size() ? world.meshes[which] : nullptr;
        if (!mesh || mesh->mesh.indices.empty()) {
            held = {};
            continue;
        }
        // Without a number a place holds the same mesh for as long as it is the same one's address.
        const std::uint64_t version = which < world.versions.size() ? world.versions[which] : 0;
        if (held.mesh && held.version == version && (version != 0 || held.mesh == mesh)) {
            now_[which] = Place::same;
            continue;
        }
        const bool moved = held.mesh && held.corners == mesh->mesh.positions.size() && std::ranges::equal(held.indices, mesh->mesh.indices);
        now_[which] = moved ? Place::moved : Place::another;
        if (!moved) held.indices = mesh->mesh.indices, held.corners = mesh->mesh.positions.size();
        held.mesh = mesh, held.version = version;
    }
    return now_;
}

void Trees::follow(std::span<const Place> places) {
    kept_.resize(std::max(kept_.size(), places.size()));
    for (std::size_t which = 0; which < places.size(); ++which) {
        if (places[which] == Place::same) continue;
        kept_[which].fits = false;
        if (places[which] != Place::moved) kept_[which].tree.reset();
    }
}

std::span<const mlibs::geom::Bvh* const> Trees::of(const World& world) {
    trees_.assign(world.meshes.size(), nullptr);
    if (!world.scene) return trees_;
    for (const scene::Instance& thing : world.scene->instances()) {
        if (thing.hidden || !thing.casts || thing.mesh >= world.meshes.size() || !world.meshes[thing.mesh] || trees_[thing.mesh]) continue;
        const mlibs::geom::Mesh& mesh = world.meshes[thing.mesh]->mesh;
        Kept& kept = kept_[thing.mesh];
        if (kept.tree && !kept.fits && kept.refits < most_refits && mlibs::geom::refit(*kept.tree, mesh)) kept.fits = true, ++kept.refits;
        if (!kept.fits) kept = {std::make_unique<mlibs::geom::Bvh>(mlibs::geom::bvh_of(mesh)), true, 0};
        trees_[thing.mesh] = kept.tree.get();
    }
    return trees_;
}

}  // namespace mrender::film
