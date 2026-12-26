// A device's passes: the same steps through mlibs.rhi — the mesh pass, the points and the developing are mrender's own on a
// device; a halo, a plane laid as light and an instant added are here (shaders/).
module mrender.film;

import std;
import mlibs.geom;
import mlibs.math;
import mrender.mesh.gpu;
import mrender.particle.gpu;
import :passes;
import :halo_shaders;
import :instant_shaders;
import :plane_shaders;

namespace mrender::film {
namespace {

namespace rhi = mlibs::rhi;

struct Row {
    float x = 0, y = 0, z = 0, w = 0;
};
std::unexpected<std::string> failed(std::string_view what, const rhi::Error& error) { return std::unexpected(std::format("{} on the device: {}", what, error.message)); }

// What was made on a device, let go with it.
template <class Handle>
class Made {
public:
    Made() = default;
    Made(rhi::Device& device, Handle handle) noexcept : device_(&device), handle_(handle) {}
    Made(Made&& other) noexcept : device_(std::exchange(other.device_, nullptr)), handle_(std::exchange(other.handle_, Handle{})) {}
    Made& operator=(Made&& other) noexcept {
        std::swap(device_, other.device_), std::swap(handle_, other.handle_);
        return *this;
    }
    ~Made() {
        if (device_ && handle_) device_->destroy(handle_);
    }
    [[nodiscard]] Handle operator*() const noexcept { return handle_; }
    explicit operator bool() const noexcept { return static_cast<bool>(handle_); }

private:
    rhi::Device* device_ = nullptr;
    Handle       handle_{};
};
using Target = Made<rhi::Texture>;

class OnDevice final : public Passes {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Passes>, std::string> make(rhi::Device& device, const Settings& settings) {
        auto made = std::unique_ptr<OnDevice>(new OnDevice(device, settings));
        auto pass = mesh::gpu::Pass::make(device, false, true, 4);
        if (!pass) return failed("the mesh pass", pass.error());
        made->pass_.emplace(std::move(*pass));
        auto glow = mesh::gpu::Glow::make(device);
        if (!glow) return failed("the developing", glow.error());
        made->glow_.emplace(std::move(*glow));
        const auto pipeline = [&](Made<rhi::GraphicsPipeline>& into, const rhi::ShaderDesc& vertex, const rhi::ShaderDesc& fragment, rhi::Blend blend, std::string_view label) -> Done {
            auto one = device.create(rhi::GraphicsPipelineDesc{.vertex = &vertex, .fragment = &fragment, .target = rhi::Format::rgba16_float, .blend = blend, .label = label});
            if (!one) return failed(label, one.error());
            into = {device, *one};
            return {};
        };
        const Done ready = pipeline(made->halo_, shaders::halo::halo_vs, shaders::halo::halo_fs, rhi::Blend::additive(), "mrender.film.halo")
                               .and_then([&] { return pipeline(made->laid_, shaders::plane::cover_vs, shaders::plane::laid_fs, rhi::Blend::premultiplied(), "mrender.film.plane"); })
                               .and_then([&] { return pipeline(made->added_, shaders::plane::cover_vs, shaders::instant::added_fs, rhi::Blend::additive(), "mrender.film.instant"); });
        if (!ready) return std::unexpected(ready.error());
        auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
        if (!nearest) return failed("a sampler", nearest.error());
        made->nearest_ = {device, *nearest};
        return made;
    }
    ~OnDevice() override { static_cast<void>(device_.wait_idle()); }

    Done begin(int width, int height) override {
        last_ = {}, shown_ = {};
        // What was recorded and never reached the device (an instant that failed) is not on it.
        if (!list_.empty()) forget();
        list_.clear();
        sparks_listed_ = false;
        if (width == width_ && height == height_) return {};
        width_ = width, height_ = height;
        for (Target* target : {&light_, &depth_, &surface_, &over_, &sum_, &one_, &other_, &colour_, &stops_, &laid_one_, &laid_other_, &layer_depth_, &layer_light_, &layers_light_}) *target = {};
        const Done made = target(light_, rhi::Format::rgba16_float, "mrender.film.light")
                              .and_then([&] { return target(depth_, rhi::Format::d32_float, "mrender.film.depth"); })
                              .and_then([&] { return target(colour_, rhi::Format::rgba8_unorm, "mrender.film.colour"); });
        if (!made) width_ = height_ = 0;  // a size is kept once all of it is there
        return made;
    }

    Done world(const Instant& instant) override {
        static const scene::Scene nothing;
        const World& world = instant.world;
        const scene::Scene& scene = world.scene ? *world.scene : nothing;
        scene::extract(scene, world.view, seen_);
        if (instant.options.occlusion_rays > 0) return std::unexpected(std::string("how open a place is (`occlusion_rays`) is counted by the reference alone: leave it 0 on a device"));
        const bool casts = instant.options.shadows || instant.options.reflection_rays > 0;
        if (auto held = hold(world, casts && settings_.rays); !held) return held;
        const mesh::gpu::Shadows* maps = nullptr;
        if (instant.options.shadows && !settings_.rays) {
            if (auto ready = lights_see(); !ready) return ready;
            maps = &maps_;
        }
        const bool seen_through = std::ranges::any_of(world.materials, &mesh::Material::see_through);
        if (seen_through)
            if (auto ready = layers_made(); !ready) return ready;
        const mesh::gpu::Layers layers{.behind = *stops_, .deep = {*laid_one_, *laid_other_}, .depth = *layer_depth_, .layer = *layer_light_, .gathered = *layers_light_};
        pass_->record(list_, scene, seen_, world.view, world.materials, *light_, *depth_, across(), down(), instant.options, maps, seen_through ? &layers : nullptr);
        ++last_.instants;
        return {};
    }

    Done points(const Instant& instant) override {
        if (!points_) {
            auto made = particle::gpu::Pass::make(device_);
            if (!made) return failed("points", made.error());
            points_.emplace(std::move(*made));
        }
        if (auto ready = target(surface_, rhi::Format::rgba16_float, "mrender.film.surface"); !ready) return ready;
        const World& world = instant.world;
        static const scene::Scene nothing;
        // How far each surface is: what the points before it are seen over, and those behind it are not. What the eye
        // sees through, or through the holes of, is no surface there.
        pass_->use(world.materials);
        pass_->record_surface(list_, world.scene ? *world.scene : nothing, seen_, world.view, *surface_, *depth_, across(), down(), instant.options);
        if (auto drawn = points_->record(list_, instant.points, world.view, *light_, *surface_, across(), down(), instant.moment); !drawn) return failed("points", drawn.error());
        sparks_listed_ = true;
        return {};
    }

    void halo(const Halo& halo) override {
        const Vec3 colour = in_air(halo);
        const std::array<Row, 3> told{Row{halo.at.x, halo.at.y, halo.reach}, Row{colour.x, colour.y, colour.z}, Row{static_cast<float>(width_), static_cast<float>(height_)}};
        over(*light_, rhi::LoadOp::load, *halo_, [&] {
            list_.push_uniforms(rhi::Stage::vertex, 0, told);
            list_.push_uniforms(rhi::Stage::fragment, 0, told);
            list_.draw(6);
        });
    }

    Done plane(const Plane& plane, std::span<const Lamp> lamps) override {
        if (!renderer_) {
            auto made = GpuRenderer::create(device_);
            if (!made) return failed("the plane's renderer", made.error());
            renderer_.emplace(std::move(*made));
        }
        if (auto ready = target(over_, rhi::Format::rgba8_unorm, "mrender.film.plane"); !ready) return ready;
        const auto report = renderer_->render(*plane.list, *over_, plane.resources, {.scale = plane.scale, .background = mlibs::geom::Color{0, 0, 0, 0}});
        if (!report) return failed("a plane", report.error());
        if (report->invalid_paints || report->effects_skipped) return std::unexpected(std::string("the renderer skipped part of a plane"));
        struct {
            Row                         size;
            std::array<Row, most_lamps> place, colour;
        } told{};
        const std::size_t count = lamps.size();
        told.size = {1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_), plane.gives, static_cast<float>(count)};
        for (std::size_t lamp = 0; lamp < count; ++lamp)
            told.place[lamp] = {lamps[lamp].at.x, lamps[lamp].at.y, lamps[lamp].reach}, told.colour[lamp] = {lamps[lamp].colour.x, lamps[lamp].colour.y, lamps[lamp].colour.z};
        over(*light_, rhi::LoadOp::load, *laid_, [&] {
            list_.push_uniforms(rhi::Stage::fragment, 0, told);
            list_.bind_texture(rhi::Stage::fragment, 0, *over_, *nearest_);
            list_.draw(3);
        });
        return submit();  // the next plane is drawn where this one was
    }

    Done keep(float weight, bool first) override {
        if (auto ready = target(sum_, rhi::Format::rgba16_float, "mrender.film.sum"); !ready) return ready;
        over(*sum_, first ? rhi::LoadOp::clear : rhi::LoadOp::load, *added_, [&] {
            list_.push_uniforms(rhi::Stage::fragment, 0, Row{weight, 1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_)});
            list_.bind_texture(rhi::Stage::fragment, 0, *light_, *nearest_);
            list_.draw(3);
        });
        return submit();  // the device begins on it while the next instant is made ready
    }

    Done develop(const Develop& how, bool summed, rhi::Texture onto) override {
        if (auto ready = target(one_, rhi::Format::rgba16_float, "mrender.film.spread").and_then([&] { return target(other_, rhi::Format::rgba16_float, "mrender.film.spread.other"); }); !ready) return ready;
        shown_ = onto ? onto : *colour_;
        glow_->record(list_, summed ? *sum_ : *light_, *one_, *other_, shown_, across(), down(), how);
        return submit();
    }

    Done copy(raster::Surface& picture) override {
        picture.resize(width_, height_);
        if (!shown_) return std::unexpected(std::string("nothing is developed"));
        if (auto read = device_.read(shown_, {0, 0, across(), down()}, std::as_writable_bytes(picture.pixels())); !read) return failed("the picture read back", read.error());
        return {};
    }
    [[nodiscard]] rhi::Texture texture() const noexcept override { return shown_; }

private:
    OnDevice(rhi::Device& device, const Settings& settings) : device_(device), settings_(settings) {
        settings_.rays = settings.rays && device.caps().compute;  // rays read buffers in a shader: WebGL2 has none
    }
    [[nodiscard]] std::uint32_t across() const noexcept { return static_cast<std::uint32_t>(width_); }
    [[nodiscard]] std::uint32_t down() const noexcept { return static_cast<std::uint32_t>(height_); }

    Done target(Target& into, rhi::Format format, std::string_view label, std::uint32_t width = 0, std::uint32_t height = 0) {
        if (into) return {};
        auto made = device_.create(rhi::TextureDesc{format, width ? width : across(), height ? height : down(),
                                                    rhi::is_depth(format) ? rhi::TextureUsage::depth_target : rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, label});
        if (!made) return failed(label, made.error());
        into = {device_, *made};
        return {};
    }
    template <class Draw>
    void over(rhi::Texture target, rhi::LoadOp load, rhi::GraphicsPipeline pipeline, const Draw& draw) {
        list_.begin_render({target, load});
        list_.set_viewport(0, 0, static_cast<float>(width_), static_cast<float>(height_));
        list_.set_pipeline(pipeline);
        draw();
        list_.end_render();
    }
    Done submit() {
        const auto given = device_.submit(list_);
        list_.clear();
        if (!given) {
            forget();
            return failed("an instant", given.error());
        }
        if (std::exchange(sparks_listed_, false)) points_->submitted();
        return {};
    }
    // Every mesh and picture of the world is given again: what was to be given is not there.
    void forget() noexcept {
        places_.forget();
        pictures_unsure_ = true;
    }

    // The world's meshes, pictures and trees as the device holds them: only what is another since the last instant is given.
    Done hold(const World& world, bool casts) {
        if (pictures_unsure_ || !std::ranges::equal(world.textures, textures_)) {
            // Loading lets go of the pictures before: until it has all of these, the device holds none it can be said to.
            pictures_unsure_ = true;
            if (auto loaded = pass_->load_textures(world.textures); !loaded) return failed("the pictures", loaded.error());
            textures_.assign(world.textures.begin(), world.textures.end());
            pictures_unsure_ = false;
        }
        const std::span<const Place> places = places_.look(world);
        trees_.follow(places);
        const auto trees = casts ? trees_.of(world) : std::span<const mlibs::geom::Bvh* const>{};
        there_.resize(places.size());
        for (std::size_t which = 0; which < places.size(); ++which) {
            Given& there = there_[which];
            const auto place = static_cast<std::uint32_t>(which);
            const Place now = places[which];
            if (now == Place::empty) {
                if (std::exchange(there, {}).mesh) pass_->unload(place);
                continue;
            }
            if (now != Place::same) {
                // The same triangles moved are written over; any other mesh takes the place.
                const mlibs::geom::ClusteredMesh& mesh = *world.meshes[which];
                if (const auto given = now == Place::moved ? pass_->bend(list_, place, mesh) : pass_->load(list_, place, mesh); !given) {
                    places_.forget();  // this one and those after it were not given
                    return failed("a mesh", given.error());
                }
                there = {.mesh = true};
            }
            if (which < trees.size() && trees[which] && !there.tree) {
                if (auto given = pass_->cast(place, *trees[which], *world.meshes[which]); !given) {
                    places_.forget();
                    return failed("a mesh's tree", given.error());
                }
                there.tree = true;
            }
        }
        return {};
    }

    // What a see-through surface is drawn by (`mesh::gpu::Layers`): made with the first of them.
    Done layers_made() {
        return target(stops_, rhi::Format::r32_float, "mrender.film.stops")
            .and_then([&] { return target(laid_one_, rhi::Format::r32_float, "mrender.film.layers.deep"); })
            .and_then([&] { return target(laid_other_, rhi::Format::r32_float, "mrender.film.layers.deeper"); })
            .and_then([&] { return target(layer_depth_, rhi::Format::d32_float, "mrender.film.layers.depth"); })
            .and_then([&] { return target(layer_light_, rhi::Format::rgba16_float, "mrender.film.layer"); })
            .and_then([&] { return target(layers_light_, rhi::Format::rgba16_float, "mrender.film.layers"); });
    }

    // What the sun and the lamps see, for a frame whose lights are not followed by rays.
    Done lights_see() {
        maps_.size = settings_.sun_map, maps_.distance = settings_.sun_distance, maps_.lamp_size = settings_.lamp_map, maps_.lamps = settings_.lamps;
        const std::uint32_t wide = maps_.lamp_size * 6, high = maps_.lamp_size * maps_.lamps;
        const Done ready = target(sun_map_, rhi::Format::r32_float, "mrender.film.sun", maps_.size, maps_.size)
                               .and_then([&] { return target(sun_depth_, rhi::Format::d32_float, "mrender.film.sun.depth", maps_.size, maps_.size); })
                               .and_then([&] { return maps_.lamps ? target(lamps_map_, rhi::Format::r32_float, "mrender.film.lamps", wide, high) : Done{}; })
                               .and_then([&] { return maps_.lamps ? target(lamps_depth_, rhi::Format::d32_float, "mrender.film.lamps.depth", wide, high) : Done{}; });
        maps_.map = *sun_map_, maps_.depth = *sun_depth_, maps_.lamps_map = *lamps_map_, maps_.lamps_depth = *lamps_depth_;
        return ready;
    }

    struct Given {
        bool mesh = false, tree = false;  // as they are now
    };

    rhi::Device&                       device_;
    Settings                           settings_;
    int                                width_ = 0, height_ = 0;  // of the targets, once they are all there
    rhi::CommandList                   list_;
    rhi::Texture                       shown_;  // where the picture developed is
    scene::Extracted                   seen_;
    Places                             places_;
    Trees                              trees_;
    std::vector<Given>                 there_;
    std::vector<const mesh::Texture*>  textures_;
    bool                               pictures_unsure_ = false;  // the pass may not hold `textures_`
    bool                               sparks_listed_ = false;    // `list_` holds what `points_` recorded
    std::optional<mesh::gpu::Pass>     pass_;
    std::optional<mesh::gpu::Glow>     glow_;
    std::optional<particle::gpu::Pass> points_;    // made with the first of them
    std::optional<GpuRenderer>         renderer_;  // … the first plane
    Made<rhi::GraphicsPipeline>        halo_, laid_, added_;
    Made<rhi::Sampler>                 nearest_;
    Target                             light_, depth_, surface_, over_, sum_, one_, other_, colour_;
    Target                             stops_, laid_one_, laid_other_, layer_depth_, layer_light_, layers_light_;  // the see-through's
    mesh::gpu::Shadows                 maps_;
    Target                             sun_map_, sun_depth_, lamps_map_, lamps_depth_;
};

}  // namespace

rhi::ShaderFormats Film::shader_formats() noexcept { return mesh::gpu::Pass::shader_formats(); }

std::expected<std::unique_ptr<Passes>, std::string> on_device(rhi::Device& device, const Settings& settings) { return OnDevice::make(device, settings); }

}  // namespace mrender::film
