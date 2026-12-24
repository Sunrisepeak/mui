// The viewport's picture on the host's device (OM4; D-187): the scene drawn by `mrender.mesh.gpu` where the window
// is drawn, shown as it is — nothing copied, nothing read back — and, for what the overlay and a click ask of it,
// the depth and who drew each pixel read back once a picture (three passes of the scene and two reads of 2 MB,
// the frame's only wait). The CPU reference stays the truth: `reference()` draws the same scene by it, and the
// device's picture is held to that in the host's tests.
module omui.ui.viewport;

import std;
import omui.core;
import omui.view;
import mlibs.geom;
import mlibs.math;
import mlibs.rhi;
import mrender.mesh;
import mrender.mesh.gpu;
import mrender.overlay.gpu;
import mrender.overlay;
import mrender.raster;
import omui.ui.base;

namespace omui {

namespace gpu = mrender::mesh::gpu;
namespace rhi = mlibs::rhi;

struct SceneViewport::OnDevice {
    rhi::Device*                                    device = nullptr;
    std::optional<gpu::Pass>                        pass;
    std::optional<mrender::overlay::gpu::GridPass>  ground;
    std::optional<rhi::Texture>                     colour, depth, ids, deep;
    std::uint32_t                                   width = 0, height = 0;
    std::vector<std::shared_ptr<const mlibs::geom::Drawn>> loaded;  // the meshes it holds, place by place
    std::span<const mrender::mesh::Texture* const>  pictures;
    bool                                            textured = false;
    std::vector<float>                              depths;     // the last picture's depth, as the projection gives it
    std::vector<std::uint32_t>                      places;     // its pixels' draws: a place in the frame's draws and one more (0: none)
    std::vector<std::uint64_t>                      owners;     // a place's instance number
    bool                                            drawn = false, failed = false;
    OnDevice() = default;
    OnDevice(const OnDevice&) = delete;
    OnDevice& operator=(const OnDevice&) = delete;
    ~OnDevice() { release_targets(); }
    void release_targets() {
        if (!device) return;
        if (colour || depth || ids || deep) static_cast<void>(device->wait_idle());
        for (std::optional<rhi::Texture>* one : {&colour, &depth, &ids, &deep}) {
            if (*one) device->destroy(**one);
            one->reset();
        }
        width = height = 0;
    }
    // The four targets for `wide` × `high` pixels: made again when the size changes.
    bool targets(std::uint32_t wide, std::uint32_t high) {
        if (colour && width == wide && height == high) return true;
        release_targets();
        const auto both = rhi::TextureUsage::color_target | rhi::TextureUsage::sampled;
        auto made_colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, wide, high, both, "viewport.colour"});
        auto made_depth = device->create(rhi::TextureDesc{rhi::Format::d32_float, wide, high, rhi::TextureUsage::depth_target, "viewport.depth"});
        auto made_ids = device->create(rhi::TextureDesc{rhi::Format::r32_uint, wide, high, both, "viewport.ids"});
        auto made_deep = device->create(rhi::TextureDesc{rhi::Format::r32_float, wide, high, both, "viewport.deep"});
        if (made_colour) colour = *made_colour;
        if (made_depth) depth = *made_depth;
        if (made_ids) ids = *made_ids;
        if (made_deep) deep = *made_deep;
        if (!(made_colour && made_depth && made_ids && made_deep)) {
            release_targets();
            return false;
        }
        width = wide, height = high;
        depths.assign(static_cast<std::size_t>(wide) * high, 0.0f);
        places.assign(static_cast<std::size_t>(wide) * high, 0);
        return true;
    }
};

SceneViewport::SceneViewport() = default;

SceneViewport::~SceneViewport() {
    if (attached()) {
        if (number_ != 0) services().remove_picture(number_);
        if (device_number_ != 0) services().remove_picture(device_number_);
    }
}

void SceneViewport::device_leaves() { device_.reset(); }

bool SceneViewport::drawn_on_device() const noexcept { return device_ && device_->drawn; }

std::span<const float> SceneViewport::depth_values() const noexcept {
    if (drawn_on_device()) return device_->depths;
    return targets_.depth;
}

std::uint64_t SceneViewport::device_instance_at(std::size_t pixel) const noexcept {
    if (!device_ || pixel >= device_->places.size()) return 0;
    const std::uint32_t place = device_->places[pixel];
    return place != 0 && place <= device_->owners.size() ? device_->owners[place - 1] : 0;
}

std::optional<rhi::Texture> SceneViewport::device_picture() const {
    if (!drawn_on_device() || !device_->colour) return std::nullopt;
    return device_->colour;
}

void SceneViewport::leave_device() const noexcept {
    if (device_) device_->drawn = false;
}

bool SceneViewport::wants_device(rhi::Device* device) const {
    if (!device || (device_ && (device_->failed && device_->device == device))) return false;
    // What the device does not do: shadows by rays through the meshes' trees, a picture of the surroundings.
    if (source_ && (source_->options.shadows || source_->options.environment.picture)) return false;
    return true;
}

bool SceneViewport::draw_on_device(rhi::Device& device, int width, int height) const {
    if (!device_) {
        device_ = std::make_unique<OnDevice>();
        device_->device = &device;
    }
    OnDevice& on = *device_;
    on.drawn = false;
    const auto fail = [&] {
        on.failed = true;
        return false;
    };
    if (!on.pass) {
        auto made = gpu::Pass::make(device, true, false, 4);
        if (!made) return fail();
        on.pass.emplace(std::move(*made));
        on.loaded.clear();
        on.textured = false;
    }
    if (!on.ground) {
        auto made = mrender::overlay::gpu::GridPass::make(device);
        if (!made) return fail();
        on.ground.emplace(std::move(*made));
    }
    // What it holds already stays; a mesh made for this view goes in its place, before the frame that draws it.
    rhi::CommandList list;
    const auto places = shapes_.places();
    on.loaded.resize(std::max(on.loaded.size(), places.size()));
    for (std::size_t place = 0; place < on.loaded.size(); ++place) {
        const auto now = place < places.size() ? places[place] : nullptr;
        if (on.loaded[place] == now) continue;
        if (!now) on.pass->unload(static_cast<std::uint32_t>(place));
        else if (!on.pass->load(list, static_cast<std::uint32_t>(place), now->mesh)) return fail();
        on.loaded[place] = now;
    }
    const std::span<const mrender::mesh::Texture* const> pictures = source_ ? source_->textures : std::span<const mrender::mesh::Texture* const>{};
    if (!on.textured || on.pictures.data() != pictures.data() || on.pictures.size() != pictures.size()) {
        if (!pictures.empty() && !on.pass->load_textures(pictures)) return fail();
        on.pictures = pictures;
        on.textured = true;
    }
    if (!on.targets(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height))) return fail();

    const mrender::scene::View view = camera_view({static_cast<float>(width), static_cast<float>(height)});
    mrender::scene::extract(world_, view, seen_);
    on.pass->use(materials_);
    const auto wide = static_cast<std::uint32_t>(width), high = static_cast<std::uint32_t>(height);
    mrender::mesh::Options taken = options_of_frame();
    taken.samples = on.pass->samples();  // as many looks as the pass takes, as the CPU's frame does
    on.pass->record(list, world_, seen_, view, materials_, *on.colour, *on.depth, wide, high, taken);
    on.pass->record_ids(list, world_, seen_, view, *on.ids, *on.depth, wide, high);
    on.pass->record_depth(list, world_, seen_, view, *on.deep, *on.depth, wide, high);
    if (props.grid) on.ground->record(list, *on.colour, *on.deep, view, grid_of_frame(), wide, high, {.reversed = true});
    const auto submitted = device.submit(list);
    if (!submitted) return fail();
    const rhi::Region whole{0, 0, wide, high};
    if (!device.read(*on.ids, whole, std::as_writable_bytes(std::span(on.places))) || !device.read(*on.deep, whole, std::as_writable_bytes(std::span(on.depths)))) return fail();
    // A draw's place is its instance's number, once.
    on.owners.resize(seen_.draws.size());
    const auto instances = world_.instances();
    for (std::size_t place = 0; place < seen_.draws.size(); ++place)
        on.owners[place] = seen_.draws[place].instance < instances.size() ? instances[seen_.draws[place].instance].id : 0;
    on.drawn = true;
    return true;
}

mrender::mesh::Targets SceneViewport::reference() const {
    const int width = std::max(1, static_cast<int>(rendered_.width)), height = std::max(1, static_cast<int>(rendered_.height));
    mrender::mesh::Targets out;
    out.resize(width, height);
    const mrender::scene::View view = camera_view({static_cast<float>(width), static_cast<float>(height)});
    mrender::scene::Extracted seen;
    mrender::scene::extract(world_, view, seen);
    mrender::mesh::Assets assets;
    assets.meshes = shapes_.meshes();
    assets.materials = materials_;
    if (source_) assets.textures = source_->textures;
    mrender::mesh::Options options = options_of_frame();
    options.samples = device_ && device_->pass ? device_->pass->samples() : 4;
    // As the device keeps a corner's place on the screen, so that the same pixels are covered.
    if (device_ && device_->device) options.subpixel_bits = std::clamp<std::uint32_t>(device_->device->caps().subpixel_bits, 1, 8);
    mrender::mesh::Pass pass;
    pass.draw(world_, seen, view, assets, out, options);
    if (props.grid) mrender::overlay::paint_grid(out.colour, width, height, view, grid_of_frame(), {.width = width, .height = height, .values = out.depth, .reversed = true});
    return out;
}

std::vector<std::uint8_t> SceneViewport::picture_pixels() const {
    std::vector<std::uint8_t> out;
    const int width = static_cast<int>(rendered_.width), height = static_cast<int>(rendered_.height);
    if (drawn_on_device() && device_->colour) {
        const auto read = device_->device->read(*device_->colour, rhi::Region{0, 0, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)});
        if (read) {
            out.resize(read->size());
            std::memcpy(out.data(), read->data(), read->size());
        }
        return out;
    }
    out.resize(pixels_.size() * 4);
    for (std::size_t index = 0; index < pixels_.size(); ++index) {
        out[index * 4] = pixels_[index].r, out[index * 4 + 1] = pixels_[index].g, out[index * 4 + 2] = pixels_[index].b, out[index * 4 + 3] = pixels_[index].a;
    }
    return out;
}

}  // namespace omui
