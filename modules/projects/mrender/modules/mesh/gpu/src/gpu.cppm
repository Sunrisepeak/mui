// mrender.mesh.gpu — the mesh pass on a device (the foundation plan's §5.1–§5.3, §5.7: the CPU is the
// reference, the GPU the same contract's other path).
//
//     auto pass = *mrender::mesh::gpu::Pass::make(device);
//     pass.load(assets.meshes);                                        // each mesh's corners, once
//     mlibs::rhi::CommandList list;
//     pass.record(list, scene, extracted, view, assets.materials, colour, depth, options);
//     device.submit(list);                                             // `colour`: rgba8, sRGB, as the reference's
//
// It takes what the reference takes — the scene, what `mrender.scene` extracted for the view, the materials,
// the options — and depends on `mlibs.rhi`'s interface alone: the device is whoever made it (SDL_GPU, WebGPU).
// What it draws is held to the reference by the device suites (a backend's tests), within a tolerance said
// there. What it does not do yet is said in the README.
export module mrender.mesh.gpu;

import std;
export import mrender.mesh;
export import mrender.scene;
export import mlibs.rhi;
import mlibs.math;
export import :mesh_shaders;
export import :ids_shaders;
export import :sky_shaders;
export import :shadow_shaders;
export import :glow_shaders;
export import :velocity_shaders;
export import :resolve_shaders;
export import :open_shaders;
export import :laid_shaders;
export import :behind_shaders;
export import :moved_shaders;
export import :rays_shaders;

export namespace mrender::mesh::gpu {

inline constexpr std::size_t most_lamps = 8;

struct Stats {
    std::uint32_t draws = 0, missing = 0;  // drawn; naming no mesh loaded or no material
    std::uint64_t triangles = 0;
    std::uint32_t lamps = 0, lamps_left_out = 0;  // lit by; past `most_lamps`
    std::uint32_t lamps_sized = 0;                // of those, balls (`scene::Light::radius`): mirrored as balls, their maps cast from their middles
    std::uint32_t casters = 0;                    // drawn into the sun's map
    std::uint32_t traced = 0;                     // things the frame's rays meet (`Pass::cast`); 0: no rays — the shadows are the maps'
    bool          untraced = false;               // trees were given and this device's shaders cannot walk them (WebGL2): the maps'
    std::uint32_t textured = 0;                   // draws whose colour is looked up in a picture
    std::uint32_t lamps_shadowed = 0, lamp_views = 0;  // lamps and spots with a row of the lamps' map; views drawn for them
    // The colour pass's clusters: looked at, and left out — outside the view, or every triangle facing away
    // (`Options::cull_clusters`; no pixel changes) — and the draw calls their runs took.
    std::uint32_t clusters = 0, clusters_outside = 0, clusters_away = 0, runs = 0;
    // The shadow views' clusters (the sun's map and each lamp's views, summed): looked at, left out as outside
    // the view the light sees by, and the draw calls. What faces away from a light is drawn: a map holds both
    // sides of what casts, so only what the view cannot hold is left out, and no texel of a map changes.
    std::uint32_t shadow_clusters = 0, shadow_clusters_outside = 0, shadow_runs = 0;
    std::uint64_t shadow_triangles = 0;
    // Draws of surfaces seen through (`Material::see_through`): laid over the frame in layers, and how many layers
    // were drawn for them; or — with no `Layers` given, or a target that does not hold the light itself — drawn
    // whole, as surfaces that hide all.
    std::uint32_t through = 0, layers = 0, through_whole = 0;
    // 1: the frame was lit by the surroundings' picture (`Options::environment` names one and one is loaded).
    std::uint32_t about = 0;
    // Draws of surfaces that let light through (`Material::transmission`), drawn after what is whole; and how many
    // sizes of the light of what is whole were kept for them (0: none was asked).
    std::uint32_t glass = 0, behind_sizes = 0;
};

// The sun's shadows by a map (the reference traces a ray; a device looks up what the sun saw): two textures of
// `size` × `size` the caller made — `map` r32_float (a colour target, sampled), `depth` d32_float (a depth
// target) — and how far from the eye things are shadowed. Everything of the scene that casts is drawn into it,
// seen by the view or not. Of the first sun only.
//
// Lamps' and spots' shadows are a pair of their own, `lamps_map` (r32_float) and `lamps_depth` (d32_float), each
// 6 × `lamp_size` wide and `lamps` × `lamp_size` high: six views about each of the frame's first `lamps` lamps
// and spots (a spot's only where its cone looks), each texel how far the nearest thing is. Either pair may be
// left out: those lights then shine through things.
struct Shadows {
    mlibs::rhi::Texture map, depth;
    std::uint32_t       size = 2048;
    float               distance = 40;  // from the eye: what the map covers
    float               behind = 200;   // toward the sun from there: how far off a caster may stand
    mlibs::rhi::Texture lamps_map, lamps_depth;
    std::uint32_t       lamp_size = 512, lamps = 4;
    // What stands in the way of the light from everywhere: `Open`'s picture of this frame (r32_float, the
    // target's size). Left out: every place is wholly open.
    mlibs::rhi::Texture open;
};

// The surfaces seen through (`Material::see_through`), on a device: laid over the frame a layer at a time from the
// nearest — each layer, of every pixel's, the nearest one behind the layer before (depth peeling) — each taking
// of the pixel what it hides of what the nearer ones let through: the reference's own order, whatever order they
// are drawn in. The caller's textures, of the frame's size. A pixel with more of them over one another than
// `count` loses the farthest: they show as not there. Needs a pass of light (`Pass::make`'s `light`): shares
// are of light, not of what a display's curve made of it.
struct Layers {
    mlibs::rhi::Texture behind;      // r32_float, a colour target and sampled: how deep what stops the eye is
    mlibs::rhi::Texture deep[2];     // r32_float, colour targets and sampled: how deep the layer laid last is, the two in turn
    mlibs::rhi::Texture depth;       // d32_float: the layers' own depth (the frame's stays what stops the eye's)
    mlibs::rhi::Texture layer;       // rgba16_float, a colour target and sampled: one layer's light, and what it hides
    mlibs::rhi::Texture gathered;    // rgba16_float, a colour target and sampled: the layers' light, and what they hide together
    std::uint32_t       count = 4;
};

class Pass {
public:
    struct Corner;  // a corner as the device takes it
    // The pipeline: the pass's shader, a depth test (`reversed`: the nearest at 1), an rgba8 target. `light`: the
    // target is rgba16_float instead and holds the light before the display's curve — what `Glow` takes.
    // `samples`: the most looks a frame of this pass can take at each pixel, 1 or 4; `record` takes as many as its
    // `Options::samples` says (the reference's), up to that. With four looks each pixel is looked at in four places, on
    // targets the pass keeps, and their mean — with `light` of the light, as the reference's `Targets::light` — goes to
    // the colour given, and the depth given is not written; with one look both are drawn to directly. Surfaces that
    // let light through are tried against each look's depth, from the mean of what is whole behind them; the layers of
    // the surfaces seen through are laid over at one look.
    [[nodiscard]] static mlibs::rhi::Result<Pass> make(mlibs::rhi::Device& device, bool reversed_depth = false, bool light = false, std::uint32_t samples = 1);
    // The most looks a frame of this pass can take: 4, or 1 where it was made so or the device cannot take four.
    [[nodiscard]] std::uint32_t samples() const noexcept { return samples_; }
    Pass(Pass&& other) noexcept;
    Pass& operator=(Pass&& other) noexcept;
    ~Pass();

    // Each mesh's corners as the device takes them (its vertices, each once; a triangle's three where it has no
    // normals and takes its faces'), uploaded and waited for. A mesh of no triangles has no buffer and is not drawn. Called again it replaces
    // what was loaded.
    [[nodiscard]] mlibs::rhi::Result<void> load(std::span<const mlibs::geom::ClusteredMesh* const> meshes);
    // One of them put in another's place, or after the last, recorded on `list` before the frame's passes: a mesh made
    // for the view it is seen by. The others stay, and nothing is waited for.
    [[nodiscard]] mlibs::rhi::Result<void> load(mlibs::rhi::CommandList& list, std::uint32_t which, const mlibs::geom::ClusteredMesh& mesh);
    // One of them let go of: nothing is drawn from its place until another is put there.
    void unload(std::uint32_t which) noexcept;
    // A loaded mesh's corners written over with `mesh`'s — the same triangles moved: a skinned mesh bent for this
    // frame by mrender.mesh's `bend`, a mesh morphed by its `morph`, or one morphed and then bent — recorded on
    // `list` (before the frame's passes on it, so every pass of the frame, its shadows' too, draws the moved one),
    // its clusters' bounds with them. The corners it had are kept for the next velocity (each corner from where it
    // was: what joints or weights moved moves on the screen), so a mesh is given once a frame. Nothing is waited
    // for and, after the first, nothing allocated. Refused where the mesh was not loaded or its vertices or triangles
    // are not as many as those loaded.
    [[nodiscard]] mlibs::rhi::Result<void> bend(mlibs::rhi::CommandList& list, std::uint32_t which, const mlibs::geom::ClusteredMesh& mesh);
    // A mesh loaded with its targets or its joints, moved for this frame by the device itself: its targets at
    // `weights`, then its joints by `skin` (none: morphed alone) — what mrender.mesh's `morph` and `bend` make, from what
    // `load` gave once, so the weights and the matrices are all that crosses. Recorded on `list` as `bend` is, and the
    // corners it had kept as `bend` keeps them. Its clusters' bounds hold it wherever the pose takes it, a little wide;
    // none of a moved mesh is left out for facing away. A device without compute passes (WebGL2) and a mesh without
    // normals of its own: made by `morph` and `bend` here and given whole. Refused: a mesh with nothing that moves it.
    [[nodiscard]] mlibs::rhi::Result<void> pose(mlibs::rhi::CommandList& list, std::uint32_t which, std::span<const float> weights, std::span<const mlibs::math::Mat4> skin = {});
    // A mesh's tree and triangles, as the reference is given them (`Assets::trees`, mlibs.geom's `bvh_of`): a frame
    // whose options have `shadows` or `reflection_rays` is then shadowed and mirrored by rays through every thing
    // whose mesh has one — the reference's rules (`BallRays`) and numbers — where the device's fragment shaders read
    // storage buffers; elsewhere by the maps as before (`Stats::untraced`). What does not move is given once; a mesh
    // bent or morphed is given again each instant, its tree made anew. `load` and `unload` of the mesh forget it.
    // Refused: a tree deeper than the shader's walk goes (31).
    [[nodiscard]] mlibs::rhi::Result<void> cast(std::uint32_t which, const mlibs::geom::Bvh& tree, const mlibs::geom::ClusteredMesh& mesh);
    // The pictures materials name (`Material::texture`), as the device takes them: each one's sizes laid on one
    // sheet of light (rgba16_float), which the shader reads as the reference reads its own — between four texels,
    // between two sizes. Called again it replaces what was loaded. A mesh with no texture coordinates is plain.
    [[nodiscard]] mlibs::rhi::Result<void> load_textures(std::span<const Texture* const> textures);
    // The surroundings as a picture of light (`Environment::picture`), as the device takes them: every square of
    // a `Surroundings` — the picture, it at each roughness, what falls on a matt surface, the shares — on one
    // sheet of light (rgba16_float), each with a texel about it that is the texel across its edge, so that the
    // shader's one read between four texels is the reference's lookup. The numbers are the reference's own: the
    // device gathers nothing. A frame whose options name a picture is lit by the one loaded here (taken to be
    // the one named); with none loaded it is drawn as with no picture (`Stats::about` says which). Called again
    // it replaces what was loaded; nothing: none is loaded. The shader that reads it is made at the first call:
    // a program that never calls this carries none of it.
    [[nodiscard]] mlibs::rhi::Result<void> load_surroundings(const Surroundings* surroundings);
    // The frame, recorded: one pass on `colour` (rgba8_unorm, or rgba16_float for a pass of light; a colour target) and `depth` (d32_float, a depth
    // target) of `width` × `height`, cleared to the background; where there is fog the background is drawn
    // through it first, each pixel along its own ray — the sky that clears upward, as the reference has it.
    // `options.samples` 4 on a pass that takes four: four looks a pixel; else one.
    void record(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, std::span<const Material> materials,
                mlibs::rhi::Texture colour, mlibs::rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options = {}, const Shadows* shadows = nullptr,
                const Layers* layers = nullptr);
    // The materials, for the passes that take none (who drew each pixel, the surface, the velocity): where one is
    // seen from both sides or cut out by its picture (`Material::two_sided`, `cutout`) those passes leave out the
    // very pixels the colour pass leaves out. Kept until called again; without it every surface is whole and of
    // one side there. (`record` takes its own, for the colour and for the shadows it draws.)
    void use(std::span<const Material> materials) {
        materials_.assign(materials.begin(), materials.end());
        static_cast<void>(keep_more(materials_));
    }
    // Who drew each pixel, recorded: a pass of its own on `ids` (r32_uint, a colour target) and `depth` — for
    // every pixel the place of its draw in `extracted.draws` and one more; 0 where nothing is. What an agent
    // asks of a pixel of the device's picture (`who`), with nothing of the CPU's drawn.
    void record_ids(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture ids, mlibs::rhi::Texture depth,
                    std::uint32_t width, std::uint32_t height);
    // How deep what stops the eye is at each pixel, as a picture to read back: a pass on `deep` (r32_float, a colour
    // target) and `depth` — the pass's own depth as the projection gives it (0 … 1: the reference's
    // `Targets::depth`), the far end (1, or 0 for a reversed depth) where nothing is. What a viewport's grid is
    // hidden by, read where the device's picture is drawn.
    void record_depth(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture deep, mlibs::rhi::Texture depth,
                      std::uint32_t width, std::uint32_t height);
    // Which thing is at each pixel, for the resolve over time: a pass on `who` (r32_float, a colour target that
    // can be sampled) — the instance's own id (its low 24 bits, and one more; 0 where nothing is), which is the
    // same from frame to frame where a draw's place is not. Sampled where `options.jitter` says.
    void record_who(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture who, mlibs::rhi::Texture depth,
                    std::uint32_t width, std::uint32_t height, const Options& options = {});
    // How far each pixel's point of the surface moved on the screen since the last frame recorded here: a pass
    // on `velocity` (rgba16_float: x right, y down, in pixels) — and the pass remembers where everything is, for
    // the next. What stood still under a still view says exactly 0; the jitter is not a movement.
    void record_velocity(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture velocity,
                         mlibs::rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options = {});
    // Both of them — `record_velocity`'s picture and `record_who`'s — in one drawing of the scene where the
    // device has two colour targets a pass (Caps::max_color_targets), and as the two passes where it has one:
    // the same pictures either way.
    void record_velocity_and_who(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture velocity,
                                 mlibs::rhi::Texture who, mlibs::rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options = {});
    // The surface at each pixel, for `Open`: a pass on `surface` (rgba16_float, a colour target that can be
    // sampled) — which way it faces and how far from the eye it is (to 250; further is as nothing there).
    void record_surface(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture surface,
                        mlibs::rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options = {});
    // After a cut: nothing is remembered, and the next frame's velocity is 0.
    void forget() noexcept { remembered_ = false; }
    [[nodiscard]] const Stats& last() const noexcept { return last_; }
    // The formats the pass's shader was compiled to by this build: what a device is opened with.
    [[nodiscard]] static mlibs::rhi::ShaderFormats shader_formats() noexcept;

private:
    Pass() = default;
    void release() noexcept;
    void drop_meshes() noexcept;
    void velocity_pass(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture velocity,
                       mlibs::rhi::Texture who, mlibs::rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options,
                       mlibs::rhi::GraphicsPipeline pipeline);
    // Which draws a pass of no colour draws: all that stop the eye; those of them that let no light through; or
    // the solids that let light through (their faces turned away kept: the pipeline chooses).
    enum class Which : std::uint8_t { all, whole, solids };
    void who_pass(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, mlibs::rhi::Texture target, mlibs::rhi::Texture depth,
                  std::uint32_t width, std::uint32_t height, mlibs::rhi::GraphicsPipeline pipeline, bool by_instance, mlibs::math::Vec2 jitter, Which which = Which::all,
                  float cleared = 0);
    // What moves a mesh (its targets, its joints), as `load` found it.
    struct Moves {
        mlibs::rhi::Buffer rest, targets, shares, pose;  // on the device; none: moved by `morph` and `bend`
        std::uint32_t      count = 0, per_move = 3, joints = 0;  // targets; floats a corner of each; the most joints a pose may give
        bool               normals = false, tangents = false;    // the targets move them
        // How far the clusters go: as they are at rest, how far each target takes each at a weight of 1, and the
        // joints that hold each (`first` … the next one's); a cluster whose shares are not 1 together is anywhere.
        std::vector<mlibs::geom::Cluster> clusters;
        std::vector<float>                reach;
        std::vector<std::uint16_t>        held;
        std::vector<std::uint32_t>        first;
        std::vector<bool>                 anywhere;
        std::unique_ptr<mlibs::geom::ClusteredMesh> mesh, morphed, bent;  // where it is moved here: at rest, and room for it moved
    };
    struct Loaded {
        mlibs::rhi::Buffer corners;         // its vertices, each once; a triangle's three where they are not shared
        mlibs::rhi::Buffer indices;         // its triangles' corners, three each
        bool               wide = false;    // … in 32 bits
        bool               shared = false;  // triangles that meet at a vertex share its corner
        std::uint32_t      vertices = 0;    // the mesh's
        std::uint32_t      count = 0;       // its indices
        std::array<bool, 2> placed{};       // it has texture coordinates: its first set, its second
        std::vector<mlibs::geom::Cluster> clusters;  // each a run of the indices: three a triangle from 3 × its first triangle
        mlibs::rhi::Buffer before;        // a moved mesh's: its corners as the frame before had them (`bend` writes the two in turn)
        bool               bent = false;  // given new corners since the last velocity
        std::unique_ptr<Moves> moves;     // none: nothing moves it but what `bend` is given
    };
    mlibs::rhi::MadeOn           device_;
    // What lays the surfaces seen through — a layer of them; how deep what stops the eye is; a layer under those before
    // it; all over the frame —, each made the first time a frame lays any: a driver takes half a second over a layer's,
    // seconds over the one with rays. `layers_made`: those a frame asks, with rays (`traced`) or the surroundings'
    // picture (`pictured`); false where one could not be made, and the surfaces are drawn whole (`through_whole`).
    mlibs::rhi::GraphicsPipeline through_pipeline_, deep_pipeline_, under_pipeline_, laid_pipeline_;
    bool                         layers_unable_ = false;
    [[nodiscard]] bool layers_made(bool traced, bool pictured);
    mlibs::rhi::GraphicsPipeline again_pipeline_;  // the resolved light onto four looks again, for what lets light through
    // What draws a frame's colour: at one look, and at four where the pass takes four (else none).
    using Looked = std::array<mlibs::rhi::GraphicsPipeline, 2>;
    // `desc` at one look, and at `most` looks where that is more.
    [[nodiscard]] static mlibs::rhi::Result<Looked> looked(mlibs::rhi::Device& device, mlibs::rhi::GraphicsPipelineDesc desc, std::uint32_t most);
    static void destroy(mlibs::rhi::Device& device, Looked& held) noexcept;
    Looked                       pipeline_, sky_pipeline_;
    // The pass's own pipelines (the plain one, and the one that reads the surroundings' picture) are each made the first
    // time a frame draws with it — a driver takes two thirds of a second over one, and a frame drawn by rays draws with
    // neither. False where one could not be made: the frame is the background, every draw told as missing.
    bool                         drawing_unable_ = false;
    [[nodiscard]] bool made_for(Looked& held, const mlibs::rhi::ShaderDesc& fragment, const char* label);
    mlibs::rhi::GraphicsPipeline shadow_pipeline_, lamp_shadow_pipeline_;
    // A pass's pipeline, made the first time something asks for that pass (and tried once: empty where it could not be
    // made). A program that never asks for one makes none, and a page that has no call of it carries none of its shader.
    struct Asked {
        mlibs::rhi::GraphicsPipeline pipeline;
        bool                         tried = false;
    };
    Asked                                      ids_, who_, velocity_, velocity_who_, surface_, depth_;  // each by the call of its name: `record_ids` …
    [[nodiscard]] mlibs::rhi::GraphicsPipeline made_once(Asked& asked, const mlibs::rhi::GraphicsPipelineDesc& desc);
    [[nodiscard]] mlibs::rhi::GraphicsPipeline surface_made();
    mlibs::rhi::Sampler          nearest_;
    mlibs::rhi::Sampler          pictures_;  // a material's picture: between texels and between levels, repeating
    mlibs::rhi::Texture          no_shadow_;  // a texel, for the map's place when there is no map
    mlibs::rhi::Texture          shares_;     // mrender.mesh's `share_table`: what `kept` asks
    bool                         sheen_kept_ = false;  // `sheen_table` with it
    void keep_shares(mlibs::rhi::CommandList& list, bool sheen);
    mlibs::rhi::Sampler          share_between_;
    Looked                       about_sky_;  // behind everything, the surroundings' picture (made with the first picture loaded)
    mlibs::rhi::Buffer           cover_;  // three corners over the picture: what the sky is drawn with
    std::vector<Loaded>          meshes_;
    std::vector<Corner>          bent_;  // a bent mesh's corners, as `bend` lays them out
    mlibs::rhi::ComputePipeline  mover_;  // `pose`'s; made with the first mesh it can move
    std::vector<std::uint32_t>   pose_;   // a pose's words, as the device takes them
    std::vector<mlibs::math::Vec3> room_;
    struct Sheet {
        mlibs::rhi::Texture texture;
        float               width = 0, height = 0, sizes = 0;  // its finest size; how many sizes (the texture's levels)
        mlibs::rhi::Sampler through;  // `pictures_`, or the one of `edged_` its edges ask
        float               across = 0, down = 0;  // its edges (`Edge`: 0 repeats, 1 mirrors, 2 stops)
    };
    // The materials' other pictures — a clear coat's three, a sheen's colour, a drawn-out way, a film's two — on one
    // sheet, so that a device of 16 samplers (WebGL2) reads them all by one: each picture's sizes on a tile of its
    // own, the finest at its corner and the others in a column beside it, each with a texel about it read past the
    // picture's edges as its own sampler reads them. Made when the materials and the textures are both given.
    struct More {
        Asked                        tiled;
        mlibs::rhi::Texture          sheet;
        float                        width = 0, height = 0;
        // A texture's tile, or none (all 0): where its finest size's first texel (the one about it) is, its width
        // and height; how many sizes, its edges across and down.
        std::vector<std::array<float, 8>> tiles;
        std::vector<bool>                 wanted;  // which textures it was made for
    };
    // Which loaded textures `materials` name for their other pictures.
    // Into `wanted` (kept between frames: a frame that asks again allocates nothing).
    void wanted_more(std::span<const Material> materials, std::vector<bool>& wanted) const;
    std::vector<bool> asked_more_;  // this frame's answer, to hold to `more_.wanted`
    More                         more_;
    // (Re)makes the sheet of `materials`' other pictures: whether it holds them all. `record` makes it again
    // where its materials name a loaded picture the sheet has not.
    bool keep_more(std::span<const Material> materials);
    // A sampler for each pair of edges but repeating both ways (`pictures_`): made when a picture first asks it.
    std::array<mlibs::rhi::Sampler, 9> edged_{};
    std::vector<Sheet>           textures_;
    std::vector<Material>        materials_;  // what `use` was given
    // The surroundings' picture: the pass's two pipelines with the shader that reads it, the sheet, a sampler
    // between texels held at the sheet's rim, and what the shader is told of where each square lies.
    // `shader`, here and below: set by the call that loads one, and all a frame draws with, so that a program that makes no
    // such call does not carry it (its text is a third of a page's bytes: tests/size/yard).
    struct About {
        const mlibs::rhi::ShaderDesc* shader = nullptr;
        Looked                       pipeline;
        mlibs::rhi::GraphicsPipeline through;
        mlibs::rhi::Texture          sheet;
        mlibs::rhi::Sampler          between;
        std::array<float, 4 * 19>    said{};
    };
    About                        about_;
    // The light of what is whole at every size, for the surfaces that let light through: one square a size on one
    // sheet (the finest at its corner, the others in a column beside it), the frame's light copied whole and each
    // next size made into `scratch` and copied to its square; made when a frame first has such a surface, again
    // when its size changes.
    struct Behind {
        mlibs::rhi::GraphicsPipeline drawn, halved;
        mlibs::rhi::Texture          sheet, scratch;
        std::uint32_t                width = 0, height = 0;  // the frame's
        // Where a solid lets light through: how far what is whole is, the solids' far sides (ids.slang's
        // `surface_fs`, `solid_fs`), and the depth they are drawn with; the frame's size.
        Asked                        solid;
        mlibs::rhi::Texture          whole, far_sides, depth;
        std::uint32_t                solid_width = 0, solid_height = 0;
    };
    Behind                       behind_;
    // Rays (`cast`): what is packed of each mesh's tree and triangles, and where it lies in the buffers.
    struct Cast {
        std::vector<std::array<std::uint32_t, 4>> nodes, triangles;  // two a node; three a triangle
        std::vector<std::array<float, 4>>         corners;           // nine a triangle: what its corners say
        std::uint32_t node_at = 0, node_room = 0, triangle_at = 0, triangle_room = 0;
        bool          here = false, changed = false;
    };
    struct Rays {
        const mlibs::rhi::ShaderDesc* shader = nullptr;
        Looked                       pipeline;
        mlibs::rhi::GraphicsPipeline ahead;  // depth alone, before it, at one look: what is hidden is not shaded
        mlibs::rhi::GraphicsPipeline through;
        bool                         unable = false;
        std::vector<Cast>            meshes;
        mlibs::rhi::Buffer           nodes, triangles, corners, things;
        std::uint32_t                node_room = 0, triangle_room = 0, thing_room = 0;
        std::vector<std::array<std::uint32_t, 4>> said;  // a frame's things, ten a thing
    };
    Rays                         rays_;
    // The frame's things, and what changed of the trees, recorded on `list`: how many things its rays meet.
    std::uint32_t keep_rays(mlibs::rhi::CommandList& list, const scene::Scene& scene, std::span<const Material> materials);
    // The sheet for a frame of `width` × `height`, the frame's light copied onto it and each size made: how many
    // sizes, each one's square in `squares` (where its first texel is, its width and height); 0 where a device
    // could not make it.
    std::uint32_t keep_behind(mlibs::rhi::CommandList& list, mlibs::rhi::Texture colour, std::uint32_t width, std::uint32_t height, std::span<std::array<float, 4>, 16> squares);
    // How far what is whole is and the solids' far sides, for a frame of `width` × `height`: whether they were drawn.
    bool keep_solids(mlibs::rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, std::uint32_t width, std::uint32_t height, mlibs::math::Vec2 jitter);
    // A draw's base picture where its material cuts the surface out by it: none for a material that is whole.
    [[nodiscard]] const Sheet* cover_of(const Material& material, std::uint32_t mesh) const noexcept;
    // The buffers of a mesh's corners made, and what they hold recorded on `list`.
    mlibs::rhi::Result<void> put(mlibs::rhi::CommandList& list, Loaded& into, const mlibs::geom::ClusteredMesh& mesh);
    void drop(const Loaded& mesh) noexcept;
    // The targets the pass looks at four places of a pixel on, as large as the colour it is given: made again when that
    // is another size. False where the device could not make them.
    bool looks(std::uint32_t width, std::uint32_t height);
    bool                         reversed_ = false, light_ = false;
    std::uint32_t                samples_ = 1;
    mlibs::rhi::Texture          many_colour_, many_depth_, many_kept_;
    std::uint32_t                many_width_ = 0, many_height_ = 0;
    std::vector<Id>              before_ids_;    // the scene's instances a frame ago, in id order
    std::vector<mlibs::math::Mat4> before_world_;
    mlibs::math::Mat4            before_clip_;
    bool                         remembered_ = false;
    Stats                        last_;
    struct Run {
        std::uint32_t first = 0, count = 0;  // corners
    };
    std::vector<Run>             runs_;  // a draw's, kept between draws
    void draw_runs(mlibs::rhi::CommandList& list, const Loaded& loaded) const;
    // What moves a mesh, made ready; its corners turned over for the next ones, the last kept for the velocity.
    [[nodiscard]] mlibs::rhi::Result<void> ready_to_move(mlibs::rhi::CommandList& list, Loaded& loaded, const mlibs::geom::ClusteredMesh& mesh, std::span<const Corner> corners);
    [[nodiscard]] mlibs::rhi::Result<void> turn_over(Loaded& loaded);
    bool shadow_runs_for(const Loaded& loaded, const mlibs::math::Mat4& world, const mlibs::geom::Frustum& sees, bool cull);
    void runs_for(const Loaded& loaded, const mlibs::math::Mat4& world, const std::optional<mlibs::math::Mat4>& back, const mlibs::geom::Frustum& frustum, mlibs::math::Vec3 eye,
                  bool cull, bool counted);
};

// The frame as shown, on a device (the reference: `mrender::mesh::Glow`): the light a pass of light drew, developed —
// what of it is brighter than the display spread about it, the vignette, the grade, the grain, the tone and the
// display's curve (`Develop`). Six passes between two pictures of the caller's for a spread (a lens's three: eighteen and
// a sum this keeps) and one onto `colour`.
class Glow {
public:
    [[nodiscard]] static mlibs::rhi::Result<Glow> make(mlibs::rhi::Device& device);
    Glow(Glow&& other) noexcept;
    Glow& operator=(Glow&& other) noexcept;
    ~Glow();
    // `light`, `one`, `other`: rgba16_float, colour targets that can be sampled, `width` × `height` (`one` and
    // `other` are working space); `colour`: rgba8_unorm, a colour target. With nothing asked: the light through the curve.
    void record(mlibs::rhi::CommandList& list, mlibs::rhi::Texture light, mlibs::rhi::Texture one, mlibs::rhi::Texture other, mlibs::rhi::Texture colour, std::uint32_t width, std::uint32_t height,
                const Develop& how);

private:
    Glow() = default;
    void release() noexcept;
    mlibs::rhi::Device*          device_ = nullptr;
    mlibs::rhi::GraphicsPipeline spread_, shown_, gathered_;
    mlibs::rhi::Sampler          nearest_;
    mlibs::rhi::Buffer           cover_;
    mlibs::rhi::Texture          lens_;  // the sum of a lens's three spreads, made at the first that asks
    std::uint32_t                lens_width_ = 0, lens_height_ = 0;
};

// Frames gathered over time, on a device (the reference: `mrender::mesh::Temporal`): each frame drawn with
// `Options::jitter = jitter_of(n)`, its light, `record_velocity`'s and `record_who`'s pictures, and the last
// frame's result and who — kept from frame to frame (the render graph's `history`).
class Temporal {
public:
    [[nodiscard]] static mlibs::rhi::Result<Temporal> make(mlibs::rhi::Device& device);
    Temporal(Temporal&& other) noexcept;
    Temporal& operator=(Temporal&& other) noexcept;
    ~Temporal();
    // One pass onto `gathered` (rgba16_float: the light, and in its fourth part how many frames are gathered at
    // the pixel). `begun`: there is a last result — `gathered_before` and `who_before` hold the last frame's
    // (a history's `past` of 1); without it they are not read and the result is the frame's own.
    void record(mlibs::rhi::CommandList& list, mlibs::rhi::Texture light, mlibs::rhi::Texture velocity, mlibs::rhi::Texture who, mlibs::rhi::Texture who_before, mlibs::rhi::Texture gathered_before,
                mlibs::rhi::Texture gathered, std::uint32_t width, std::uint32_t height, bool begun, float least = 0.06f);

private:
    Temporal() = default;
    void release() noexcept;
    mlibs::rhi::Device*          device_ = nullptr;
    mlibs::rhi::GraphicsPipeline pipeline_;
    mlibs::rhi::Sampler          nearest_;
    mlibs::rhi::Buffer           cover_;
};

// How open each pixel's place is to the light from everywhere, on a device (the reference: `Options::
// occlusion_rays`, rays through the scene): rays about the surface's normal stepped through the picture
// `Pass::record_surface` drew. It knows what the eye sees and no more: what is behind a thing or off the
// picture shuts nothing.
class Open {
public:
    [[nodiscard]] static mlibs::rhi::Result<Open> make(mlibs::rhi::Device& device);
    Open(Open&& other) noexcept;
    Open& operator=(Open&& other) noexcept;
    ~Open();
    // One pass onto `open` (r32_float, a colour target that can be sampled; hand it to the mesh pass as
    // `Shadows::open`): `options.occlusion_rays` rays a pixel (32 at the most) of `steps` steps each, as far as
    // `options.occlusion_reach`; the same picture each time for a seed.
    void record(mlibs::rhi::CommandList& list, const scene::View& view, mlibs::rhi::Texture surface, mlibs::rhi::Texture open, std::uint32_t width, std::uint32_t height,
                const Options& options, std::uint32_t steps = 12);

private:
    Open() = default;
    void release() noexcept;
    mlibs::rhi::Device*          device_ = nullptr;
    mlibs::rhi::GraphicsPipeline pipeline_;
    mlibs::rhi::Sampler          nearest_;
    mlibs::rhi::Buffer           cover_;
};

// The draw a pixel of an ids picture names (`pixels`: what the device read back of it, four bytes a pixel, the
// least first): its place in the frame's draws, or `none`.
[[nodiscard]] std::uint32_t who(std::span<const std::byte> pixels, std::uint32_t width, std::uint32_t x, std::uint32_t y) noexcept;

// A picture (`mrender.mesh`'s `Texture`) on a device, the one way every pass puts one there: each of its sizes a
// level (the finest the first), rgba16_float — its light times its cover, and its cover — written on `list`.
// Read between texels and between sizes, it is what `Texture::seen_at` sums before it parts the light from the
// cover. A picture kept as blocks the device samples (`Texture::packed`, of a picture with no cover) goes as its
// blocks instead, an eighth of the bytes: read, the same light (the transcoder's, within its loss). The texture
// is the caller's to destroy. `into`: one made here before for this picture, written again (the list it was written
// on never reached the device); none: one is made.
[[nodiscard]] mlibs::rhi::Result<mlibs::rhi::Texture> picture_on(mlibs::rhi::Device& device, mlibs::rhi::CommandList& list, const Texture& picture,
                                                                  std::string_view label = "mrender.mesh.picture", mlibs::rhi::Texture into = {});
// The blocks a device samples, the one a picture packed for devices is best kept as there (mrender.asset's
// `Options::blocks`): BC7, else ASTC 4 × 4, else ETC2 — or none.
[[nodiscard]] Blocks blocks_of(const mlibs::rhi::Caps& caps) noexcept;
// The format a picture goes to a device as (`picture_on`): its blocks', where the device samples them; else
// rgba16_float.
[[nodiscard]] mlibs::rhi::Format format_of(const mlibs::rhi::Caps& caps, const Texture& picture) noexcept;
// How a picture is read: linear between texels and sizes, past its edges as it says (`Texture::across`, `down`).
[[nodiscard]] mlibs::rhi::SamplerDesc sampler_of(const Texture& picture) noexcept;

}  // namespace mrender::mesh::gpu
