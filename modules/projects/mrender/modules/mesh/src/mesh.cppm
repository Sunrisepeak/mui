// mrender.mesh — meshes drawn: the CPU reference (the foundation plan's §5.1–§5.3, M6.3; D-164, D-184).
//
//     mesh::Pass pass;
//     mesh::Targets frame;
//     frame.resize(640, 360);
//     scene::extract(world, view, seen);
//     pass.draw(world, seen, view, {.meshes = meshes, .materials = materials}, frame);
//     const auto who = mesh::at(frame, 320, 180);   // the instance, cluster and triangle at a pixel
//
// One pass over what the scene extracted writes, for each pixel, the colour, the depth, the surface's normal,
// how far it moved since the last frame, and who drew it. Triangles are clipped to the view, their corners snapped
// to 1/256 of a pixel and filled by the top-left rule, so two triangles that share an edge share no pixel and
// leave none between them; every number is IEEE arithmetic in a fixed order — the same bits on every machine.
// It is the reference a GPU path of the same contract is compared with, and what an agent or a test with no GPU
// looks at.
export module mrender.mesh;

import std;
export import mrender.scene;
export import :shapes;

export namespace mrender::mesh {

using mlibs::math::Mat4;
using mlibs::math::Vec2;
using mlibs::math::Vec3;
using mrender::scene::Id;

// How a picture is laid over a surface: which of the mesh's sets of texture coordinates it goes by (glTF's
// texCoord: a shade picture over a whole building by the second while its colour repeats by the first), moved,
// turned and scaled before the picture is asked (glTF's KHR_texture_transform — a sheet of several pictures cut by
// offset and scale, a label turned). Two rows: the place across the picture and the place down it, each of
// (u, v, 1) of that set.
struct Placing {
    Vec3 across{1, 0, 0}, down{0, 1, 0};
    std::uint8_t set = 0;  // 0: the mesh's `uvs`; 1: its `second_uvs`
    [[nodiscard]] constexpr Vec2 of(Vec2 uv) const noexcept { return {across.x * uv.x + across.y * uv.y + across.z, down.x * uv.x + down.y * uv.y + down.z}; }
    // How far the place in the picture moves as the set's coordinates move by `difference` (the rows without
    // their last number).
    [[nodiscard]] constexpr Vec2 moved(Vec2 difference) const noexcept { return {across.x * difference.x + across.y * difference.y, down.x * difference.x + down.y * difference.y}; }
    [[nodiscard]] constexpr bool plain() const noexcept { return set == 0 && across.x == 1 && across.y == 0 && across.z == 0 && down.x == 0 && down.y == 1 && down.z == 0; }
    // Scaled, then turned by `turn` radians (counter-clockwise as the picture is looked at), then moved: the
    // format's order. The same bits everywhere (`mlibs.math`'s sin and cos).
    [[nodiscard]] static Placing made(Vec2 offset, float turn, Vec2 scale, std::uint8_t set = 0) noexcept;
};
// How each of a surface's pictures is laid over it.
struct Placings {
    Placing base, surface, normal, glow, shade, clearness, thick, coat, coat_rough, coat_normal, sheen, anisotropy, film, film_thick;
    [[nodiscard]] static constexpr Placings all(Placing placing) noexcept {
        return {placing, placing, placing, placing, placing, placing, placing, placing, placing, placing, placing, placing, placing, placing};
    }
};
// A surface, as data. The reference's shading is the least that shows a form: what a light gives a matt surface,
// and what it gives off itself. (The full model — roughness, metal, textures — is the material interface's,
// with the GPU path.)
// A surface. `roughness` 1 and `metallic` 0 (what a material says when it says neither) is matt: light from a
// lamp by how squarely it falls, nothing mirrored. Smoother, or metal: a highlight as well — the microfacet
// model every engine draws with (GGX's spread, Smith's shadowing as Schlick wrote it, Schlick's Fresnel), from
// +, ×, ÷ and a square root alone, so its bits are the same everywhere. A metal has no colour of its own but
// its highlight's.
struct Material {
    Vec3  base{0.8f, 0.8f, 0.8f};  // linear; times the mesh's colour at each corner where it has them (`Mesh::colours`, whose fourth multiplies `opacity`)
    Vec3  emissive;
    float roughness = 1;  // 1 matt … 0 a mirror (held to 0.04 at least: a point of light has no size)
    float metallic = 0;   // 0 … 1
    std::uint32_t texture = 0xffffffffu;  // none, or which of `Assets::textures` its base colour is multiplied by
    // The surface's other pictures (glTF's set): each none, or one of `Assets::textures`, each laid as its own
    // placing says. The first, the second and the fourth are numbers and not colours (`Coding::plain`).
    std::uint32_t surface = 0xffffffffu;  // its green multiplies `roughness`, its blue `metallic`
    std::uint32_t normal = 0xffffffffu;   // which way the surface faces about its own normal: red along the picture, green up it, blue out (each × 2 − 1)
    std::uint32_t glow = 0xffffffffu;     // a colour: multiplies `emissive`
    std::uint32_t shade = 0xffffffffu;    // its red is the share of the light from everywhere that reaches the surface (often the same picture as `surface`)
    float normal_scale = 1;    // the normal picture's red and green by this much
    float shade_strength = 1;  // 0: the shade picture says nothing … 1: all it says
    // How much of what is behind it the surface hides: 1 all of it. The base colour's picture may say so too, a
    // texel at a time (its fourth byte, `Texture::cover`), and the two multiply.
    float opacity = 1;
    // Above 0: where the surface hides less than this, it is not there — a leaf's outline, the holes of a fence,
    // cut out of two triangles by a picture. Not in the colour, not in who drew the pixel, not in the shadow it
    // casts, not for a ray. At 0 the surface is whole whatever `opacity` says.
    float cutout = 0;
    // Seen from behind too — a leaf, a sheet of cloth, a pane — its normal there turned to face the eye. Without
    // it a face turned away is not drawn (a closed thing's far side never shows).
    bool two_sided = false;
    // It lets what is behind it show, by the share it does not hide (1 − `opacity` × its picture's cover): a pane
    // of glass, a label on it, smoke on a card. Such surfaces are laid over the frame after everything whole, each
    // pixel's from the farthest to the nearest whatever order they were drawn in, and each keeps its name and its
    // share of the pixel (`Targets::through`). The pixel's depth, normal, velocity and `ids` stay those of what
    // stops the eye behind them. It hides nothing from a light: it casts no shadow.
    bool see_through = false;
    // No light changes it: it sends its own colour (times its picture) and what it gives off, whatever falls on
    // it and wherever it is looked at from — a sign, a screen's picture, a drawing (glTF's KHR_materials_unlit).
    // Fog is still between it and the eye; a ray that meets it goes no further.
    bool unlit = false;
    // How much of the light that goes into the surface goes on through it rather than being scattered back (glTF's
    // KHR_materials_transmission): glass, a soap film, a lamp's shade. What is behind it is seen through it, tinted
    // by its colour and blurred by its roughness; what it mirrors is as it was. A metal lets nothing through. Unlike
    // `see_through` it hides what is behind it from nothing: it is drawn whole, and what shows through is light.
    float transmission = 0;
    // Its inside (KHR_materials_volume): how thick it is, in the mesh's own units — 0 a thin wall, light going
    // straight through; more, a solid that bends what is seen through it as `ior` says — and what white light
    // becomes having gone `attenuation_distance` through it (Beer's law: the colour to the power of the distance
    // gone over that one).
    float thickness = 0;
    Vec3  attenuation{1, 1, 1};
    float attenuation_distance = std::numeric_limits<float>::infinity();
    float ior = 1.5f;  // its index of refraction (KHR_materials_ior; glTF's 1.5 where none is said)
    // Pictures of those, numbers not colours (`Coding::plain`), each none or one of `Assets::textures`: the red of
    // one multiplies `transmission`, the green of the other `thickness`.
    std::uint32_t clearness = 0xffffffffu;
    std::uint32_t thick = 0xffffffffu;
    // What a surface that is not metal mirrors (KHR_materials_specular, with `ior`): head on ((ior − 1) / (ior + 1))²
    // times `specular_colour` (each held to 1), all of it times `specular`, and at a glancing look `specular` of
    // the light — so 1 and white at an index of 1.5 are the 4% and all of it as before. A metal mirrors its colour
    // head on and all of the light at a glance, whatever these say.
    float specular = 1;
    Vec3  specular_colour{1, 1, 1};
    // A clear coat over the surface (KHR_materials_clearcoat): a layer `clearcoat` thick in effect (0 none … 1),
    // `clearcoat_roughness` rough, mirroring 4% head on and all at a glance by its own normal — the surface's own
    // before its normal picture, or its own picture's (`coat_normal`) — and taking what it mirrors from what comes
    // up from below it; what the surface gives off is not under it. Pictures, numbers (`Coding::plain`): the red
    // of `coat` multiplies `clearcoat`, the green of `coat_rough` `clearcoat_roughness`.
    float clearcoat = 0, clearcoat_roughness = 0;
    std::uint32_t coat = 0xffffffffu;
    std::uint32_t coat_rough = 0xffffffffu;
    std::uint32_t coat_normal = 0xffffffffu;
    float coat_normal_scale = 1;
    // A sheen (KHR_materials_sheen): the soft light at a cloth's or a peach's rim — fibres that send back light
    // grazing them (Charlie's distribution and visibility), `sheen` its colour (black: none), as rough as
    // `sheen_roughness`; what the surface under it sends is less by what the sheen takes of an even light
    // (`sheen_share`). Its picture is a colour (`Coding::colour`) multiplying `sheen`.
    Vec3  sheen{0, 0, 0};
    float sheen_roughness = 0;
    std::uint32_t sheen_picture = 0xffffffffu;
    // A highlight drawn out along a way in the surface (KHR_materials_anisotropy): brushed metal, a record's
    // grooves, hair. `anisotropy` (0 … 1) is how far the roughness along that way goes toward 1; the way is the
    // mesh's tangent turned `anisotropy_rotation` radians toward its other way. Its picture (`Coding::plain`): red
    // and green the way in the tangent's frame (each × 2 − 1), turned as well; blue multiplies `anisotropy`.
    float anisotropy = 0, anisotropy_rotation = 0;
    std::uint32_t anisotropy_picture = 0xffffffffu;
    // A thin film over it (KHR_materials_iridescence): a soap bubble, oil on water, a beetle — what it mirrors
    // coloured by the film's light meeting itself (Belcour and Barla 2017), `iridescence` of it (0 … 1), the film's
    // index `film_ior`, as thick as `film_thickness` nanometres; pictures (`Coding::plain`): the red of `film`
    // multiplies `iridescence`, the green of `film_thick` goes from `film_thinnest` to `film_thickness`.
    float iridescence = 0, film_ior = 1.3f, film_thinnest = 100, film_thickness = 400;
    std::uint32_t film = 0xffffffffu;
    std::uint32_t film_thick = 0xffffffffu;
    Placings placing;  // how each picture of the surface is laid over it
    [[nodiscard]] constexpr bool matt() const noexcept { return roughness >= 1 && metallic <= 0 && !(clearcoat > 0) && !(sheen.x > 0 || sheen.y > 0 || sheen.z > 0); }
};
// What a material mirrors head on, a channel, and of the light at a glancing look (Schlick's two ends; the
// `specular`, `specular_colour` and `ior` of a surface that is not metal, its colour and all for a metal).
struct Mirrors {
    Vec3  head_on;
    float edge = 1;
};
[[nodiscard]] Mirrors mirrors_of(const Material& material) noexcept;
// What a thin film over a surface that mirrors `head_on` mirrors, a channel, looked at with `seen` (the normal ·
// the way to the eye): Belcour and Barla's two orders of the film's light, through the eye's three colours, as
// glTF's sample viewer has it.
[[nodiscard]] Vec3 film_mirrors(float film_ior, float thickness, float seen, Vec3 head_on) noexcept;
// What a surface mirrors at a look: Schlick's between its two ends by `glance5` ((1 − the half-way's ·)⁵), mixed
// toward its film's by its iridescence (`seen`: the normal · the way to the eye).
[[nodiscard]] Vec3 mirrors_at(const Material& material, float glance5, float seen) noexcept;
// A lamp as the passes take it from the scene's light (`scene::Light`, `Falloff`): its colour times its intensity —
// over π for a physical light, the model's surfaces sending back light with no 1/π — its reach, its spot's two
// cosines (`inner` above 1: the edge is hard).
struct LampShape {
    Vec3  colour;
    bool  physical = false;
    float cone_cosine = 0, inner_cosine = 2;
};
[[nodiscard]] LampShape lamp_shape(const scene::Light& light) noexcept;
// How much of a point's or a spot's light comes `apart` away: windowed, the square of 1 − (apart / range)² (the
// passes multiply by that `near` twice themselves, as before); physical, the inverse square in its window.
[[nodiscard]] float physical_reach(float range, float apart) noexcept;
// How much of a spot's light is `cosine` off its axis, between its two cosines (1 inside the inner, 0 outside the
// cone, the square of the share between).
[[nodiscard]] float soft_edge(float cone_cosine, float inner_cosine, float cosine) noexcept;
// What a surface sends toward the eye of light arriving along `toward_light` (all of length 1; `facing` the
// normal's part of it, above 0), as a share of that light a channel: what `Pass` and a device's shader both do.
[[nodiscard]] Vec3 reflected(const Material& material, Vec3 normal, Vec3 toward_eye, Vec3 toward_light, float facing) noexcept;
// And of the light from everywhere.
[[nodiscard]] Vec3 reflected_ambient(const Material& material) noexcept;
// `reflected` with the highlight drawn out along `along` (in the surface, of length 1; `Material::anisotropy`):
// GGX stretched (Burley 2012), its visibility height-correlated (Heitz 2014), as glTF's sample viewer has it.
[[nodiscard]] Vec3 reflected_drawn_out(const Material& material, Vec3 normal, Vec3 along, Vec3 toward_eye, Vec3 toward_light, float facing) noexcept;
// The normal an anisotropic surface mirrors what is about it by: bent toward the plane across `along` the more the
// smoother and the more drawn out it is.
[[nodiscard]] Vec3 drawn_out_normal(const Material& material, Vec3 normal, Vec3 along, Vec3 toward_eye) noexcept;
// What the scene's numbers name: a draw's `mesh` and `material` are places here. One that names nothing is not
// drawn, and counted.
// A picture laid over a surface by its mesh's texture coordinates (`mlibs.geom`'s `Mesh::uvs`, or its `second_uvs`). It is
// kept as light — the display's curve taken off once, by a table — at every size down to one texel, each the mean
// of four of the one before: a surface far away or seen at a slant takes its colour from the size whose texels
// are about a pixel across, mixed with the next, so a pattern does not shimmer or band where it is small; at a slant several places along
// the pixel's strip are taken (`over`).
// What a picture's bytes are: colours as a display shows them (sRGB: the display's curve is taken off once), or
// plain numbers — a normal, a roughness — kept as they are (a byte ÷ 255).
enum class Coding : std::uint8_t { colour, plain };
// What a picture is past its edge, each way: itself again, itself turned about (each time the other way round),
// or its edge's texels for ever (a label that must not show twice). glTF's sampler says it.
enum class Edge : std::uint8_t { repeats, mirrors, stops };
// A GPU's own packing of a picture, each 4 × 4 texels in a block of 16 bytes: what a device that samples that
// kind takes as it is (`Caps::bc7`, `etc2`, `astc` in mlibs.rhi).
enum class Blocks : std::uint8_t { none, bc7, etc2, astc };
struct Texture {
    int width = 0, height = 0;
    Edge across = Edge::repeats, down = Edge::repeats;  // set after `made`
    // The same picture as a device keeps it, where it was read from a file packed for devices (KTX2, mrender.asset's
    // `Options::blocks`): every size the file has, the finest first, each its rows of blocks from the top — an
    // eighth of the bytes `light` is on a device. The reference draws `light`; a device that samples this kind
    // samples these (mrender.mesh.gpu), the same picture as the transcoder gives both. None: `kind` is none.
    struct Packed {
        Blocks                                 kind = Blocks::none;
        Coding                                 coding = Coding::colour;  // colours: a device takes the curve off each texel
        std::vector<std::vector<std::uint8_t>> sizes;
    };
    Packed packed;
    std::vector<Vec3>        light;   // every size's texels, a row after a row, the finest size first
    std::vector<std::uint32_t> sizes; // where each size begins in `light`
    // How much of what is behind it each texel hides (the picture's fourth byte ÷ 255), laid out as `light` is —
    // or empty: every texel hides all. Where it is there `light` holds each texel's light times its cover, so the
    // mean of four texels, and what lies between texels, is the light of what is there and not of the clear
    // texels beside it (no dark rim about a leaf).
    std::vector<float>       cover;
    // From rgba8 (`width` × `height` × 4, rows from the top), colours in sRGB unless said plain. Nothing: no size,
    // no pixels, or too few bytes. A picture of colours with a fourth byte below 255 anywhere has a `cover`.
    [[nodiscard]] static std::optional<Texture> made(std::span<const std::uint8_t> rgba, int width, int height, Coding coding = Coding::colour);
    // The same of the sizes a file gives (each half the one before, the finest `width` × `height` first): as they
    // are, and the smaller ones the file has not made as `made` makes them. Nothing: a size with too few bytes, or
    // one past a texel.
    [[nodiscard]] static std::optional<Texture> made_of_sizes(std::span<const std::span<const std::uint8_t>> sizes, int width, int height, Coding coding = Coding::colour);
    // Of light itself (`width` × `height`, rows from the top), every size made as `made` makes them: a frame's
    // light, read blurred. Its edges stop. Nothing: no size, or too few.
    [[nodiscard]] static std::optional<Texture> of_light(std::span<const Vec3> light, int width, int height);
    // And with how much is there at each texel (0 … 1; `light` is then of what is there): a frame's light where
    // something is drawn.
    [[nodiscard]] static std::optional<Texture> of_light(std::span<const Vec3> light, std::span<const float> there, int width, int height);
    // Its light at `uv` (0 … 1 across and down, repeating), for a pixel that covers `footprint` texels of the finest
    // size across. Between four texels of a size, between two sizes. The same bits everywhere.
    [[nodiscard]] Vec3 at(Vec2 uv, float footprint) const noexcept;
    // Its light over what a pixel covers of it: `right` and `down` are how far the surface's place in the picture
    // moves from this pixel to the next across and to the next below. Seen at a slant a pixel covers a long
    // strip: up to eight places along the strip's length are taken, each at the size the strip's width asks —
    // so a floor stays sharp across the way it is looked along instead of going soft both ways.
    [[nodiscard]] Vec3 over(Vec2 uv, Vec2 right, Vec2 down) const noexcept;
    // Both at once: the light as `over` gives it, and how much the picture hides there (1 where it has no cover).
    struct Seen {
        Vec3  light;
        float cover = 1;
    };
    [[nodiscard]] Seen seen(Vec2 uv, Vec2 right, Vec2 down) const noexcept;
    // Both, at a place for a pixel that covers `footprint` texels of the finest size (as `at`).
    [[nodiscard]] Seen seen_at(Vec2 uv, float footprint) const noexcept;
    // How much it hides at a place alone, between the four texels of its finest size: what a ray asks.
    [[nodiscard]] float cover_at(Vec2 uv) const noexcept;
    [[nodiscard]] std::size_t size_count() const noexcept { return sizes.size(); }
};

// A mesh bent by a skin (linear blend skinning, glTF's): each position by the sum of its joints' matrices weighed
// by its weights (`geom::Mesh::joints`, `weights`), its normal by that sum's cofactor (what keeps a normal across a
// surface stretched one way and not another), its tangent by the sum itself. `skin` is the skin's matrices, one a
// joint: where the joint is times its inverse bind (hanim.skeleton's `skin`, a player's `skin()`). A joint the
// skin does not have is passed over, and a mesh with no joints is as it is. The weights are the mesh's as given
// (glTF's sum to 1). `out` is made like `rest` the first time and after that only its positions, normals and
// tangents are written: a frame's bending allocates nothing. The one bending there is — the reference draws
// what it makes, a device is given what it makes (mrender.mesh.gpu's `bend`), and mrender.asset poses a file's
// skins at rest with it.
void bend(const mlibs::geom::Mesh& rest, std::span<const Mat4> skin, mlibs::geom::Mesh& out);
// The same, and its clusters' bounds and cones worked out again for where it now is (`geom::refit`; `room` is
// what that reuses). A tree of its triangles (`Assets::trees`) is the caller's to build again.
void bend(const mlibs::geom::ClusteredMesh& rest, std::span<const Mat4> skin, mlibs::geom::ClusteredMesh& out, std::vector<Vec3>& room);

// A mesh morphed (glTF's morph targets): each position moved by the sum of its targets' moves times their weights
// (`geom::Mesh::targets`, in their order; a weight past the targets, or a target past the weights, counts for
// nothing), each normal and tangent likewise and then, where a target moved it, made of length 1 again (a tangent
// keeps its handedness; where nothing moved it, it stays as it was, bit for bit).
// glTF morphs before it skins: morph into one mesh, then `bend` that. `out` is made like `rest` the first time
// and after that only its positions, normals and tangents are written: a frame's morphing allocates nothing. The
// one morphing there is — the reference draws what it makes, a device is given what it makes.
void morph(const mlibs::geom::Mesh& rest, std::span<const float> weights, mlibs::geom::Mesh& out);
// The same, and its clusters' bounds and cones worked out again (as `bend`'s).
void morph(const mlibs::geom::ClusteredMesh& rest, std::span<const float> weights, mlibs::geom::ClusteredMesh& out, std::vector<Vec3>& room);

struct Assets {
    std::span<const mlibs::geom::ClusteredMesh* const> meshes;
    std::span<const Material> materials;
    // None, or a tree of each mesh's triangles (mlibs.geom's `bvh_of`), a mesh each: with them a light is hidden
    // where something stands between — a ray from the surface to the light, through the trees (D-184: the ray
    // query is geometry's). A mesh with no tree casts no shadow.
    std::span<const mlibs::geom::Bvh* const> trees;
    std::span<const Texture* const> textures;  // what `Material::texture` names
    // None, or a mesh each (none for one that did not move): where a mesh a skin bends was bent a frame ago, its
    // positions in the same order (`bend` into another) — each corner's velocity from there, what its joints moved.
    std::span<const mlibs::geom::ClusteredMesh* const> before;
};
// Fog: what is between the eye and a surface, taken as a share of the surface's light and given the fog's own.
// Its density is `density` a unit of length at the height `base` and thinner by e each 1/`falloff` above it
// (0: the same at every height); how much is gone through along a ray is worked out exactly, not stepped. The
// background is a surface infinitely far: looking up through thinning fog it shows, looking level it does not.
struct Fog {
    Vec3  colour{0.5f, 0.6f, 0.7f};
    float density = 0;  // 0: no fog — the pass does nothing for it
    float base = 0, falloff = 0;
    // So far from the eye nothing is lost: the density counts from there on.
    float clear = 0;
    // What is lost turns into the background at that pixel rather than into `colour` (the picture of the surroundings,
    // where that is behind), and the background itself is not fogged: things fade into what is behind them.
    bool into_background = false;
};
// The share of a surface's light that reaches the eye through `fog`, along a ray from `eye` toward `toward` (of
// length 1) for `length` (which may be infinite). Deterministic (`mlibs.math`'s exp): the same bits everywhere.
[[nodiscard]] float through(const Fog& fog, Vec3 eye, Vec3 toward, float length) noexcept;

// What is about the scene as a picture of light (an HDR environment: a sky photographed, a studio's lamps),
// kept so that every question a surface asks of it is one lookup — on the CPU and, the same numbers, on a device:
//   · `sizes[0]`: the picture, for a way looked along (`toward`) — what a ray into the open and a mirror see;
//   · `sizes[n]`: it as a surface of roughness n / (sizes − 1) mirrors it (`blurred`);
//   · `falls`: what falls on a matt surface about each normal (`falling`): every way's light by how it faces;
//   · `shares`: how much of an even light a surface mirrors, by how it is looked at and how rough it is (`share`).
// Each picture is a square: the eight faces of an octahedron about the scene unfolded (y up: the upper four the
// diamond in the middle). A way's place in it is three divisions — no angle is taken, so the reference's lookup is
// the same bits everywhere and a shader's is the same arithmetic; one flat picture serves a device with no cube
// maps to spare. Made once from the picture as it comes (`made`), by deterministic sums — no grain, the same
// bits everywhere: a device is handed these numbers and gathers nothing itself.
struct Wrapping {
    int   side = 0;        // how far across `sizes[0]` is: a power of two, 16 … 4096; 0: as fine as the picture, at most 1024
    int   sizes = 11;      // how many roughnesses, evenly from 0 to 1; each as far across as its highlight is narrow
    int   samples = 64;    // the ways taken about each texel of a narrow highlight's size (a wide one is summed over every way)
    float turn = 0;        // the picture turned about the way up, radians: its middle column is toward +x, then on toward +z
    float strength = 1;    // every light times this
    float most = 65504.0f; // no light above this (what a half float holds); how many texels were cut: `clamped`
};
struct Surroundings {
    struct Square {
        int side = 0;
        std::vector<Vec3> light;  // side × side, a row after a row
    };
    std::vector<Square> sizes;
    Square              falls;
    int                 shares_side = 0;
    std::vector<Vec2>   shares;  // shares_side × shares_side: a row a roughness (0 … 1), a column how it is looked at (the normal · the way to the eye, 0 … 1)
    std::uint64_t       clamped = 0;
    // For following light way by way: one of the picture's sizes (at most 256 across) as a running sum of each
    // texel's light by its share of the ways, so that a way is chosen as often as there is light along it.
    int                 chosen_side = 0;
    std::vector<double> chosen_up_to;
    // From a picture a row an angle down from straight up and a column an angle about (equirectangular, as HDR
    // environments come; `mlibs.image`'s `Light` is one): `width` × `height` × 3 floats, rows from the top.
    // Nothing: no size, or too few numbers.
    [[nodiscard]] static std::optional<Surroundings> made(std::span<const float> rgb, int width, int height, const Wrapping& how = {});
    [[nodiscard]] Vec3 toward(Vec3 way) const noexcept;                   // `way` of any length but none
    [[nodiscard]] Vec3 blurred(Vec3 way, float roughness) const noexcept;
    [[nodiscard]] Vec3 falling(Vec3 normal) const noexcept;
    [[nodiscard]] Vec2 share(float seen, float roughness) const noexcept; // (times what is mirrored head on, added)
    // A way chosen by two numbers of 0 … 1, likelier the more light the picture has there, and how likely it
    // was (a way's share of all ways: over every way it sums to 1; 0 where the picture has no light) — what a
    // tracer weighs a small sun by instead of waiting to meet it.
    struct Chosen {
        Vec3  way;
        float likelihood = 0;
    };
    [[nodiscard]] Chosen chosen(float first, float second) const noexcept;
    [[nodiscard]] float likelihood(Vec3 way) const noexcept;
};

// What is about the scene. The least it can be: a sky above, the land at eye level, the ground below — three
// colours, and a way looked along is between two of them by how far up or down it goes; a surface with a
// highlight mirrors it, a matt one does not ask it (it takes `Options::ambient`). With a `picture` the picture
// is asked instead, by every surface: what falls on a matt one is the picture's (`ambient` is not added), a
// mirroring one takes the picture blurred by its roughness, and a ray into the open sees the picture itself.
// Off: nothing is mirrored but the lights.
struct Environment {
    bool on = false;
    Vec3 above{0.35f, 0.5f, 0.8f}, level{0.6f, 0.6f, 0.6f}, below{0.15f, 0.13f, 0.1f};
    const Surroundings* picture = nullptr;  // not owned: it outlives what is drawn with it
    // Where nothing is drawn: the picture as the eye sees it there (what a viewer calls its skybox), through
    // the fog as the background is. false, or no picture: `Options::background`.
    bool behind = false;
    [[nodiscard]] constexpr Vec3 toward(Vec3 way) const noexcept {  // `way` of length 1
        if (picture) return picture->toward(way);
        const float up = way.y > 0 ? way.y : -way.y;
        const Vec3 far = way.y > 0 ? above : below;
        return level + (far - level) * up;
    }
    // What falls on a surface from all about its normal (the mean of the ways, each by how it faces).
    [[nodiscard]] constexpr Vec3 falling(Vec3 normal) const noexcept { return picture ? picture->falling(normal) : toward(normal); }
};
// What a surface mirrors of the environment toward the eye: what lies along the eye's way turned about the
// normal, less sharply the rougher it is, by how much the surface mirrors there. With a picture: the picture
// blurred by the roughness, times the surface's share of an even light (`Surroundings::share`) — the two taken
// apart, as Karis did in 2013; how far that is from the light followed way by way is measured (the README).
[[nodiscard]] Vec3 mirrored(const Material& material, const Environment& environment, Vec3 normal, Vec3 toward_eye) noexcept;
// The same for a highlight drawn out along `along` (`Material::anisotropy`; of length 1, in the surface): the
// lobe itself asked a fixed set of 64 ways (Hammersley's), each chosen by the drawn-out spread (its slope
// stretched), the picture read along each blurred by the share of all ways it stands for, weighed by what the lobe
// throws there over how likely the way was (Colbert and Křivánek's filtered importance sampling, 2007). The same
// ways at every pixel: no grain, the same bits. Without a picture: `mirrored` about `drawn_out_normal`.
[[nodiscard]] Vec3 mirrored_drawn_out(const Material& material, const Environment& environment, Vec3 normal, Vec3 along, Vec3 toward_eye) noexcept;
// How much of an even light from all about a surface mirrors at the first of its small faces the light meets,
// by how it is looked at (`seen`: the normal · the way to the eye) and how rough it is: (times what it mirrors
// head on, added whatever that is). Their sum is under 1 — the rougher the further (a third at the roughest,
// looked at straight): the rest met a second face. One table for every surface (`share_table`: 32 × 32, a row a
// roughness, a column how it is looked at), summed once from the tracer's own highlight.
[[nodiscard]] Vec2 share(float seen, float roughness) noexcept;
[[nodiscard]] std::span<const Vec2> share_table() noexcept;
inline constexpr int share_table_side = 32;
// What a sheen sends back toward the eye of light arriving along `toward_light` (`facing` the normal's part of it),
// for a white sheen as rough as `roughness`: Charlie's distribution and its visibility (Estevez and Kulla 2017,
// Λ as glTF's sample viewer fits it), with no 1/π (as `reflected`).
[[nodiscard]] float sheen_reflected(float roughness, Vec3 normal, Vec3 toward_eye, Vec3 toward_light, float facing) noexcept;
// How much of an even light a white sheen sends back, by how it is looked at and how rough it is: what the surface
// under it is less by (times the sheen's brightest channel). One table (`sheen_table`: 32 × 32 like
// `share_table`, a row a roughness, a column how it is looked at), summed once over the half of the ways above.
[[nodiscard]] float sheen_share(float seen, float roughness) noexcept;
// What a white sheen of `roughness` sends to the eye of a picture of the surroundings: its lobe asked a fixed set
// of 32 ways about the normal (Hammersley's, chosen as they face it), each read blurred by the share of ways it
// stands for, weighed by the lobe there over how likely the way was (Colbert and Křivánek's filtered importance
// sampling, 2007). Under an even light it is the sheen's share of it (`sheen_share`, unclamped); under an uneven
// one it weighs the ways the sheen leans to — the grazing ones — as the light gathered along rays does.
[[nodiscard]] Vec3 sheen_about(const Surroundings& picture, float roughness, Vec3 normal, Vec3 toward_eye) noexcept;
[[nodiscard]] std::span<const float> sheen_table() noexcept;
// What the highlight is multiplied by so that light is kept between a rough surface's small faces: what met a
// second face is sent on as what the surface mirrors head on would have it, 1 + head on × (1 ÷ the share's sum − 1).
// A white metal sends back all of an even light however rough it is (the furnace's rule); a surface that
// mirrors 4% is all but as it was. In `reflected`, in `mirrored` under a picture, and along the tracer's rays.
[[nodiscard]] Vec3 kept(const Material& material, float seen) noexcept;

// Work shared among threads: `work(index)` once for each index below `count`, on `workers` threads at most (0: as many
// as the machine runs at once), the caller one of them. The helpers are the process's, one a hardware thread less one,
// started the first time they are wanted and kept: however many frames are drawn at once share them, and sharing
// allocates nothing. Where many living threads share work here (a film's frames, a thread each), a caller takes its
// part of the machine, the machine's threads over theirs — 1 where there are as many —, since more would only contend.
// Each index is taken by the next thread free, so work that depends on its index alone comes to the same on any number
// of threads. The Web build runs no threads: the caller does it all.
void share_among(std::size_t count, unsigned workers, void (*work)(const void*, std::size_t), const void* with);
// While one lives, what its thread shares here — and what the work shared from there shares in turn — runs on `most`
// threads each time at most (1: the caller alone), however many are asked for: what a case holds work to, to see that it
// comes to the same.
class AtMost {
public:
    explicit AtMost(unsigned most) noexcept;
    ~AtMost();
    AtMost(const AtMost&) = delete;
    AtMost& operator=(const AtMost&) = delete;

private:
    unsigned before_;
};

template <class Work>
void in_parallel(std::size_t count, unsigned workers, const Work& work) {
    share_among(count, workers, [](const void* with, std::size_t index) { (*static_cast<const Work*>(with))(index); }, std::addressof(work));
}

// How what gets past is asked by rays, on every path (the reference; a device's `gpu::Pass::cast`, which hands these
// to its shader). A ball of light (`scene::Light::radius`) is asked at places of the square that maps onto the disc it
// shows a place, turned by the pixel's draw: one seen small — its radius under a `small`th of how far it is — at one,
// all or none as a point is; a larger one first at four near its rim, on the sides `near` and `far` across the square,
// turned over `span` of a side, and where they disagree at the sixteen places.
struct BallRays {
    float small = 32;
    float near = 0.025f, far = 0.975f, span = 0.95f;
    // The first sixteen points of Sobol's sequence, in sixteenths: one in each sixteenth of either way.
    std::array<std::array<std::uint8_t, 2>, 16> places{{{0, 0}, {8, 8}, {4, 12}, {12, 4}, {2, 10}, {10, 2}, {6, 6}, {14, 14}, {1, 15}, {9, 7}, {5, 3}, {13, 11}, {3, 5}, {11, 13}, {7, 9}, {15, 1}}};
};
inline constexpr BallRays ball_rays{};
inline constexpr float ray_lift = 2e-3f;  // how far off its surface, along its normal, a ray starts
// Which stream of a pixel's numbers its reflections are drawn from (with `Options::occlusion_seed`).
inline constexpr std::uint64_t reflection_stream = 0x6d6972726f72u;

struct Options {
    Vec3 background{0.02f, 0.02f, 0.03f};
    // The background's light at the picture's edges, `background` being the middle's (none: one colour): at a pixel
    // `across` and `down` of the picture (−1 … 1), far = min(1, (across² + down²) / 1.5), and the light is
    // background + (edges − background) · far · (2 − far). What a surface sees of the sky it is not (a reflection,
    // the light from everywhere) is `background`'s.
    std::optional<Vec3> edges;
    // Light from everywhere: the one implementation there is of the indirect light (a constant), behind which
    // baked light and probes come.
    Vec3 ambient{0.06f, 0.06f, 0.07f};
    bool reversed_depth = false;  // the projection puts the nearest at 1 (math::perspective_reversed)
    bool cull_clusters = true;    // leave out a cluster outside the view or wholly facing away: no pixel changes
    bool shadows = true;          // where the assets have trees: a light reaches a surface only if nothing is between
    // Every sample of this frame taken this far from its pixel's middle (pixels: x right, y down; within half a
    // pixel). A different one each frame, and the frames gathered over time (`Temporal`), is anti-aliasing. The
    // velocity does not include it.
    Vec2 jitter{0, 0};
    // How many looks are taken at each pixel: 1, its middle, or 4, where a device's multisampling takes them
    // (`looks_of_four`). What covers each place and how deep is asked at each; a triangle's light is worked out once a
    // pixel, at its middle, as a device does. The colour, the light and how clear it is are their mean, so an edge is as
    // much as it covers; the depth, the normal, the velocity and who drew the pixel stay the middle's. A frame is a
    // function of what is drawn, with nothing kept from the frame before.
    std::uint32_t samples = 1;
    // How finely a corner's place on the screen is kept: 1/2^bits of a pixel (1–8), as a device's
    // `subPixelPrecisionBits` says it rasterizes (rhi::Caps::subpixel_bits). 8: most devices; 4: Vulkan's least,
    // SwiftShader in Chrome (red 107). Which pixels a silhouette covers depends on it.
    std::uint32_t subpixel_bits = 8;
    // Of four looks: each one's depth is the triangle's at its place mirrored left to right. SwiftShader takes it so (its
    // offset across has the other sign), and which look is a box's and which its floor's, where the two meet, depends on it.
    bool looks_mirrored = false;
    Fog  fog;
    // How much of the light from everywhere reaches a surface: with `occlusion_rays` above 0 (and the assets'
    // trees) that many rays leave each sample about its normal, and `ambient` is given only the share of them
    // that go `occlusion_reach` without meeting anything — a corner, the floor under a thing, darker. The rays
    // are a pixel's own (its number and `occlusion_seed`): grain, which frames gathered over time take out when
    // the seed changes with the frame. The reference a device's occlusion from depth is held to.
    std::uint32_t occlusion_rays = 0;
    float         occlusion_reach = 4;
    std::uint64_t occlusion_seed = 1;
    // What the points of a lamp's ball (`scene::Light::radius`) are drawn from, with the pixel and where in it the
    // sample is taken (`jitter`): one moment's, the same for the frames gathered into one — a shutter's instants —,
    // which so share the ball out among them.
    std::uint64_t lamp_seed = 1;
    // This picture is the `instant`-th of `instants` added together — a shutter's —, which between them ask what one
    // picture would, so that many instants cost no more rays than they need. Of a lamp's ball seen large each asks its
    // share of the sixteen places, ceil(16 / instants) from `instant` times that on, turned by the pixel's draw without
    // its jitter (which differs between instants), and no places of the rim first; and its reflections' rays are the
    // ones of the pixel's stream that follow those of the instants before it. `instants` 1: a picture of its own.
    std::uint32_t instant = 0, instants = 1;
    // What a smooth surface shows of the others: that many rays leave each sample the ways the eye's look is thrown back
    // (spread as the surface is rough), and each brings the light of what it meets there — what that gives off and what
    // the lights send it, taken as matt: a thing seen in a mirror mirrors nothing itself. Through the assets' trees, as
    // shadows are; `reflection_rough`: a surface rougher than this shows nothing. A pixel's own rays, as `occlusion_seed`'s.
    std::uint32_t reflection_rays = 0;
    float         reflection_rough = 0.5f;
    Environment environment;
    // Threads the frame's rows are shared among (0: as many as the machine runs at once). Every pixel and every count is
    // the same whatever this is.
    std::uint32_t workers = 0;
};

// Whether a place turns a mesh into its mirror image (an odd number of its sizes below 0): its triangles then go round the
// other way as seen.
[[nodiscard]] inline bool mirrors(const Mat4& world) noexcept {
    return mlibs::math::dot(mlibs::math::cross(mlibs::math::direction(world, {1, 0, 0}), mlibs::math::direction(world, {0, 1, 0})), mlibs::math::direction(world, {0, 0, 1})) < 0;
}

// The four places a pixel is looked at, off its middle (x right, y down): the ones devices agree on, a square turned so
// that no two are on one row or column.
inline constexpr std::array<Vec2, 4> looks_of_four{Vec2{-0.125f, -0.375f}, Vec2{0.375f, -0.125f}, Vec2{-0.375f, 0.125f}, Vec2{0.125f, 0.375f}};

inline constexpr std::uint32_t none = 0xffffffffu;
// Who drew a pixel: the draw (its place in Targets::draws), and in its mesh the cluster and the triangle.
struct Pixel {
    std::uint32_t draw = none, cluster = none, triangle = none;
};
// A surface seen through, at a pixel: who, how deep, and its share of the pixel's light — what it hides of what is
// behind it, times what the ones nearer than it let through. What is left over of 1 is what stops the eye's.
struct Through {
    std::uint32_t pixel = 0;  // a row after a row from the top
    Pixel         id;
    float         depth = 0;
    float         share = 0;
};
struct Targets {
    int width = 0, height = 0;
    std::vector<std::uint8_t> colour;    // rgba8, sRGB, a row after a row from the top
    std::vector<Vec3>         light;     // the same before the display's curve (linear, not held to 1): what is gathered over time
    std::vector<float>        depth;     // as the projection gives it (0 … 1)
    std::vector<Vec3>         normal;    // in the world, of length 1; nothing drawn: 0
    std::vector<Vec2>         velocity;  // pixels moved since the last frame drawn (x right, y down)
    std::vector<Pixel>        ids;
    std::vector<scene::Draw>  draws;     // the frame's, as extracted: what `Pixel::draw` names
    std::vector<Through>      through;   // the surfaces seen through, in pixel order; of one pixel, the nearest first
    // How much of the background shows at the pixel through everything drawn there: 1 where nothing is (0 where
    // the picture of the surroundings is drawn behind), 0 under a whole surface; less than 1 under surfaces seen
    // through, more than 0 under one that light goes through with nothing drawn behind it. `light` holds the
    // background's share as well: a page that lays the frame over its own background takes this as the pixel's
    // clear part and `light` less the background's share as what is over it.
    std::vector<float>        clear;
    void resize(int new_width, int new_height);
};
struct Stats {
    std::uint32_t draws = 0, missing = 0;                   // drawn; naming no mesh or no material
    std::uint32_t clusters = 0, clusters_outside = 0, clusters_away = 0;
    std::uint64_t triangles = 0, facing_away = 0, outside = 0, clipped = 0, filled = 0;
    std::uint64_t written = 0, hidden = 0;                  // pixels that passed the depth, and that did not
    std::uint64_t cut = 0;                                  // samples a cut-out left out (`Material::cutout`): before the depth, so not in either
    std::uint64_t through = 0;                              // samples of surfaces seen through, laid over what is behind them (not in `written`)
    std::uint64_t reflection_rays = 0, reflected = 0;       // rays a smooth surface sent, and those that met something
    std::uint64_t rays = 0, shadowed = 0;                   // rays sent toward a light, and those that met something
    std::uint64_t occlusion_rays = 0, occluded = 0;         // rays sent for the light from everywhere, and those that met something
    std::uint64_t textured = 0;                             // samples whose colour was looked up in a texture
    std::uint64_t fogged = 0;                               // samples whose light went through fog: each one written, and the background's pixels
};

// What can stand between a surface and a light, as a frame holds it: an instance's mesh and its tree, the world
// taken to the mesh, its box in the world.
struct Caster {
    Mat4                     back;
    mlibs::geom::Box3        bounds;
    const mlibs::geom::Mesh* mesh = nullptr;
    const mlibs::geom::Bvh*  tree = nullptr;
    const Material*          material = nullptr;  // where it cuts the surface out, with its picture: what a ray passes through
    const Texture*           picture = nullptr;
    Mat4                     world;  // and back to the world
};
// What a ray meets first of a mesh (through its tree, as mlibs.geom's `meet`), the surface being `material`'s:
// where the material cuts it out (`Material::cutout`, by `opacity` and `picture`'s cover at the place met) the ray
// goes on through. `material` none, or one that cuts nothing out: geom's answer as it is.
[[nodiscard]] std::optional<mlibs::geom::RayHit> meet(const mlibs::geom::Ray& ray, const mlibs::geom::Mesh& mesh, const mlibs::geom::Bvh& tree, const Material* material, const Texture* picture,
                                                      float farthest = std::numeric_limits<float>::max());

// What a pixel's four places have, while a frame is drawn that looks at them (`Options::samples`): how deep each is, and
// their light. Most pixels are one surface's whole, and have one light, the frame's own (`Targets::light`); only where
// surfaces meet have the four one each (`apart`), by the pixel's number there and one more in `met`.
struct Looks {
    struct Apart {
        std::array<Vec3, 4>  light;
        std::array<float, 4> clear;  // how much of the background shows through it
    };
    std::vector<std::array<float, 4>> depth;
    std::vector<std::uint32_t>        met;    // where the pixel's places differ: its place in its band's `apart`, and one
    std::vector<std::vector<Apart>>   apart;  // a band of rows' each
};
// A sample of a surface seen through, as a frame keeps it until the pixel's are laid over one another.
struct Laid {
    Through       what;   // `share`: how much it hides, until then
    Vec3          light;
    std::uint32_t order = 0;  // among its band's: of two otherwise alike, the one drawn first
};
class Pass {
public:
    // The frame. `extracted` is of `scene` and `view`; `out` has a size. Remembers where everything was for the
    // next frame's velocity.
    void draw(const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, const Assets& assets, Targets& out, const Options& options = {});
    [[nodiscard]] const Stats& last() const noexcept { return last_; }
    // The next frame's velocity is 0 everywhere: after a cut, or a jump of the camera.
    void forget() noexcept { remembered_ = false; }

private:
    Stats             last_;
    Looks             looks_;          // a frame's, where a pixel is looked at in four places
    std::vector<Id>   before_ids_;     // the last frame's instances, in id order
    std::vector<Mat4> before_world_;
    Mat4              before_clip_;    // its world to clip
    std::vector<Caster> casters_;      // a frame's: every instance of the scene that can cast, seen or not
    std::vector<Caster> whole_;        // a frame's: every whole instance with a tree, what light leaving a solid meets
    std::vector<Laid>   laid_;         // a frame's samples of surfaces seen through, kept between frames
    Texture             behind_;       // a frame's light of what is whole, at every size, where something lets light through
    std::vector<float>  there_;        // how much is drawn at each pixel, for it
    bool              remembered_ = false;
    // What the bands of rows are worked in, kept between frames so that a frame allocates nothing; a copy of the pass
    // takes its own the first time it draws.
    struct Rows;
    std::shared_ptr<Rows> rows_;
};

// Where frame `number`'s samples are taken, for `Options::jitter`: a sequence that fills a pixel evenly (Halton's,
// bases 2 and 3), 16 long, each within half a pixel of the middle.
[[nodiscard]] Vec2 jitter_of(std::uint32_t number) noexcept;

// Frames gathered over time: anti-aliasing from frames whose samples were each taken a little aside (`jitter`).
// A pixel's light is the last result's where its surface was a frame ago (the velocity), mixed with the frame's own
// — unless neither there nor beside it was this instance (the ids): then the frame's own, and it starts
// again. What is carried is held to what the frame's pixels around it show, so what has changed does not linger.
// The reference of the method: a GPU's resolve is held to it.
class Temporal {
public:
    struct Told {
        std::uint32_t carried = 0, another = 0, outside = 0;  // pixels that kept their past; that were another thing's; whose past was off the frame
    };
    // `frame` as drawn (its light, velocity and ids); `colour` rgba8, sRGB, the frame's size.
    Told resolve(const Targets& frame, std::vector<std::uint8_t>& colour);
    [[nodiscard]] std::span<const Vec3> light() const noexcept { return light_; }
    void forget() noexcept { width_ = height_ = 0; }
    float least = 0.06f;  // the newest frame's share once a pixel has settled

private:
    int                        width_ = 0, height_ = 0;
    std::vector<Vec3>          light_, next_;
    std::vector<Id>            who_, next_who_;   // the instance at each pixel of the last result; 0: none
    std::vector<std::uint16_t> age_, next_age_;   // frames gathered there
};

// Who drew the pixel, back to the scene's instance — or nothing did.
struct Source {
    Id            instance = 0;
    std::uint32_t mesh = 0, material = 0, cluster = 0, triangle = 0;
    float         depth = 0;
    Vec3          normal;
};
[[nodiscard]] std::optional<Source> at(const Targets& targets, int x, int y) noexcept;
// The surfaces seen through at the pixel, the nearest first (none: empty): each one's `id` names its draw as
// `Targets::ids` does.
[[nodiscard]] std::span<const Through> through_at(const Targets& targets, int x, int y) noexcept;

// For a frame's layer of this picture (mrender.frame's `PictureLayer`): who drew each pixel as one number — the draw's
// place and one, 0 where nothing drew — and what `frame.at` says of a pixel beside it, as JSON members
// (`"instance":11,"mesh":2,"material":2,"cluster":9,"triangle":640,"depth":0.93,"normal":[0,0.6,0.8]`), and where
// surfaces are seen through there, each with its share, the nearest first
// (`"through":[{"instance":30,"material":4,"share":0.4}]`).
void objects(const Targets& targets, std::vector<std::uint32_t>& out);
void describe(const Targets& targets, int x, int y, std::string& members);

// What is under a point of a view, found by a ray and nothing drawn: the nearest front of an instance's mesh along
// the ray through (`x`, `y`) of a frame `width` × `height` (pixels; a pixel's middle is at +0.5). Through the
// meshes' trees (`Assets::trees`; a mesh without one is passed through). Hidden instances and those on none of the
// view's layers are not there. The id buffer's answer for the pixel, without the frame: what a pointer is over,
// what an agent asks before anything is rendered. `Source::cluster` is not known to a ray: `none`.
[[nodiscard]] std::optional<Source> pick(const scene::Scene& scene, const scene::View& view, const Assets& assets, float x, float y, int width, int height);

// Light brighter than the display can show, spread to the pixels about it: what tells a lamp from a white wall.
// It is taken from the light before the display's curve (`Targets::light`, or `Temporal::light()`), which is
// where "brighter than white" still exists.
struct Bloom {
    float threshold = 1;     // of a pixel's brightest part: what is above this spreads
    float radius = 0;        // pixels, about a third of how far it reaches; below 1: none
    float strength = 0.5f;   // how much of what spread is added
    // As light in a lens falls — near it, about it and far from it: three spreads, `lens_spreads` of `radius` and of
    // `strength`. Else the one, of `radius`.
    bool wide = false;
    std::uint32_t workers = 0;  // threads the rows are shared among (`in_parallel`): the same light whatever it is
};
// The spreads of a `Bloom::wide`: how much of its radius each reaches, and how much of its strength it has.
inline constexpr std::array<Vec2, 3> lens_spreads{Vec2{0.35f, 0.5f}, Vec2{1.0f, 0.32f}, Vec2{2.8f, 0.18f}};
// How light becomes what a display can show. `exposure` scales it first. With neither curve what is above the
// display's white is cut off there, each part by itself — a bright lamp goes flat and its colour with it.
// `filmic`: the light is bent toward white as it grows (the fitted curve games use, Narkowicz's of ACES: +, ×
// and ÷ only), so a highlight keeps its shape and a little of its colour — and everything below it is changed
// too. `neutral` (taken where both are said): Khronos' PBR Neutral (2024), what a viewer of products shows by —
// light up to 0.76 is as it is but for a small lift off black, so a colour is the material's own; above, the
// brightest part is drawn toward 1 without reaching it and the colour toward white by how much was taken.
// What a colourist does to a frame's light before it is shown: how far apart light and dark are (about a middle grey of
// 0.18), how much of the colour is kept, and a colour each for the dark and for the light, by how light a place is — a
// colour leans, it does not lighten.
struct Grade {
    float contrast = 1, saturation = 1;
    Vec3  shadows{1, 1, 1}, lights{1, 1, 1};
    // (Written out: GCC 16.1 crashes on a defaulted comparison here once an importer uses it.)
    friend constexpr bool operator==(const Grade& one, const Grade& other) noexcept { return one.contrast == other.contrast && one.saturation == other.saturation && one.shadows == other.shadows && one.lights == other.lights; }
};

struct Tone {
    float exposure = 1;
    bool  filmic = false;
    bool  neutral = false;
    // `Glow::show` alone: the step from one of the display's 256 levels to the next broken up by a pattern that stays where
    // it is (interleaved gradient noise), so light that falls off slowly in the dark shows no bands. At most one level.
    bool  dithered = false;
    [[nodiscard]] constexpr Vec3 of(Vec3 light) const noexcept {
        const Vec3 scaled = light * exposure;
        if (neutral) {
            const auto least_of = [](float one, float other) { return one < other ? one : other; };
            const auto most_of = [](float one, float other) { return one > other ? one : other; };
            const Vec3 held{most_of(scaled.x, 0.0f), most_of(scaled.y, 0.0f), most_of(scaled.z, 0.0f)};
            const float least = least_of(held.x, least_of(held.y, held.z));
            const float lift = least < 0.08f ? least - 6.25f * least * least : 0.04f;
            const Vec3 lifted{held.x - lift, held.y - lift, held.z - lift};
            const float peak = most_of(lifted.x, most_of(lifted.y, lifted.z));
            constexpr float begins = 0.8f - 0.04f, room = 1.0f - begins, fades = 0.15f;
            if (peak < begins) return lifted;
            const float drawn = 1.0f - room * room / (peak + room - begins);
            const Vec3 bent = lifted * (drawn / peak);
            const float toward_white = 1.0f - 1.0f / (fades * (peak - drawn) + 1.0f);
            return bent + (Vec3{drawn, drawn, drawn} - bent) * toward_white;
        }
        if (!filmic) return scaled;
        const auto bent = [](float value) { return value <= 0 ? 0.0f : (value * (2.51f * value + 0.03f)) / (value * (2.43f * value + 0.59f) + 0.14f); };
        return {bent(scaled.x), bent(scaled.y), bent(scaled.z)};
    }
};
// What a picture of light becomes when it is developed, in this order at each pixel: what of it spread added to it; a
// lens's vignette, 1 − vignette · far² · (3 − 2 far) of far = (across² + down²) / 2, `across` and `down` of the
// picture from −1 to 1; the grade; a film's grain; the exposure and the tone's curve; its dither; the display's curve.
struct Develop {
    Bloom bloom;
    float vignette = 0;
    Grade grade;
    // A film's grain, one pattern a frame (`frame` seeds it), most in the middle greys, none in black: how far a middle
    // grey goes, as a share of it (0.05: seen when looked for). A grain is wider than a pixel.
    float         grain = 0;
    std::uint64_t frame = 0;
    Tone          tone;
};
// The frame as shown: its light developed. The spread is three box passes each way (close to a bell), in a fixed order:
// the same bits everywhere. What would spread from beyond the frame's edge is not there, and what spreads past it is
// lost. Keeps its working space between frames.
class Glow {
public:
    struct Told {
        std::uint32_t bright = 0;  // pixels with something to spread
    };
    // `colour` becomes rgba8, sRGB, `width` × `height`. With nothing asked it is the light through the display's curve.
    Told show(std::span<const Vec3> light, int width, int height, const Develop& how, std::vector<std::uint8_t>& colour);

private:
    // What of the light spreads by one box of `radius` (at least 1), into `spread_`.
    std::uint32_t gather(std::span<const Vec3> light, int width, int height, const Bloom& bloom, int radius);
    std::vector<Vec3> spread_, other_, lens_;  // one spread and its working room; the three of a lens, summed
    std::vector<float> grain_;                  // a frame's grains
};

// Light followed along rays: the reference of what the pass's constant "light from everywhere" stands in for
// (the foundation plan's §5.7, D-184 step c). Each pixel sends `samples` rays; where one meets a surface, the
// surface's light is what it gives off, what the lights send it (as the pass works it out, shadows by rays), and
// what arrives from one more way chosen about its normal — followed in turn, `bounces` times, and at the end or
// into the open the sky (`Options::environment` where it is on, else the background). So a corner is darker than
// an open floor, and a floor beside a red wall is a little red, with nothing told to make it so.
//
// Slow and deterministic: a pixel's rays come from its number, the sample's and `seed` alone — the same bits
// everywhere, in whatever order pixels are drawn. `Options::ambient` is not used: this is what it approximates.
// A surface with a highlight is followed two ways, as often each as it is a mirror: about its normal, or thrown
// back by one of its small faces — so it mirrors what is about it (a wet floor, the things standing on it). An instance that does not `cast` is seen by the eye
// only — a lamp's globe about its light.
struct Trace {
    std::uint32_t samples = 16;
    std::uint32_t bounces = 2;   // how many times a ray is followed on from a surface
    std::uint64_t seed = 1;
    // Threads the rows are shared among (0: as many as the machine runs at once). The light is the same bits
    // whatever the count; a target without threads (the Web build) goes through them on this one.
    unsigned      workers = 1;
};
struct Traced {
    std::uint64_t rays = 0;      // every ray sent: from the eye, on from a surface, toward a light
    std::uint64_t into_open = 0; // those that met nothing and took the sky's light
};
// `out.light` and `out.colour` (the light through the display's curve) of `out`'s size; the other targets are
// not written. Needs `assets.trees`: a mesh with no tree is not there.
Traced traced(const scene::Scene& scene, const scene::View& view, const Assets& assets, Targets& out, const Options& options = {}, const Trace& how = {});

// What of an instance reached the frame: how many pixels, and the box of them (x0, y0 inclusive; x1, y1 exclusive).
struct Shown {
    Id            instance = 0;
    std::uint32_t pixels = 0;
    int           x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};
// Every instance with a pixel, in id order. An instance that was a draw and is not here is behind something (or
// too small to cover a pixel's middle).
void shown(const Targets& targets, std::vector<Shown>& out);

}  // namespace mrender::mesh

// The module's own (the pass and the tracer share it).
namespace mrender::mesh {
// A point of a lamp's ball (`at`, `radius`) as `place` sees it: toward a point of the disc the ball shows — each part
// as likely as it is large as `draw` (each 0 … 1) goes over its square —, where that way comes to the ball.
[[nodiscard]] mlibs::math::Vec3 on_ball(mlibs::math::Vec3 at, float radius, mlibs::math::Vec3 place, mlibs::math::Vec2 draw) noexcept;
// The radiance a lamp's ball is mirrored with (`scene::Light::radiance`), `apart` away, `edge` a spot's share that
// way, `arriving` what of its light falls there: what it is said to show, or — a physical light's intensity being
// its ball's — what arrives put back over the ball's size. None: it is mirrored as a point.
[[nodiscard]] std::optional<mlibs::math::Vec3> ball_shine(mlibs::math::Vec3 radiance, bool physical, float radius, float apart, float edge, mlibs::math::Vec3 arriving) noexcept;
// What a surface mirrors of a ball of light whose middle is `to` from the place, for each unit of the ball's
// radiance: its highlight (`reflected` without its matt share) over the part of the sky the ball takes, by fixed
// ways — a frame is the same bytes each time. No more than the surface mirrors at that look.
[[nodiscard]] mlibs::math::Vec3 of_ball(const Material& material, mlibs::math::Vec3 normal, mlibs::math::Vec3 drawn_out, mlibs::math::Vec3 toward_eye, mlibs::math::Vec3 to, float radius) noexcept;
}  // namespace mrender::mesh

