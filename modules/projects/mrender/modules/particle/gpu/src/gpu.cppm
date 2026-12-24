// mrender.particle.gpu — particles drawn on a device: mrender.particle's reference through mlibs.rhi alone.
//
//     auto particles = particle::gpu::Pass::make(device);
//     mesh_pass.record(list, world, seen, view, materials, light, depth, width, height, options);   // light: rgba16_float
//     mesh_pass.record_surface(list, world, seen, view, surface, depth, width, height);            // how far each surface is
//     particles->record(list, batches, view, light, surface, width, height);                      // over the light
//
// The same batches as the reference: a particle is an instance as its batch holds it — at three moments, where it goes —, and
// where it is at an instant, how it is laid along its way there and which pixels it reaches are found on the device. A
// batch's particles stay there while its `version` is the same: a frame of many instants gives them once. Batches that all
// add their light are drawn as they are, one draw each — added light is the same in any order; where one is laid `over`,
// every particle of every batch is put in the reference's order first (the farthest first) and drawn in runs of one batch.
// A pixel does what the reference's does: the shape where the eye's way through it meets the particle's square, faded by how
// near it is along that way to the surface behind (`record_surface`'s distance); `add` adds its light, `over` lays it on by
// how much it hides (premultiplied). What is given to the device goes on the caller's list: once that is submitted,
// say so (`submitted`), and it is not given again — particles of a batch whose source (where they are, and its `id`) and
// `version` are those it was given under. A list that is dropped, or not said, is given again.
// A batch's picture (`Batch::sprite`) is put on the device the first time it is seen
// (`mrender.mesh.gpu`'s `picture_on`, on the frame's list) and read at the size the reference reads it — each particle's
// texels a pixel, the same mix between two sizes.
export module mrender.particle.gpu;

import std;
export import mrender.particle;
export import mrender.mesh.gpu;
export import mlibs.rhi;
export import :particle_shaders;

export namespace mrender::particle::gpu {

struct Stats {
    std::uint32_t particles = 0;
    std::uint32_t runs = 0;      // draws: one a batch, or one a stretch of one batch where the order matters
    std::uint32_t given = 0;     // particles put on the device this time (none: it had them)
    std::uint32_t pictured = 0;  // of a batch with a sprite
    std::uint32_t uploaded = 0;  // pictures put on the device this frame (each the first time it is seen)
};

class Pass {
public:
    // The pipelines: added and laid over, onto an rgba16_float target (a frame's light).
    [[nodiscard]] static mlibs::rhi::Result<Pass> make(mlibs::rhi::Device& device);
    [[nodiscard]] static mlibs::rhi::ShaderFormats shader_formats() noexcept;
    Pass(Pass&& other) noexcept;
    Pass& operator=(Pass&& other) noexcept;
    ~Pass();

    // The batches over `light` (rgba16_float, a colour target: what a mesh pass drew there is kept), faded at the
    // surfaces `surface` says (rgba16_float, sampled: `mrender.mesh.gpu`'s `record_surface` of the same view),
    // both `width` × `height`. What the device does not have of the particles is uploaded on `list` first. `moment`: a
    // shutter's instant (none: they stand).
    [[nodiscard]] mlibs::rhi::Result<void> record(mlibs::rhi::CommandList& list, std::span<const Batch> batches, const scene::View& view, mlibs::rhi::Texture light,
                                                  mlibs::rhi::Texture surface, std::uint32_t width, std::uint32_t height, const std::optional<Moment>& moment = {});
    [[nodiscard]] const Stats& last() const noexcept { return last_; }
    // The list `record` last wrote on was submitted: what it gave is on the device, and is not given again.
    void submitted() noexcept;
    // A picture is kept on the device by its address; one changed in place (or gone) is let go here and put there
    // again the next time it is seen.
    void forget(const mesh::Texture* sprite) noexcept;

private:
    Pass() = default;
    void release() noexcept;
    struct Run {
        std::uint32_t batch = 0, count = 0;
        std::array<std::uint32_t, 3> at{};  // where the device's buffer has them, in particles: in the middle of their stretch, where it begins, where it ends
    };
    // What a batch's particles on the device are of: their source — where they are read from, and whose they are — and
    // its number for them.
    struct Kept {
        const Particle* particles = nullptr;
        const Particle* first = nullptr;
        const Particle* last = nullptr;
        scene::Id       id = 0;
        std::uint64_t   version = 0;
        std::uint32_t   count = 0;
        bool            goes = false;
        bool operator==(const Kept& other) const noexcept {
            return particles == other.particles && first == other.first && last == other.last && id == other.id && version == other.version && count == other.count && goes == other.goes;
        }
    };
    [[nodiscard]] static Kept kept_of(const Batch& batch) noexcept;
    struct Placed {
        float         distance = 0;
        std::uint32_t batch = 0, index = 0;
    };
    void order(std::span<const Batch> batches, const scene::View& view, float at, int width, int height);
    mlibs::rhi::Result<void> make_room(std::uint32_t particles);
    mlibs::rhi::MadeOn           device_;
    mlibs::rhi::GraphicsPipeline added_, laid_;
    mlibs::rhi::Sampler          nearest_;
    mlibs::rhi::Buffer           particles_;
    std::uint32_t                room_ = 0;  // particles the buffer holds
    std::vector<Kept>            held_;      // the batches the buffer has, as they were given
    std::vector<Kept>            giving_;    // … will have, once the list `record` last wrote on is submitted
    std::vector<const mesh::Texture*> picturing_;  // … and the pictures that list puts there
    std::vector<Particle>        ordered_;
    std::vector<Run>             runs_;
    std::vector<Placed>          placed_;
    std::vector<mesh::Texture::Seen> wholes_;  // each batch's `whole_of`
    struct Sprite {
        mlibs::rhi::Texture texture;
        mlibs::rhi::Sampler sampler;
        bool                there = false;  // its list was submitted
    };
    std::map<const mesh::Texture*, Sprite> sprites_;
    Stats                        last_;
};

}  // namespace mrender::particle::gpu
