module mrender.mesh.gpu;

import std;
import mlibs.message;

namespace mrender::mesh::gpu {

namespace rhi = mlibs::rhi;
namespace math = mlibs::math;
using math::Mat4;
using math::Vec3;

struct Pass::Corner {
    float position[3];
    float normal[3];
    float uv[2]{0, 0};
    float tangent[4]{0, 0, 0, 0};  // the mesh's, or all 0: it has none
    float second[2]{0, 0};         // the mesh's second set of texture coordinates, or 0
    float colour[4]{1, 1, 1, 1};   // the mesh's own at the corner, or white
};

namespace {

using Corner = Pass::Corner;
struct Row {
    float x = 0, y = 0, z = 0, w = 0;
};
struct DrawUniforms {
    Row to_clip[4];
    Row to_world[3];
    Row normals[3];
};
struct LampUniforms {
    Row colour_kind, at_range, toward_cone;
    Row shadow{-1, 0, 0, 0};
    Row shape{0, 2, 0, 0};  // x: 1 physical; y: a spot's inner cosine (above 1: a hard edge); z: 1 seen in no surface (scene::Light::highlight)
    Row ball{0, 0, 0, 0};   // rgb: what a ball lamp shows (scene::Light::radiance); w: its radius (0: a point)
};
struct SurfaceUniforms {
    Row          base, emissive, ambient, eye, fog, fog_shape;
    Row          shine;
    Row          above, level, below;
    Row          to_light[3];
    Row          shadow{-1, 0, 0, 0};
    Row          lamp_shadow;
    Row          picture;
    Row          open;
    // x: 1 or −1 — a pixel whose depth is past the half that way is beyond the view; y: where the surface hides
    // less than this it is not there (0: whole); z: how much it hides; w: 1 — it is seen from both sides
    Row          cut;
    // The surface's other pictures: xy a picture's width and height, z how many sizes it has (0: none);
    // w: the normal picture's scale, the shade picture's strength.
    Row          surface_picture, normal_picture, glow_picture, shade_picture;
    Row          own;  // x: the roughness as the material says it; y: the metal; z: 1 — unlit; w: 1 — its place mirrors it
    Row          through;  // x: 1 — a layer of the surfaces seen through is drawn; y: 1 — a layer was laid before; zw: one over the frame's size
    // How each picture is laid over the surface, two rows a picture (the base colour's, the surface's, the normal's,
    // the glow's, the shade's, how much goes through, how thick it is): across, w 1 by the mesh's second set; down.
    Row          placing[14]{{1, 0, 0, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0},
                             {1, 0, 0, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}};
    // What goes through: transmission, thickness, ior, attenuation distance (0: none); the attenuation; the two
    // pictures of it.
    Row          lets, attenuation, clearness_picture, thick_picture;
    Row          world[3], back[3];  // the mesh to the world, and back
    Row          to_screen[4];       // the world to the view's clip space, with no jitter
    Row          behind;             // x: 1 — the sheet of what is whole is bound; y: how many sizes; zw: one over its width and height
    Row          background;
    Row          behind_squares[16];
    Row          mirrors{0.04f, 0.04f, 0.04f, 1};  // what a surface that is not metal mirrors head on; w: at a glance
    Row          coat;                             // x: the clear coat; y: its roughness
    Row          sheen;                            // its colour; w: its roughness
    Row          film;                             // x: iridescence; y: the film's index; z: its thickness (nanometres)
    Row          drawn;                            // x: anisotropy; y, z: its way's turn (cosine, sine)
    Row          solid;                            // x: 1 — the solids' far sides and how far what is whole is are drawn; zw: one over the frame's size
    Row          more_shape;                       // x: 1 — the sheet of the other pictures is there; zw: one over its width and height
    Row          more[14];                         // a picture each (coat, coat roughness, coat normal, sheen, drawn-out way, film, film thickness): its tile, then its sizes, edges and scale
    Row          more_placing[14];                 // how each is laid over the surface: two rows a picture
    LampUniforms lamps[most_lamps];
    Row           rays, rays_jitter;
    std::uint32_t rays_seed[4]{};
    Row           ball_rule;
    Row           ball_places[8];
    Row           lamp_draw[most_lamps];
    Row           edges;
    Row           of_instants;  // x: how many pictures are added (`Options::instants`); y: which this is, mod 16; z: the places each asks of a ball; w: which this is
};
// What the passes that draw no colour ask of a draw's material (the shaders' `Whole`).
struct WholeUniforms {
    Row picture;  // the base picture: xy its width and height, z how many sizes (0: none)
    Row cut;      // x: the cut (0: whole); y: how much the surface hides; z: 1 — seen from both sides; w: 1 — its place mirrors it
    Row placing_across{1, 0, 0, 0}, placing_down{0, 1, 0, 0};  // how the picture is laid over the surface (across's w: 1 by the second set)
};
// A shadow view's question of a caster (the shader's `Casting`).
struct CastingUniforms {
    Row at_range, picture, cut;
    Row placing_across{1, 0, 0, 0}, placing_down{0, 1, 0, 0};
};
Row row_of(const Mat4& matrix, int row) { return {matrix.at(0, row), matrix.at(1, row), matrix.at(2, row), matrix.at(3, row)}; }
Row of(Vec3 value, float last = 0) { return {value.x, value.y, value.z, last}; }
// A placing's two rows as the shaders take them: across, its w 1 where the picture goes by the second set; down.
Row across_of(const Placing& placing) { return of(placing.across, placing.set ? 1.0f : 0.0f); }
Row down_of(const Placing& placing) { return of(placing.down); }

// A frame's jitter: every corner moved by so much of a pixel — in clip space, by so much of its own w.
Mat4 aside_of(math::Vec2 jitter, std::uint32_t width, std::uint32_t height) {
    Mat4 aside;
    if (width > 0 && height > 0) aside.at(3, 0) = 2.0f * jitter.x / static_cast<float>(width), aside.at(3, 1) = -2.0f * jitter.y / static_cast<float>(height);
    return aside;
}

// How a pass cuts what is beyond the view's far end. The device's far plane is put beyond the view's — what the eye sees
// keeps the half of the depth's range on its side — and a pixel past the half is not drawn: where a device's own far plane
// cuts a triangle is as exact as the device makes it (on one, the far edge of a floor fell a pixel's row differently in a
// few frames of sixteen), and a pixel's depth is worked out at the pixel on every device, as the reference works out its
// cut. A view with no far end has nothing to cut, and keeps the whole of the depth's range: reversed, that is what tells
// two faces far off apart. Nor does a pass that looks at a pixel in four places cut by its middle: the device's plane does.
struct FarCut {
    Mat4  further;    // after the projection
    float way = 1;    // for the shaders: past the half which way (1 or −1); 2 or −2: no cut is theirs to make
};
FarCut far_cut(const Mat4& projection, bool reversed, bool many = false) {
    const bool endless = reversed && projection.at(2, 2) == 0 && projection.at(2, 3) != 0;
    if (endless || many) return {.way = reversed ? -2.0f : 2.0f};
    FarCut out{.way = reversed ? -1.0f : 1.0f};
    out.further.at(2, 2) = 0.5f;
    if (reversed) out.further.at(3, 2) = 0.5f;
    return out;
}

constexpr std::array<rhi::VertexAttribute, 6> attributes{rhi::VertexAttribute{0, rhi::VertexFormat::float3, 0},  rhi::VertexAttribute{1, rhi::VertexFormat::float3, 12},
                                                         rhi::VertexAttribute{2, rhi::VertexFormat::float2, 24}, rhi::VertexAttribute{3, rhi::VertexFormat::float4, 32},
                                                         rhi::VertexAttribute{4, rhi::VertexFormat::float2, 48}, rhi::VertexAttribute{5, rhi::VertexFormat::float4, 56}};
// The velocity's second stream: where each corner was a frame ago — a bent mesh's last corners, else its own.
constexpr std::array<rhi::VertexAttribute, 1> was_attributes{rhi::VertexAttribute{6, rhi::VertexFormat::float3, 0}};

// A number as a device's half float (rgba16_float): the nearest it has, what is too large its largest.
std::uint16_t half_of(float value) noexcept {
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
    const std::uint32_t sign = (bits >> 16) & 0x8000u;
    const std::int32_t exponent = static_cast<std::int32_t>((bits >> 23) & 0xffu) - 127 + 15;
    const std::uint32_t mantissa = bits & 0x7fffffu;
    if (exponent <= 0) {
        if (exponent < -10) return static_cast<std::uint16_t>(sign);
        const std::uint32_t whole = (mantissa | 0x800000u) >> (1 - exponent);
        return static_cast<std::uint16_t>(sign | ((whole + 0x1000u) >> 13));
    }
    if (exponent >= 31) return static_cast<std::uint16_t>(sign | 0x7bffu);
    return static_cast<std::uint16_t>((sign | (static_cast<std::uint32_t>(exponent) << 10) | (mantissa >> 13)) + ((mantissa >> 12) & 1u));
}

}  // namespace

rhi::ShaderFormats Pass::shader_formats() noexcept { return shaders::mesh::mesh_vs.formats(); }

rhi::Result<Pass::Looked> Pass::looked(rhi::Device& device, rhi::GraphicsPipelineDesc desc, std::uint32_t most) {
    desc.samples = 1;
    const auto one = device.create(desc);
    if (!one) return std::unexpected(one.error());
    Looked out{*one, mlibs::rhi::GraphicsPipeline{}};
    if (most > 1) {
        desc.samples = most;
        const auto four = device.create(desc);
        if (!four) {
            device.destroy(*one);
            return std::unexpected(four.error());
        }
        out[1] = *four;
    }
    return out;
}

void Pass::destroy(rhi::Device& device, Looked& held) noexcept {
    for (const rhi::GraphicsPipeline made : held)
        if (made) device.destroy(made);
    held = {};
}

rhi::Result<Pass> Pass::make(rhi::Device& device, bool reversed_depth, bool light, std::uint32_t samples) {
    const rhi::Format shown_as = light ? rhi::Format::rgba16_float : rhi::Format::rgba8_unorm;
    // Four looks: on targets the pass keeps, their mean — of the light too, as the reference's — in the colour given.
    samples = samples >= 4 && device.caps().max_samples >= 4 ? 4 : 1;
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
    auto ids = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::ids::ids_vs,
                                                       .fragment = &shaders::ids::ids_fs,
                                                       .vertex_buffers = layout,
                                                       .target = rhi::Format::r32_uint,
                                                       .blend = rhi::Blend::replace(),
                                                       .depth_target = rhi::Format::d32_float,
                                                       .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                       .label = "mrender.mesh.ids"});
    if (!ids) return std::unexpected(ids.error());
    auto sky = looked(device, {.vertex = &shaders::sky::sky_vs,
                               .fragment = &shaders::sky::sky_fs,
                               .vertex_buffers = layout,
                               .target = shown_as,
                               .blend = rhi::Blend::replace(),
                               .depth_target = rhi::Format::d32_float,
                               .depth = {.test = false, .write = false},
                               .label = "mrender.mesh.sky"},
                      samples);
    auto cover = device.create(rhi::BufferDesc{3 * sizeof(Corner), rhi::BufferUsage::vertex, "mrender.mesh.cover"});
    auto shadow = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::shadow::shadow_vs,
                                                          .fragment = &shaders::shadow::shadow_fs,
                                                          .vertex_buffers = layout,
                                                          .target = rhi::Format::r32_float,
                                                          .blend = rhi::Blend::replace(),
                                                          .depth_target = rhi::Format::d32_float,
                                                          .depth = {.test = true, .write = true, .compare = rhi::Compare::less},
                                                          .label = "mrender.mesh.shadow"});
    auto lamp_shadow = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::shadow::lamp_vs,
                                                               .fragment = &shaders::shadow::lamp_fs,
                                                               .vertex_buffers = layout,
                                                               .target = rhi::Format::r32_float,
                                                               .blend = rhi::Blend::replace(),
                                                               .depth_target = rhi::Format::d32_float,
                                                               .depth = {.test = true, .write = true, .compare = rhi::Compare::less},
                                                               .label = "mrender.mesh.shadow.lamp"});
    auto who = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::ids::ids_vs,
                                                       .fragment = &shaders::ids::who_fs,
                                                       .vertex_buffers = layout,
                                                       .target = rhi::Format::r32_float,
                                                       .blend = rhi::Blend::replace(),
                                                       .depth_target = rhi::Format::d32_float,
                                                       .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                       .label = "mrender.mesh.who"});
    const std::array<rhi::VertexBufferLayout, 2> moving{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}, rhi::VertexBufferLayout{sizeof(Corner), false, was_attributes}};
    auto velocity = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::velocity::velocity_vs,
                                                            .fragment = &shaders::velocity::velocity_fs,
                                                            .vertex_buffers = moving,
                                                            .target = rhi::Format::rgba16_float,
                                                            .blend = rhi::Blend::replace(),
                                                            .depth_target = rhi::Format::d32_float,
                                                            .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                            .label = "mrender.mesh.velocity"});
    // Both of them in one drawing of the scene, where the device has two colour targets a pass.
    const std::array<rhi::MoreTarget, 1> and_who{rhi::MoreTarget{rhi::Format::r32_float, rhi::Blend::replace()}};
    rhi::Result<rhi::GraphicsPipeline> velocity_who = rhi::GraphicsPipeline{};
    if (device.caps().max_color_targets >= 2)
        velocity_who = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::velocity::velocity_vs,
                                                               .fragment = &shaders::velocity::velocity_who_fs,
                                                               .vertex_buffers = moving,
                                                               .target = rhi::Format::rgba16_float,
                                                               .blend = rhi::Blend::replace(),
                                                               .depth_target = rhi::Format::d32_float,
                                                               .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                               .more_targets = and_who,
                                                               .label = "mrender.mesh.velocity-who"});
    auto surface = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::ids::ids_vs,
                                                           .fragment = &shaders::ids::surface_fs,
                                                           .vertex_buffers = layout,
                                                           .target = rhi::Format::rgba16_float,
                                                           .blend = rhi::Blend::replace(),
                                                           .depth_target = rhi::Format::d32_float,
                                                           .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                           .label = "mrender.mesh.surface"});
    // How deep what stops the eye is, as the reference has it (`record_depth`).
    auto depth_only = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::ids::ids_vs,
                                                              .fragment = &shaders::ids::depth_fs,
                                                              .vertex_buffers = layout,
                                                              .target = rhi::Format::r32_float,
                                                              .blend = rhi::Blend::replace(),
                                                              .depth_target = rhi::Format::d32_float,
                                                              .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                              .label = "mrender.mesh.depth"});
    // The light of what is whole at every size, for the surfaces that let light through.
    rhi::Result<rhi::GraphicsPipeline> drawn = rhi::GraphicsPipeline{}, halved = rhi::GraphicsPipeline{};
    if (light) {
        drawn = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::behind::behind_vs,
                                                        .fragment = &shaders::behind::drawn_fs,
                                                        .vertex_buffers = layout,
                                                        .target = rhi::Format::rgba16_float,
                                                        .blend = rhi::Blend::replace(),
                                                        .label = "mrender.mesh.behind.drawn"});
        halved = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::behind::behind_vs,
                                                         .fragment = &shaders::behind::halved_fs,
                                                         .vertex_buffers = layout,
                                                         .target = rhi::Format::rgba16_float,
                                                         .blend = rhi::Blend::replace(),
                                                         .label = "mrender.mesh.behind.halved"});
    }
    // A picture's size onto its tile of the sheet of the materials' other pictures.
    auto tiled = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::behind::behind_vs,
                                                        .fragment = &shaders::behind::tiled_fs,
                                                        .vertex_buffers = layout,
                                                        .target = rhi::Format::rgba16_float,
                                                        .blend = rhi::Blend::replace(),
                                                        .label = "mrender.mesh.more.tiled"});
    // The far sides of the solids that let light through: the nearest face turned away at each pixel.
    rhi::Result<rhi::GraphicsPipeline> solid = rhi::GraphicsPipeline{};
    if (light)
        solid = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::ids::ids_vs,
                                                        .fragment = &shaders::ids::solid_fs,
                                                        .vertex_buffers = layout,
                                                        .target = rhi::Format::rgba16_float,
                                                        .blend = rhi::Blend::replace(),
                                                        .depth_target = rhi::Format::d32_float,
                                                        .depth = {.test = true, .write = true, .compare = reversed_depth ? rhi::Compare::greater : rhi::Compare::less},
                                                        .label = "mrender.mesh.behind.solid"});
    // The resolved light of what is whole onto four looks again, for what lets light through to be tried against each
    // look's depth and resolved with it.
    rhi::Result<rhi::GraphicsPipeline> again = rhi::GraphicsPipeline{};
    if (light && samples > 1)
        again = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::laid::laid_vs,
                                                        .fragment = &shaders::laid::laid_fs,
                                                        .vertex_buffers = layout,
                                                        .target = rhi::Format::rgba16_float,
                                                        .blend = rhi::Blend::replace(),
                                                        .depth_target = rhi::Format::d32_float,
                                                        .depth = {.test = false, .write = false},
                                                        .samples = samples,
                                                        .label = "mrender.mesh.looks.again"});
    auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
    // A material's picture: between four texels, between two levels, repeating.
    auto pictures = device.create(rhi::SamplerDesc{rhi::Filter::linear, rhi::Filter::linear, rhi::AddressMode::repeat, rhi::AddressMode::repeat, rhi::Filter::linear});
    auto no_shadow = device.create(rhi::TextureDesc{rhi::Format::r32_float, 1, 1, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.no-shadow"});
    auto shares = device.create(rhi::TextureDesc{.format = rhi::Format::rgba16_float, .width = static_cast<std::uint32_t>(share_table_side), .height = static_cast<std::uint32_t>(share_table_side), .usage = rhi::TextureUsage::sampled, .label = "mrender.mesh.shares"});
    auto share_between = device.create(rhi::SamplerDesc{rhi::Filter::linear, rhi::Filter::linear, rhi::AddressMode::clamp, rhi::AddressMode::clamp});
    Pass pass;
    pass.device_ = &device, pass.ids_pipeline_ = *ids, pass.reversed_ = reversed_depth, pass.light_ = light, pass.samples_ = samples;
    if (sky) pass.sky_pipeline_ = *sky;
    if (cover) pass.cover_ = *cover;
    if (shadow) pass.shadow_pipeline_ = *shadow;
    if (lamp_shadow) pass.lamp_shadow_pipeline_ = *lamp_shadow;
    if (who) pass.who_pipeline_ = *who;
    if (velocity) pass.velocity_pipeline_ = *velocity;
    if (velocity_who) pass.velocity_who_pipeline_ = *velocity_who;
    if (surface) pass.surface_pipeline_ = *surface;
    if (depth_only) pass.depth_pipeline_ = *depth_only;
    if (again) pass.again_pipeline_ = *again;
    if (drawn) pass.behind_.drawn = *drawn;
    if (halved) pass.behind_.halved = *halved;
    if (solid) pass.behind_.solid = *solid;
    if (tiled) pass.more_.tiled = *tiled;
    if (nearest) pass.nearest_ = *nearest;
    if (pictures) pass.pictures_ = *pictures;
    if (no_shadow) pass.no_shadow_ = *no_shadow;
    if (shares) pass.shares_ = *shares;
    if (share_between) pass.share_between_ = *share_between;
    if (!sky) return std::unexpected(sky.error());  // `pass` releases what was made
    if (!cover) return std::unexpected(cover.error());
    if (!shadow) return std::unexpected(shadow.error());
    if (!lamp_shadow) return std::unexpected(lamp_shadow.error());
    if (!who) return std::unexpected(who.error());
    if (!velocity) return std::unexpected(velocity.error());
    if (!velocity_who) return std::unexpected(velocity_who.error());
    if (!surface) return std::unexpected(surface.error());
    if (!depth_only) return std::unexpected(depth_only.error());
    if (!again) return std::unexpected(again.error());
    if (!drawn) return std::unexpected(drawn.error());
    if (!halved) return std::unexpected(halved.error());
    if (!nearest) return std::unexpected(nearest.error());
    if (!no_shadow) return std::unexpected(no_shadow.error());
    if (!shares) return std::unexpected(shares.error());
    if (!share_between) return std::unexpected(share_between.error());
    // One triangle past the picture's corners covers it.
    const std::array<Corner, 3> corners{Corner{{-1, -1, 0}, {}}, Corner{{3, -1, 0}, {}}, Corner{{-1, 3, 0}, {}}};
    rhi::CommandList list;
    list.upload(*cover, 0, std::span<const Corner>(corners));
    pass.keep_shares(list, false);
    list.begin_render({*no_shadow, rhi::LoadOp::clear, {1, 0, 0, 1}});
    list.end_render();
    auto submitted = device.submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    if (auto waited = device.wait(*submitted); !waited) return std::unexpected(waited.error());
    return pass;
}
Pass::Pass(Pass&& other) noexcept = default;
Pass& Pass::operator=(Pass&& other) noexcept {
    if (this != &other) {
        std::destroy_at(this);  // releases what it holds
        std::construct_at(this, std::move(other));
    }
    return *this;
}
Pass::~Pass() { release(); }
bool Pass::looks(std::uint32_t width, std::uint32_t height) {
    if (many_colour_ && many_width_ == width && many_height_ == height) return true;
    for (rhi::Texture* one : {&many_colour_, &many_depth_, &many_kept_}) {
        if (*one) device_->destroy(*one);
        *one = {};
    }
    const auto colour = device_->create(rhi::TextureDesc{.format = light_ ? rhi::Format::rgba16_float : rhi::Format::rgba8_unorm, .width = width, .height = height, .usage = rhi::TextureUsage::color_target, .label = "mrender.mesh.looks", .samples = samples_});
    const auto depth = device_->create(rhi::TextureDesc{.format = rhi::Format::d32_float, .width = width, .height = height, .usage = rhi::TextureUsage::depth_target, .label = "mrender.mesh.looks.depth", .samples = samples_});
    if (colour) many_colour_ = *colour;
    if (depth) many_depth_ = *depth;
    bool kept = true;
    if (light_) {
        const auto copy = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.looks.kept"});
        if (copy) many_kept_ = *copy;
        kept = copy.has_value();
    }
    // A size is kept once all of it is there: what could not be made is made the next time.
    const bool made = colour && depth && kept;
    many_width_ = made ? width : 0, many_height_ = made ? height : 0;
    return made;
}
void Pass::release() noexcept {
    if (!device_) return;
    if (many_colour_) device_->destroy(many_colour_);
    if (many_depth_) device_->destroy(many_depth_);
    if (many_kept_) device_->destroy(many_kept_);
    drop_meshes();
    if (mover_) device_->destroy(mover_);
    mover_ = {};
    for (const Sheet& sheet : textures_)
        if (sheet.texture) device_->destroy(sheet.texture);
    textures_.clear();
    destroy(*device_, pipeline_);
    if (ids_pipeline_) device_->destroy(ids_pipeline_);
    destroy(*device_, sky_pipeline_);
    if (cover_) device_->destroy(cover_);
    if (shadow_pipeline_) device_->destroy(shadow_pipeline_);
    if (lamp_shadow_pipeline_) device_->destroy(lamp_shadow_pipeline_);
    if (who_pipeline_) device_->destroy(who_pipeline_);
    if (velocity_pipeline_) device_->destroy(velocity_pipeline_);
    if (velocity_who_pipeline_) device_->destroy(velocity_who_pipeline_);
    if (surface_pipeline_) device_->destroy(surface_pipeline_);
    if (through_pipeline_) device_->destroy(through_pipeline_);
    if (deep_pipeline_) device_->destroy(deep_pipeline_);
    if (depth_pipeline_) device_->destroy(depth_pipeline_);
    if (under_pipeline_) device_->destroy(under_pipeline_);
    if (laid_pipeline_) device_->destroy(laid_pipeline_);
    if (again_pipeline_) device_->destroy(again_pipeline_);
    if (nearest_) device_->destroy(nearest_);
    if (pictures_) device_->destroy(pictures_);
    if (no_shadow_) device_->destroy(no_shadow_);
    if (shares_) device_->destroy(shares_);
    if (share_between_) device_->destroy(share_between_);
    destroy(*device_, about_sky_);
    destroy(*device_, rays_.pipeline);
    if (rays_.ahead) device_->destroy(rays_.ahead);
    if (rays_.through) device_->destroy(rays_.through);
    for (const rhi::Buffer made : {rays_.nodes, rays_.triangles, rays_.corners, rays_.things})
        if (made) device_->destroy(made);
    rays_.pipeline = {}, rays_.ahead = {}, rays_.through = {}, rays_.nodes = {}, rays_.triangles = {}, rays_.corners = {}, rays_.things = {};
    rays_.node_room = rays_.triangle_room = rays_.thing_room = 0, rays_.unable = false, rays_.meshes.clear();
    for (rhi::Sampler& one : edged_) {
        if (one) device_->destroy(one);
        one = {};
    }
    shares_ = {}, share_between_ = {}, about_sky_ = {};
    destroy(*device_, about_.pipeline);
    if (about_.through) device_->destroy(about_.through);
    if (about_.sheet) device_->destroy(about_.sheet);
    if (about_.between) device_->destroy(about_.between);
    about_.pipeline = {}, about_.through = {}, about_.sheet = {}, about_.between = {};
    if (behind_.drawn) device_->destroy(behind_.drawn);
    if (behind_.halved) device_->destroy(behind_.halved);
    if (behind_.sheet) device_->destroy(behind_.sheet);
    if (behind_.scratch) device_->destroy(behind_.scratch);
    behind_.drawn = {}, behind_.halved = {}, behind_.sheet = {}, behind_.scratch = {}, behind_.width = 0, behind_.height = 0;
    if (behind_.solid) device_->destroy(behind_.solid);
    for (const rhi::Texture made : {behind_.whole, behind_.far_sides, behind_.depth})
        if (made) device_->destroy(made);
    behind_.solid = {}, behind_.whole = {}, behind_.far_sides = {}, behind_.depth = {}, behind_.solid_width = 0, behind_.solid_height = 0;
    if (more_.tiled) device_->destroy(more_.tiled);
    if (more_.sheet) device_->destroy(more_.sheet);
    more_.tiled = {}, more_.sheet = {}, more_.width = 0, more_.height = 0, more_.tiles.clear(), more_.wanted.clear();
    device_ = nullptr;
}

void Pass::drop(const Loaded& mesh) noexcept {
    for (const rhi::Buffer made : {mesh.corners, mesh.indices, mesh.before, mesh.moves ? mesh.moves->rest : rhi::Buffer{}, mesh.moves ? mesh.moves->targets : rhi::Buffer{},
                                   mesh.moves ? mesh.moves->shares : rhi::Buffer{}, mesh.moves ? mesh.moves->pose : rhi::Buffer{}})
        if (made) device_->destroy(made);
}
void Pass::drop_meshes() noexcept {
    for (const Loaded& mesh : meshes_) drop(mesh);
    meshes_.clear();
}

namespace {
// Whether triangles that meet at a vertex share its corner. A mesh without normals takes each face's own, and an
// index of no vertex is a corner at nowhere: theirs are a triangle's three.
bool shares(const mlibs::geom::Mesh& mesh) {
    const std::size_t vertices = mesh.positions.size();
    return vertices > 0 && mesh.normals.size() >= vertices && std::ranges::all_of(mesh.indices, [&](std::uint32_t vertex) { return vertex < vertices; });
}

// A mesh's corners as the device takes them: its vertices, or (not shared) a triangle's three, with the mesh's
// normals or the face's.
void corners_of(const mlibs::geom::Mesh& mesh, bool shared, std::vector<Corner>& corners) {
    const auto corner = [&](std::uint32_t vertex, Vec3 at, Vec3 normal) -> Corner {
        const math::Vec2 uv = vertex < mesh.uvs.size() ? mesh.uvs[vertex] : math::Vec2{0, 0};
        const math::Vec4 tangent = vertex < mesh.tangents.size() ? mesh.tangents[vertex] : math::Vec4{0, 0, 0, 0};
        const math::Vec2 second = vertex < mesh.second_uvs.size() ? mesh.second_uvs[vertex] : math::Vec2{0, 0};
        const math::Vec4 colour = vertex < mesh.colours.size() ? mesh.colours[vertex] : math::Vec4{1, 1, 1, 1};
        return {{at.x, at.y, at.z}, {normal.x, normal.y, normal.z}, {uv.x, uv.y}, {tangent.x, tangent.y, tangent.z, tangent.w}, {second.x, second.y}, {colour.x, colour.y, colour.z, colour.w}};
    };
    if (shared) {
        corners.resize(mesh.positions.size());
        for (std::uint32_t vertex = 0; vertex < corners.size(); ++vertex) corners[vertex] = corner(vertex, mesh.positions[vertex], mesh.normals[vertex]);
        return;
    }
    corners.clear();
    for (std::size_t first = 0; first + 2 < mesh.indices.size(); first += 3) {
        std::array<Vec3, 3> at{};
        for (std::size_t which = 0; which < 3; ++which) at[which] = mesh.indices[first + which] < mesh.positions.size() ? mesh.positions[mesh.indices[first + which]] : Vec3{};
        const Vec3 face = math::cross(at[1] - at[0], at[2] - at[0]);
        for (std::size_t which = 0; which < 3; ++which) {
            const std::uint32_t vertex = mesh.indices[first + which];
            corners.push_back(corner(vertex, at[which], vertex < mesh.normals.size() ? mesh.normals[vertex] : face));
        }
    }
}
}  // namespace

rhi::Result<void> Pass::bend(rhi::CommandList& list, std::uint32_t which, const mlibs::geom::ClusteredMesh& mesh) {
    if (which >= meshes_.size() || !meshes_[which].corners) return rhi::fail(rhi::Errc::invalid, mlibs::message::format("mesh {} is not loaded", which));
    Loaded& loaded = meshes_[which];
    if (mesh.mesh.indices.size() / 3 * 3 != loaded.count || (loaded.shared && (mesh.mesh.positions.size() != loaded.vertices || mesh.mesh.normals.size() < loaded.vertices)))
        return rhi::fail(rhi::Errc::invalid, mlibs::message::format("mesh {} was loaded with {} vertices and {} indices and is given {} and {}: a moved mesh has its rest's triangles", which,
                                                                    loaded.vertices, loaded.count, mesh.mesh.positions.size(), mesh.mesh.indices.size()));
    corners_of(mesh.mesh, loaded.shared, bent_);
    if (auto turned = turn_over(loaded); !turned) return turned;
    list.upload(loaded.corners, 0, std::span<const Corner>(bent_));
    if (loaded.clusters.size() == mesh.clusters.size()) std::ranges::copy(mesh.clusters, loaded.clusters.begin());
    else loaded.clusters = mesh.clusters;
    return {};
}

// Two buffers in turn: the last frame's corners stay as they were, for the velocity, and the other is written.
rhi::Result<void> Pass::turn_over(Loaded& loaded) {
    if (!loaded.before) {
        const bool written = loaded.moves && loaded.moves->rest;  // by the device itself, whichever way it is moved first
        const rhi::BufferUsage usage = written ? rhi::BufferUsage::vertex | rhi::BufferUsage::compute_write : rhi::BufferUsage::vertex;
        const std::uint32_t corners = loaded.shared ? loaded.vertices : loaded.count;
        auto made = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(corners * sizeof(Corner)), usage, "mrender.mesh.corners.before"});
        if (!made) return std::unexpected(made.error());
        loaded.before = *made;
    }
    std::swap(loaded.corners, loaded.before);
    loaded.bent = true;
    return {};
}

rhi::Result<void> Pass::ready_to_move(rhi::CommandList& list, Loaded& loaded, const mlibs::geom::ClusteredMesh& mesh, std::span<const Corner> corners) {
    const mlibs::geom::Mesh& rest = mesh.mesh;
    const std::size_t count = rest.positions.size(), targets = rest.targets.size();
    const bool jointed = rest.joints.size() == count && rest.weights.size() == count && count > 0;
    if (targets == 0 && !jointed) return {};
    auto made = std::make_unique<Moves>();
    made->count = static_cast<std::uint32_t>(targets);
    for (const mlibs::geom::MorphTarget& target : rest.targets) made->normals = made->normals || (!target.normals.empty() && !rest.normals.empty()), made->tangents = made->tangents || (!target.tangents.empty() && !rest.tangents.empty());
    made->per_move = 3 + (made->normals ? 3 : 0) + (made->tangents ? 3 : 0);
    if (jointed)
        for (std::size_t corner = 0; corner < count; ++corner)
            for (const std::uint16_t joint : rest.joints[corner]) made->joints = std::max<std::uint32_t>(made->joints, joint + 1u);
    const auto here = [&] {  // moved on this side: the mesh kept
        made->mesh = std::make_unique<mlibs::geom::ClusteredMesh>(mesh);
        loaded.moves = std::move(made);
        return rhi::Result<void>{};
    };
    const std::uint64_t moved_floats = std::uint64_t{targets} * count * made->per_move;
    if (!device_->caps().compute || !loaded.shared || count > 65535u * 64u || moved_floats * sizeof(float) > std::numeric_limits<std::int32_t>::max()) return here();
    if (!mover_) {
        auto pipeline = device_->create(rhi::ComputePipelineDesc{&shaders::moved::moved, "mrender.mesh.moved"});
        if (!pipeline) return std::unexpected(pipeline.error());
        mover_ = *pipeline;
    }
    const auto filled = [&]<class Word>(rhi::Buffer& into, std::span<const Word> words, std::string_view label) -> rhi::Result<void> {
        auto buffer = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(words.size_bytes()), rhi::BufferUsage::compute_read, label});
        if (!buffer) return std::unexpected(buffer.error());
        into = *buffer;
        list.upload(into, 0, words);
        return {};
    };
    loaded.moves = std::move(made);  // from here what is made is let go with the mesh
    Moves& moves = *loaded.moves;
    if (auto done = filled(moves.rest, corners, "mrender.mesh.rest"); !done) return done;
    if (targets > 0) {
        std::vector<float> words;
        words.reserve(moved_floats);
        const auto put = [&](const std::vector<Vec3>& kind, std::size_t corner) {
            const Vec3 move = corner < kind.size() ? kind[corner] : Vec3{};
            words.insert(words.end(), {move.x, move.y, move.z});
        };
        for (const mlibs::geom::MorphTarget& target : rest.targets)
            for (std::size_t corner = 0; corner < count; ++corner) {
                put(target.positions, corner);
                if (moves.normals) put(target.normals, corner);
                if (moves.tangents) put(target.tangents, corner);
            }
        if (auto done = filled(moves.targets, std::span<const float>(words), "mrender.mesh.targets"); !done) return done;
    }
    if (jointed) {
        std::vector<std::uint32_t> words;
        words.reserve(count * 6);
        for (std::size_t corner = 0; corner < count; ++corner) {
            const auto& joints = rest.joints[corner];
            const math::Vec4 share = rest.weights[corner];
            words.insert(words.end(), {joints[0] | std::uint32_t{joints[1]} << 16, joints[2] | std::uint32_t{joints[3]} << 16, std::bit_cast<std::uint32_t>(share.x), std::bit_cast<std::uint32_t>(share.y),
                                       std::bit_cast<std::uint32_t>(share.z), std::bit_cast<std::uint32_t>(share.w)});
        }
        if (auto done = filled(moves.shares, std::span<const std::uint32_t>(words), "mrender.mesh.shares"); !done) return done;
    }
    auto pose = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>((targets * 2 + std::size_t{moves.joints} * 12) * sizeof(std::uint32_t)), rhi::BufferUsage::compute_read, "mrender.mesh.pose"});
    if (!pose) return std::unexpected(pose.error());
    moves.pose = *pose;

    moves.clusters = mesh.clusters;
    moves.reach.assign(mesh.clusters.size() * targets, 0.0f);
    moves.anywhere.assign(mesh.clusters.size(), false);
    std::vector<bool> holds(moves.joints);
    for (std::size_t which = 0; which < mesh.clusters.size(); ++which) {
        const mlibs::geom::Cluster& cluster = mesh.clusters[which];
        const std::span<const std::uint32_t> vertices(rest.indices.data() + cluster.first_index, std::size_t{cluster.triangle_count} * 3);
        for (std::size_t target = 0; target < targets; ++target) {
            const std::vector<Vec3>& by = rest.targets[target].positions;
            float furthest = 0;
            if (!by.empty())
                for (const std::uint32_t vertex : vertices) furthest = std::max(furthest, math::dot(by[vertex], by[vertex]));
            moves.reach[which * targets + target] = std::sqrt(furthest);
        }
        moves.first.push_back(static_cast<std::uint32_t>(moves.held.size()));
        if (!jointed) continue;
        std::ranges::fill(holds, false);
        for (const std::uint32_t vertex : vertices) {
            const math::Vec4 share = rest.weights[vertex];
            const std::array<float, 4> each{share.x, share.y, share.z, share.w};
            for (std::size_t slot = 0; slot < 4; ++slot)
                if (each[slot] != 0) holds[rest.joints[vertex][slot]] = true;
            // Between its joints' places only where its shares are 1 together, none below 0.
            if (std::abs(share.x + share.y + share.z + share.w - 1) > 1e-3f || std::ranges::min(each) < 0) moves.anywhere[which] = true;
        }
        for (std::size_t joint = 0; joint < holds.size(); ++joint)
            if (holds[joint]) moves.held.push_back(static_cast<std::uint16_t>(joint));
    }
    moves.first.push_back(static_cast<std::uint32_t>(moves.held.size()));
    return {};
}

rhi::Result<void> Pass::pose(rhi::CommandList& list, std::uint32_t which, std::span<const float> weights, std::span<const Mat4> skin) {
    if (which >= meshes_.size() || !meshes_[which].corners) return rhi::fail(rhi::Errc::invalid, mlibs::message::format("mesh {} is not loaded", which));
    Loaded& loaded = meshes_[which];
    if (!loaded.moves) return rhi::fail(rhi::Errc::invalid, mlibs::message::format("mesh {} was loaded with no targets and no joints: nothing moves it but `bend`", which));
    Moves& moves = *loaded.moves;
    if (moves.mesh) {
        if (!moves.morphed) moves.morphed = std::make_unique<mlibs::geom::ClusteredMesh>(), moves.bent = std::make_unique<mlibs::geom::ClusteredMesh>();
        const mlibs::geom::ClusteredMesh* made = moves.mesh.get();
        if (moves.count > 0) morph(*made, weights, *moves.morphed, room_), made = moves.morphed.get();
        if (!skin.empty() && moves.joints > 0) mesh::bend(*made, skin, *moves.bent, room_), made = moves.bent.get();
        return bend(list, which, *made);
    }
    if (auto turned = turn_over(loaded); !turned) return turned;
    // The targets with a weight, and a matrix a joint that holds a corner.
    pose_.clear();
    const std::size_t targets = std::min<std::size_t>(moves.count, weights.size());
    for (std::uint32_t target = 0; target < targets; ++target)
        if (weights[target] != 0) pose_.push_back(target), pose_.push_back(std::bit_cast<std::uint32_t>(weights[target]));
    const std::uint32_t active = static_cast<std::uint32_t>(pose_.size() / 2), joints = static_cast<std::uint32_t>(std::min<std::size_t>(moves.joints, skin.size()));
    for (std::uint32_t joint = 0; joint < joints; ++joint)
        for (std::size_t column = 0; column < 4; ++column)
            for (std::size_t row = 0; row < 3; ++row) pose_.push_back(std::bit_cast<std::uint32_t>(skin[joint].at(column, row)));
    if (!pose_.empty()) list.upload(moves.pose, 0, std::span<const std::uint32_t>(pose_));
    struct Params {
        std::uint32_t count, targets, per_move, normals, tangents, joints, pad0, pad1;
    };
    const Params params{loaded.vertices, active, moves.per_move, moves.normals ? 1u : 0u, moves.tangents ? 1u : 0u, joints, 0, 0};
    const std::array writes{loaded.corners};
    list.begin_compute({}, writes);
    list.set_pipeline(mover_);
    list.bind_storage(rhi::Stage::compute, 0, moves.rest);
    list.bind_storage(rhi::Stage::compute, 1, moves.targets ? moves.targets : moves.rest);  // not read where there is none
    list.bind_storage(rhi::Stage::compute, 2, moves.shares ? moves.shares : moves.rest);
    list.bind_storage(rhi::Stage::compute, 3, moves.pose);
    list.push_uniforms(rhi::Stage::compute, 0, params);
    list.dispatch((loaded.vertices + 63) / 64, 1);
    list.end_compute();

    // Where its clusters may be now: at rest, as they are; morphed, wider by what the weights take their corners;
    // bent, about where each joint that holds them takes them (a corner is between those).
    loaded.clusters.assign(moves.clusters.begin(), moves.clusters.end());
    if (active == 0 && joints == 0) return {};
    struct Taken {
        Mat4  by;
        float stretch;
    };
    const auto stretch_of = [](const Mat4& by) {  // the most it lengthens any direction by, or a little more
        const std::array<Vec3, 3> column{Vec3{by.at(0, 0), by.at(0, 1), by.at(0, 2)}, Vec3{by.at(1, 0), by.at(1, 1), by.at(1, 2)}, Vec3{by.at(2, 0), by.at(2, 1), by.at(2, 2)}};
        float most = 0;
        for (std::size_t one = 0; one < 3; ++one) most = std::max(most, std::abs(math::dot(column[one], column[0])) + std::abs(math::dot(column[one], column[1])) + std::abs(math::dot(column[one], column[2])));
        return std::sqrt(most);
    };
    for (std::size_t each = 0; each < loaded.clusters.size(); ++each) {
        mlibs::geom::Cluster& cluster = loaded.clusters[each];
        cluster.cone_axis = {0, 0, 1}, cluster.cone_cutoff = 2;
        for (std::uint32_t target = 0; target < active; ++target) cluster.bounds.radius += std::abs(std::bit_cast<float>(pose_[target * 2 + 1])) * moves.reach[each * moves.count + pose_[target * 2]];
        if (joints == 0) continue;
        mlibs::geom::Box3 about;
        bool anywhere = moves.anywhere[each];
        for (std::uint32_t at = moves.first[each]; at < moves.first[each + 1]; ++at) {
            const std::uint16_t joint = moves.held[at];
            if (joint >= joints) {
                anywhere = true;
                break;
            }
            const Vec3 centre = math::point(skin[joint], cluster.bounds.centre);
            const float radius = cluster.bounds.radius * stretch_of(skin[joint]) * 1.001f;
            const Vec3 out{radius, radius, radius};
            about.grow(centre - out), about.grow(centre + out);
        }
        if (anywhere) cluster.bounds.radius = std::numeric_limits<float>::infinity();
        else cluster.bounds = {about.centre(), math::length(about.high - about.centre())};
    }
    return {};
}

rhi::Result<void> Pass::put(rhi::CommandList& list, Loaded& into, const mlibs::geom::ClusteredMesh& given) {
    const mlibs::geom::Mesh& mesh = given.mesh;
    const std::uint32_t count = static_cast<std::uint32_t>(mesh.indices.size() / 3 * 3);
    if (count == 0) return {};
    std::vector<Corner> corners;
    const bool shared = shares(mesh);
    corners_of(mesh, shared, corners);
    // Corners the device itself may move are written by a compute pass.
    const bool moves = shared && device_->caps().compute && (!mesh.targets.empty() || !mesh.joints.empty());
    const rhi::BufferUsage usage = moves ? rhi::BufferUsage::vertex | rhi::BufferUsage::compute_write : rhi::BufferUsage::vertex;
    auto buffer = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(corners.size() * sizeof(Corner)), usage, "mrender.mesh.corners"});
    if (!buffer) return std::unexpected(buffer.error());
    // Which corner each of the triangles' is: in 16 bits where they reach (an even number of them, whole words).
    const bool in_wide = corners.size() > 0x10000;
    const auto vertex_at = [&](std::uint32_t index) { return shared ? mesh.indices[index] : index; };
    std::vector<std::uint32_t> wide(in_wide ? count : 0);
    std::vector<std::uint16_t> narrow(in_wide ? 0 : count + count % 2);
    for (std::uint32_t index = 0; index < count; ++index)
        if (in_wide) wide[index] = vertex_at(index);
        else narrow[index] = static_cast<std::uint16_t>(vertex_at(index));
    const std::uint32_t bytes = static_cast<std::uint32_t>(in_wide ? wide.size() * sizeof(std::uint32_t) : narrow.size() * sizeof(std::uint16_t));
    auto indices = device_->create(rhi::BufferDesc{bytes, rhi::BufferUsage::index, "mrender.mesh.indices"});
    if (!indices) {
        device_->destroy(*buffer);
        return std::unexpected(indices.error());
    }
    into = {.corners = *buffer, .indices = *indices, .wide = in_wide, .shared = shared, .vertices = static_cast<std::uint32_t>(mesh.positions.size()), .count = count,
            .placed = {!mesh.uvs.empty(), !mesh.second_uvs.empty()}, .clusters = given.clusters};
    list.upload(*buffer, 0, std::span<const Corner>(corners));
    if (in_wide) list.upload(*indices, 0, std::span<const std::uint32_t>(wide));
    else list.upload(*indices, 0, std::span<const std::uint16_t>(narrow));
    return ready_to_move(list, into, given, corners);
}

rhi::Result<void> Pass::load(std::span<const mlibs::geom::ClusteredMesh* const> meshes) {
    drop_meshes();
    rays_.meshes.clear();
    meshes_.resize(meshes.size());
    rhi::CommandList list;
    for (std::size_t which = 0; which < meshes.size(); ++which)
        if (meshes[which])
            if (auto made = put(list, meshes_[which], *meshes[which]); !made) return made;
    if (list.empty()) return {};
    auto submitted = device_->submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    return device_->wait(*submitted);
}

rhi::Result<void> Pass::load(rhi::CommandList& list, std::uint32_t which, const mlibs::geom::ClusteredMesh& mesh) {
    if (which >= meshes_.size()) meshes_.resize(which + 1);
    drop(meshes_[which]);  // what a frame on its way still draws, the device lets go of after it
    meshes_[which] = {};
    if (which < rays_.meshes.size()) rays_.meshes[which].here = false;
    return put(list, meshes_[which], mesh);
}

void Pass::unload(std::uint32_t which) noexcept {
    if (which < rays_.meshes.size()) rays_.meshes[which].here = false;
    if (which >= meshes_.size()) return;
    drop(meshes_[which]);
    meshes_[which] = {};
}

bool Pass::made_for(Looked& held, const rhi::ShaderDesc& fragment, const char* label) {
    if (held[0] || drawing_unable_) return static_cast<bool>(held[0]);
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
    const auto made = looked(*device_, {.vertex = &shaders::mesh::mesh_vs,
                                        .fragment = &fragment,
                                        .vertex_buffers = layout,
                                        .target = light_ ? rhi::Format::rgba16_float : rhi::Format::rgba8_unorm,
                                        .blend = rhi::Blend::replace(),
                                        .depth_target = rhi::Format::d32_float,
                                        .depth = {.test = true, .write = true, .compare = reversed_ ? rhi::Compare::greater : rhi::Compare::less},
                                        .label = label},
                             samples_);
    if (made) held = *made;
    else drawing_unable_ = true;
    return static_cast<bool>(held[0]);
}

bool Pass::layers_made(bool traced, bool pictured) {
    if (layers_unable_ || device_->caps().max_color_targets < 2) return false;
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
    const std::array<rhi::MoreTarget, 1> and_deep{rhi::MoreTarget{rhi::Format::r32_float, rhi::Blend::replace()}};
    const rhi::DepthState nearest_wins{.test = true, .write = true, .compare = reversed_ ? rhi::Compare::greater : rhi::Compare::less};
    const auto make = [&](rhi::GraphicsPipeline& held, const rhi::GraphicsPipelineDesc& desc) {
        if (held || layers_unable_) return;
        if (const auto made = device_->create(desc)) held = *made;
        else layers_unable_ = true;
    };
    // A layer of the surfaces seen through: its light and how deep it is, each to its own target, neither blended (a
    // device may blend every target of a pass one way) — by the pass's three shaders, each where a frame asks it.
    const auto layer_of = [&](const rhi::ShaderDesc& shader, const char* label) {
        return rhi::GraphicsPipelineDesc{.vertex = &shaders::mesh::mesh_vs,
                                         .fragment = &shader,
                                         .vertex_buffers = layout,
                                         .target = rhi::Format::rgba16_float,
                                         .blend = rhi::Blend::replace(),
                                         .depth_target = rhi::Format::d32_float,
                                         .depth = nearest_wins,
                                         .more_targets = and_deep,
                                         .label = label};
    };
    if (traced) make(rays_.through, layer_of(*rays_.shader, "mrender.mesh.rays.through"));
    else if (pictured) make(about_.through, layer_of(*about_.shader, "mrender.mesh.about.through"));
    else make(through_pipeline_, layer_of(shaders::mesh::mesh_fs, "mrender.mesh.through"));
    // How deep what stops the eye is.
    make(deep_pipeline_, {.vertex = &shaders::ids::ids_vs,
                          .fragment = &shaders::ids::deep_fs,
                          .vertex_buffers = layout,
                          .target = rhi::Format::r32_float,
                          .blend = rhi::Blend::replace(),
                          .depth_target = rhi::Format::d32_float,
                          .depth = nearest_wins,
                          .label = "mrender.mesh.through.behind"});
    // A picture put on another by three corners. Under: the target takes of the picture what it has not yet hidden.
    // Over: the target keeps what the picture lets through.
    const rhi::Blend beneath{true, rhi::BlendFactor::one_minus_dst_alpha, rhi::BlendFactor::one, rhi::BlendOp::add, rhi::BlendFactor::one_minus_dst_alpha, rhi::BlendFactor::one, rhi::BlendOp::add};
    make(under_pipeline_, {.vertex = &shaders::laid::laid_vs,
                           .fragment = &shaders::laid::laid_fs,
                           .vertex_buffers = layout,
                           .target = rhi::Format::rgba16_float,
                           .blend = beneath,
                           .label = "mrender.mesh.through.under"});
    make(laid_pipeline_, {.vertex = &shaders::laid::laid_vs,
                          .fragment = &shaders::laid::laid_fs,
                          .vertex_buffers = layout,
                          .target = rhi::Format::rgba16_float,
                          .blend = rhi::Blend::premultiplied(),
                          .label = "mrender.mesh.through.laid"});
    return !layers_unable_;
}

rhi::Result<void> Pass::cast(std::uint32_t which, const mlibs::geom::Bvh& tree, const mlibs::geom::ClusteredMesh& given) {
    // The shader's walk holds 32 nodes: a tree deeper than 31 would not be walked whole.
    if (tree.depth > 31) return rhi::fail(rhi::Errc::unsupported, mlibs::message::format("mesh {}'s tree is {} deep; rays walk 31", which, tree.depth));
    rays_.shader = &shaders::rays::mesh_rays_fs;
    if (!rays_.pipeline[0] && !rays_.unable) {
        const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
        const rhi::DepthState nearest_wins{.test = true, .write = true, .compare = reversed_ ? rhi::Compare::greater : rhi::Compare::less};
        auto made = looked(*device_, {.vertex = &shaders::mesh::mesh_vs,
                                      .fragment = rays_.shader,
                                      .vertex_buffers = layout,
                                      .target = light_ ? rhi::Format::rgba16_float : rhi::Format::rgba8_unorm,
                                      .blend = rhi::Blend::replace(),
                                      .depth_target = rhi::Format::d32_float,
                                      .depth = nearest_wins,
                                      .label = "mrender.mesh.rays"},
                           samples_);
        if (!made) {
            if (made.error().code != rhi::Errc::unsupported) return std::unexpected(made.error());
            rays_.unable = true;
        } else {
            rays_.pipeline = *made;
            // Writes no colour: what is there stays.
            const rhi::Blend keep{.enabled = true, .src_color = rhi::BlendFactor::zero, .dst_color = rhi::BlendFactor::one, .color_op = rhi::BlendOp::add,
                                  .src_alpha = rhi::BlendFactor::zero, .dst_alpha = rhi::BlendFactor::one, .alpha_op = rhi::BlendOp::add};
            const auto ahead = device_->create(rhi::GraphicsPipelineDesc{.vertex = &shaders::mesh::mesh_vs,
                                                                         .fragment = &shaders::mesh::mesh_ahead_fs,
                                                                         .vertex_buffers = layout,
                                                                         .target = light_ ? rhi::Format::rgba16_float : rhi::Format::rgba8_unorm,
                                                                         .blend = keep,
                                                                         .depth_target = rhi::Format::d32_float,
                                                                         .depth = nearest_wins,
                                                                         .label = "mrender.mesh.ahead"});
            if (!ahead) return std::unexpected(ahead.error());
            rays_.ahead = *ahead;
        }
    }
    if (which >= rays_.meshes.size()) rays_.meshes.resize(which + 1);
    Cast& made = rays_.meshes[which];
    const mlibs::geom::Mesh& mesh = given.mesh;
    const auto word = [](float value) { return std::bit_cast<std::uint32_t>(value); };
    made.nodes.clear(), made.triangles.clear(), made.corners.clear();
    made.nodes.reserve(tree.nodes.size() * 2), made.triangles.reserve(tree.order.size() * 3), made.corners.reserve(tree.order.size() * 9);
    for (const mlibs::geom::Bvh::Node& node : tree.nodes) {
        made.nodes.push_back({word(node.bounds.low.x), word(node.bounds.low.y), word(node.bounds.low.z), node.first});
        made.nodes.push_back({word(node.bounds.high.x), word(node.bounds.high.y), word(node.bounds.high.z), node.count});
    }
    const std::size_t vertices = mesh.positions.size();
    for (const std::uint32_t triangle : tree.order) {
        const std::size_t at = std::size_t{triangle} * 3;
        std::array<std::uint32_t, 3> corner{};
        const bool whole = at + 2 < mesh.indices.size() && (corner = {mesh.indices[at], mesh.indices[at + 1], mesh.indices[at + 2]}, corner[0] < vertices && corner[1] < vertices && corner[2] < vertices);
        // A triangle the mesh has not whole is one of no size: no ray meets it.
        const Vec3 first = whole ? mesh.positions[corner[0]] : Vec3{0, 0, 0};
        const Vec3 one = whole ? mesh.positions[corner[1]] - first : Vec3{0, 0, 0}, other = whole ? mesh.positions[corner[2]] - first : Vec3{0, 0, 0};
        made.triangles.push_back({word(first.x), word(first.y), word(first.z), triangle});
        made.triangles.push_back({word(one.x), word(one.y), word(one.z), 0});
        made.triangles.push_back({word(other.x), word(other.y), word(other.z), 0});
        const Vec3 face = math::cross(one, other);
        for (std::size_t place = 0; place < 3; ++place) {
            const std::uint32_t vertex = corner[place];
            const bool here = whole;
            const Vec3 normal = here && mesh.normals.size() == vertices ? mesh.normals[vertex] : face;
            const math::Vec2 uv = here && mesh.uvs.size() == vertices ? mesh.uvs[vertex] : math::Vec2{0, 0};
            const math::Vec2 second = here && mesh.second_uvs.size() == vertices ? mesh.second_uvs[vertex] : math::Vec2{0, 0};
            made.corners.push_back({normal.x, normal.y, normal.z, uv.x});
            made.corners.push_back({uv.y, second.x, second.y, 0});
            if (here && mesh.colours.size() == vertices) made.corners.push_back({mesh.colours[vertex].x, mesh.colours[vertex].y, mesh.colours[vertex].z, mesh.colours[vertex].w});
            else made.corners.push_back({1, 1, 1, 1});
        }
    }
    made.here = !tree.nodes.empty(), made.changed = true;
    return {};
}

std::uint32_t Pass::keep_rays(rhi::CommandList& list, const scene::Scene& scene, std::span<const Material> materials) {
    if (!rays_.pipeline[0]) return 0;
    // Where each tree lies: each in a room of its own, so that one given again is written over it alone; one too large
    // for its room lays them all out anew.
    const bool outgrown = !rays_.nodes || std::ranges::any_of(rays_.meshes, [](const Cast& one) {
        return one.here && (one.nodes.size() / 2 > one.node_room || one.triangles.size() / 3 > one.triangle_room);
    });
    if (outgrown) {
        std::uint32_t nodes = 0, triangles = 0;
        for (Cast& one : rays_.meshes) {
            if (!one.here) {
                one.node_room = one.triangle_room = 0;
                continue;
            }
            const auto grown = [](std::uint32_t room, std::size_t need) { return static_cast<std::uint32_t>(room && need > room ? need + need / 4 : std::max<std::size_t>(need, room)); };
            one.node_room = grown(one.node_room, one.nodes.size() / 2), one.triangle_room = grown(one.triangle_room, one.triangles.size() / 3);
            one.node_at = nodes, one.triangle_at = triangles, one.changed = true;
            nodes += one.node_room, triangles += one.triangle_room;
        }
        const auto kept = [&](rhi::Buffer& buffer, std::uint64_t bytes, std::string_view label) {
            if (buffer) device_->destroy(buffer);
            buffer = {};
            if (const auto made = device_->create(rhi::BufferDesc{static_cast<std::uint32_t>(std::max<std::uint64_t>(bytes, 16)), rhi::BufferUsage::storage_read, label})) buffer = *made;
        };
        if (nodes > rays_.node_room || !rays_.nodes) rays_.node_room = nodes, kept(rays_.nodes, nodes * 32ull, "mrender.mesh.rays.nodes");
        if (triangles > rays_.triangle_room || !rays_.triangles)
            rays_.triangle_room = triangles, kept(rays_.triangles, triangles * 48ull, "mrender.mesh.rays.triangles"), kept(rays_.corners, triangles * 144ull, "mrender.mesh.rays.corners");
    }
    if (!rays_.nodes || !rays_.triangles || !rays_.corners) return 0;
    for (Cast& one : rays_.meshes) {
        if (!one.here || !one.changed) continue;
        list.upload(rays_.nodes, one.node_at * 32, std::span<const std::array<std::uint32_t, 4>>(one.nodes));
        list.upload(rays_.triangles, one.triangle_at * 48, std::span<const std::array<std::uint32_t, 4>>(one.triangles));
        list.upload(rays_.corners, one.triangle_at * 144, std::span<const std::array<float, 4>>(one.corners));
        one.changed = false;
    }
    // Every thing that casts, seen by the view or not (the reference's).
    rays_.said.clear();
    std::uint32_t things = 0;
    const auto word = [](float value) { return std::bit_cast<std::uint32_t>(value); };
    const auto row = [&](Row of_it) { rays_.said.push_back({word(of_it.x), word(of_it.y), word(of_it.z), word(of_it.w)}); };
    for (const scene::Instance& instance : scene.instances()) {
        if (instance.hidden || !instance.casts || instance.mesh >= rays_.meshes.size() || !rays_.meshes[instance.mesh].here) continue;
        const Material* material = instance.material < materials.size() ? &materials[instance.material] : nullptr;
        if (material && material->see_through) continue;  // it hides nothing from a light
        const std::optional<Mat4> back = math::inverse(instance.world);
        if (!back) continue;
        const Cast& mesh = rays_.meshes[instance.mesh];
        const auto bounds = mlibs::geom::moved(instance.world, instance.bounds);
        for (int which = 0; which < 3; ++which) row(row_of(*back, which));
        for (int which = 0; which < 3; ++which) row(row_of(instance.world, which));
        rays_.said.push_back({word(bounds.low.x), word(bounds.low.y), word(bounds.low.z), mesh.node_at});
        rays_.said.push_back({word(bounds.high.x), word(bounds.high.y), word(bounds.high.z), mesh.triangle_at});
        row(material ? of(material->base, material->cutout) : Row{1, 1, 1, 0});
        row(material ? of(material->emissive, material->unlit ? 1.0f : 0.0f) : Row{});
        ++things;
    }
    if (!things) return 0;
    if (things > rays_.thing_room || !rays_.things) {
        if (rays_.things) device_->destroy(rays_.things);
        rays_.things = {}, rays_.thing_room = things + things / 4;
        const auto made = device_->create(rhi::BufferDesc{rays_.thing_room * 160, rhi::BufferUsage::storage_read, "mrender.mesh.rays.things"});
        if (!made) return 0;
        rays_.things = *made;
    }
    list.upload(rays_.things, 0, std::span<const std::array<std::uint32_t, 4>>(rays_.said));
    return things;
}

rhi::Result<void> Pass::load_surroundings(const Surroundings* surroundings) {
    if (about_.sheet) device_->destroy(about_.sheet);
    about_.sheet = {};
    if (!surroundings || surroundings->sizes.empty() || surroundings->falls.side <= 0 || surroundings->shares_side <= 0) return {};
    if (!about_.between) {
        // The picture behind everything, and how its sheet is read. (The shader that asks the picture as it draws is
        // the frame's: `made_for`.)
        const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
        auto behind = looked(*device_, {.vertex = &shaders::sky::sky_vs,
                                        .fragment = &shaders::sky::sky_about_fs,
                                        .vertex_buffers = layout,
                                        .target = light_ ? rhi::Format::rgba16_float : rhi::Format::rgba8_unorm,
                                        .blend = rhi::Blend::replace(),
                                        .depth_target = rhi::Format::d32_float,
                                        .depth = {.test = false, .write = false},
                                        .label = "mrender.mesh.about.sky"},
                             samples_);
        if (!behind) return std::unexpected(behind.error());
        about_sky_ = *behind;
        auto between = device_->create(rhi::SamplerDesc{rhi::Filter::linear, rhi::Filter::linear});
        if (!between) return std::unexpected(between.error());
        about_.between = *between;
    }
    // Where each square lies on the sheet: a row after a row, each square with a texel about it.
    struct Placed {
        const Vec3*   light = nullptr;  // or the shares
        const Vec2*   shares = nullptr;
        std::uint32_t side = 0, left = 0, top = 0;  // of its first texel proper
    };
    std::vector<Placed> squares;
    const std::size_t sizes = std::min<std::size_t>(surroundings->sizes.size(), 16);
    for (std::size_t which = 0; which < sizes; ++which) squares.push_back({surroundings->sizes[which].light.data(), nullptr, static_cast<std::uint32_t>(surroundings->sizes[which].side)});
    squares.push_back({surroundings->falls.light.data(), nullptr, static_cast<std::uint32_t>(surroundings->falls.side)});
    squares.push_back({nullptr, surroundings->shares.data(), static_cast<std::uint32_t>(surroundings->shares_side)});
    std::uint32_t wide = 0;
    for (const Placed& square : squares) wide = std::max(wide, square.side + 2);
    std::uint32_t across = 0, down = 0, row_high = 0;
    for (Placed& square : squares) {
        if (across + square.side + 2 > wide) across = 0, down += row_high, row_high = 0;
        square.left = across + 1, square.top = down + 1;
        across += square.side + 2, row_high = std::max(row_high, square.side + 2);
    }
    const std::uint32_t high = down + row_high;
    std::vector<std::uint16_t> texels(static_cast<std::size_t>(wide) * high * 4, half_of(0.0f));
    for (const Placed& square : squares) {
        const int side = static_cast<int>(square.side);
        for (int row = -1; row <= side; ++row)
            for (int column = -1; column <= side; ++column) {
                float red = 0, green = 0, blue = 0;
                if (square.light) {
                    // The texel across an edge: the one beside the edge as far from the edge's middle on its other side.
                    int from_column = column, from_row = row;
                    if (from_column < 0) from_column = 0, from_row = side - 1 - from_row;
                    else if (from_column >= side) from_column = side - 1, from_row = side - 1 - from_row;
                    if (from_row < 0) from_row = 0, from_column = side - 1 - from_column;
                    else if (from_row >= side) from_row = side - 1, from_column = side - 1 - from_column;
                    const Vec3& light = square.light[static_cast<std::size_t>(from_row) * square.side + static_cast<std::size_t>(from_column)];
                    red = light.x, green = light.y, blue = light.z;
                } else {
                    const Vec2& share = square.shares[static_cast<std::size_t>(std::clamp(row, 0, side - 1)) * square.side + static_cast<std::size_t>(std::clamp(column, 0, side - 1))];
                    red = share.x, green = share.y;
                }
                const std::size_t at = (static_cast<std::size_t>(static_cast<int>(square.top) + row) * wide + static_cast<std::size_t>(static_cast<int>(square.left) + column)) * 4;
                texels[at] = half_of(red), texels[at + 1] = half_of(green), texels[at + 2] = half_of(blue), texels[at + 3] = half_of(1.0f);
            }
    }
    about_.said = {};
    about_.said[0] = 1.0f / static_cast<float>(wide), about_.said[1] = 1.0f / static_cast<float>(high), about_.said[2] = static_cast<float>(sizes - 1);
    const auto say = [&](std::size_t number, const Placed& square) {
        about_.said[4 + number * 4] = static_cast<float>(square.left), about_.said[4 + number * 4 + 1] = static_cast<float>(square.top), about_.said[4 + number * 4 + 2] = static_cast<float>(square.side);
    };
    for (std::size_t which = 0; which < sizes; ++which) say(which, squares[which]);
    say(16, squares[sizes]), say(17, squares[sizes + 1]);
    auto sheet = device_->create(rhi::TextureDesc{.format = rhi::Format::rgba16_float, .width = wide, .height = high, .usage = rhi::TextureUsage::sampled, .label = "mrender.mesh.about"});
    if (!sheet) return std::unexpected(sheet.error());
    about_.sheet = *sheet;
    about_.shader = &shaders::mesh::mesh_about_fs;
    rhi::CommandList list;
    list.upload(*sheet, rhi::Region{0, 0, wide, high}, std::as_bytes(std::span<const std::uint16_t>(texels)), 0, 0);
    auto submitted = device_->submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    return device_->wait(*submitted);
}

Blocks blocks_of(const rhi::Caps& caps) noexcept {
    return caps.bc7 ? Blocks::bc7 : caps.astc ? Blocks::astc : caps.etc2 ? Blocks::etc2 : Blocks::none;
}

rhi::Format format_of(const rhi::Caps& caps, const Texture& picture) noexcept {
    const std::uint32_t wide = static_cast<std::uint32_t>(picture.width), high = static_cast<std::uint32_t>(picture.height);
    const Texture::Packed& packed = picture.packed;
    if (packed.kind == Blocks::none || !picture.cover.empty() || wide % rhi::block_side || high % rhi::block_side || packed.sizes.size() != rhi::levels_of(wide, high) ||
        picture.sizes.size() < packed.sizes.size())
        return rhi::Format::rgba16_float;
    const bool colour = packed.coding == Coding::colour;
    const rhi::Format format = packed.kind == Blocks::bc7    ? (colour ? rhi::Format::bc7_srgb : rhi::Format::bc7_unorm)
                               : packed.kind == Blocks::etc2 ? (colour ? rhi::Format::etc2_rgba8_srgb : rhi::Format::etc2_rgba8_unorm)
                                                             : (colour ? rhi::Format::astc_4x4_srgb : rhi::Format::astc_4x4_unorm);
    // Each size whole: as many blocks as its sides take.
    for (std::uint32_t size = 0; size < packed.sizes.size(); ++size)
        if (packed.sizes[size].size() != rhi::row_bytes(format, rhi::level_extent(wide, size)) * rhi::rows_of(format, rhi::level_extent(high, size))) return rhi::Format::rgba16_float;
    return caps.samples_blocks(format) ? format : rhi::Format::rgba16_float;
}

rhi::Result<rhi::Texture> picture_on(rhi::Device& device, rhi::CommandList& list, const Texture& picture, std::string_view label, rhi::Texture into) {
    const std::uint32_t wide = static_cast<std::uint32_t>(picture.width), high = static_cast<std::uint32_t>(picture.height);
    const std::uint32_t sizes = std::min(static_cast<std::uint32_t>(picture.sizes.size()), rhi::levels_of(wide, high));
    if (!sizes) return std::unexpected(rhi::fail(rhi::Errc::invalid, "a picture with no sizes"));
    if (const rhi::Format format = format_of(device.caps(), picture); rhi::is_blocks(format)) {
        auto made = into ? rhi::Result<rhi::Texture>(into) : device.create(rhi::TextureDesc{.format = format, .width = wide, .height = high, .usage = rhi::TextureUsage::sampled, .label = label, .levels = sizes});
        if (!made) return std::unexpected(made.error());
        for (std::uint32_t size = 0; size < sizes; ++size)
            list.upload(*made, rhi::Region{0, 0, rhi::level_extent(wide, size), rhi::level_extent(high, size)}, std::as_bytes(std::span<const std::uint8_t>(picture.packed.sizes[size])), 0, size);
        return *made;
    }
    auto made = into ? rhi::Result<rhi::Texture>(into) : device.create(rhi::TextureDesc{.format = rhi::Format::rgba16_float, .width = wide, .height = high, .usage = rhi::TextureUsage::sampled, .label = label, .levels = sizes});
    if (!made) return std::unexpected(made.error());
    std::vector<std::uint16_t> texels;
    for (std::uint32_t size = 0; size < sizes; ++size) {
        const std::uint32_t size_wide = rhi::level_extent(wide, size), size_high = rhi::level_extent(high, size);
        texels.resize(static_cast<std::size_t>(size_wide) * size_high * 4);
        for (std::size_t texel = 0; texel < static_cast<std::size_t>(size_wide) * size_high; ++texel) {
            const Vec3 light = picture.light[picture.sizes[size] + texel];
            // The fourth: how much the texel hides (the light is already times it, `Texture::cover`).
            const float hides = picture.cover.empty() ? 1.0f : picture.cover[picture.sizes[size] + texel];
            texels[texel * 4] = half_of(light.x), texels[texel * 4 + 1] = half_of(light.y), texels[texel * 4 + 2] = half_of(light.z), texels[texel * 4 + 3] = half_of(hides);
        }
        list.upload(*made, rhi::Region{0, 0, size_wide, size_high}, std::as_bytes(std::span<const std::uint16_t>(texels)), 0, size);
    }
    return *made;
}

rhi::SamplerDesc sampler_of(const Texture& picture) noexcept {
    const auto mode = [](Edge edge) { return edge == Edge::mirrors ? rhi::AddressMode::mirror : edge == Edge::stops ? rhi::AddressMode::clamp : rhi::AddressMode::repeat; };
    return rhi::SamplerDesc{rhi::Filter::linear, rhi::Filter::linear, mode(picture.across), mode(picture.down), rhi::Filter::linear};
}

rhi::Result<void> Pass::load_textures(std::span<const Texture* const> textures) {
    for (const Sheet& sheet : textures_)
        if (sheet.texture) device_->destroy(sheet.texture);
    textures_.assign(textures.size(), {});
    rhi::CommandList list;
    for (std::size_t which = 0; which < textures.size(); ++which) {
        if (!textures[which] || textures[which]->sizes.empty()) continue;
        const Texture& picture = *textures[which];
        auto made = picture_on(*device_, list, picture);
        if (!made) return std::unexpected(made.error());
        // Its sampler: by what the picture is past its edges.
        rhi::Sampler through = pictures_;
        if (picture.across != Edge::repeats || picture.down != Edge::repeats) {
            rhi::Sampler& edged = edged_[static_cast<std::size_t>(picture.across) * 3 + static_cast<std::size_t>(picture.down)];
            if (!edged) {
                auto sampler = device_->create(sampler_of(picture));
                if (!sampler) return std::unexpected(sampler.error());
                edged = *sampler;
            }
            through = edged;
        }
        const std::uint32_t wide = static_cast<std::uint32_t>(picture.width), high = static_cast<std::uint32_t>(picture.height);
        const std::uint32_t sizes = std::min(static_cast<std::uint32_t>(picture.sizes.size()), rhi::levels_of(wide, high));
        textures_[which] = {*made, static_cast<float>(wide), static_cast<float>(high), static_cast<float>(sizes), through, static_cast<float>(picture.across), static_cast<float>(picture.down)};
    }
    if (!list.empty()) {
        auto submitted = device_->submit(list);
        if (!submitted) return std::unexpected(submitted.error());
        auto waited = device_->wait(*submitted);
        if (!waited) return waited;
    }
    static_cast<void>(keep_more(materials_));
    return {};
}

void Pass::wanted_more(std::span<const Material> materials, std::vector<bool>& wanted) const {
    wanted.assign(textures_.size(), false);
    for (const Material& material : materials)
        for (const std::uint32_t which : {material.coat, material.coat_rough, material.coat_normal, material.sheen_picture, material.anisotropy_picture, material.film, material.film_thick})
            if (which < textures_.size() && textures_[which].texture) wanted[which] = true;
}
bool Pass::keep_more(std::span<const Material> materials) {
    if (!device_ || !more_.tiled || !cover_) return false;
    std::vector<bool> wanted;
    wanted_more(materials, wanted);
    more_.wanted = wanted;
    std::vector<std::array<float, 8>> tiles(textures_.size(), std::array<float, 8>{});
    // Laid in rows, the tallest first, no row wider than the device's largest texture.
    std::vector<std::uint32_t> order;
    for (std::uint32_t which = 0; which < wanted.size(); ++which)
        if (wanted[which]) order.push_back(which);
    const auto extent = [](float side, std::uint32_t size) { return std::max(static_cast<float>(static_cast<std::uint32_t>(side) >> size), 1.0f); };
    const auto tile_size = [&](const Sheet& sheet) {
        float column = 0;
        for (std::uint32_t size = 1; size < static_cast<std::uint32_t>(sheet.sizes); ++size) column += extent(sheet.height, size) + 2;
        return std::array<float, 2>{sheet.width + 2 + (sheet.sizes > 1 ? extent(sheet.width, 1) + 2 : 0), std::max(sheet.height + 2, column)};
    };
    std::ranges::stable_sort(order, [&](std::uint32_t one, std::uint32_t other) { return tile_size(textures_[one])[1] > tile_size(textures_[other])[1]; });
    const float limit = static_cast<float>(std::min(device_->caps().max_texture_size, 8192u));
    float x = 0, y = 0, row_height = 0, width = 0;
    for (const std::uint32_t which : order) {
        const auto [wide, high] = tile_size(textures_[which]);
        if (wide > limit) continue;
        if (x + wide > limit) y += row_height, x = 0, row_height = 0;
        if (y + high > limit) continue;  // past the largest texture: that picture is not on the sheet
        tiles[which] = {x, y, textures_[which].width, textures_[which].height, textures_[which].sizes, textures_[which].across, textures_[which].down, 0};
        x += wide, row_height = std::max(row_height, high), width = std::max(width, x);
    }
    const float height = y + row_height;
    if (more_.sheet) device_->destroy(more_.sheet);
    more_.sheet = {}, more_.width = 0, more_.height = 0, more_.tiles = std::move(tiles);
    if (!(width > 0) || !(height > 0)) return order.empty();
    auto sheet = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.more"});
    if (!sheet) return false;
    more_.sheet = *sheet, more_.width = width, more_.height = height;
    // Each size of each picture onto its square of the tile, a texel about it, by the picture's own sampler.
    struct TiledUniforms {
        Row from, size;
    };
    rhi::CommandList list;
    bool first = true;
    for (std::uint32_t which = 0; which < more_.tiles.size(); ++which) {
        const std::array<float, 8>& tile = more_.tiles[which];
        if (!(tile[2] > 0)) continue;
        float at_y = tile[1];
        for (std::uint32_t size = 0; size < static_cast<std::uint32_t>(tile[4]); ++size) {
            const float wide = extent(tile[2], size), high = extent(tile[3], size);
            const float at_x = size == 0 ? tile[0] : tile[0] + tile[2] + 2;
            list.begin_render({more_.sheet, first ? rhi::LoadOp::clear : rhi::LoadOp::load, {0, 0, 0, 0}});
            first = false;
            list.set_viewport(0, 0, width, height);
            list.set_scissor(rhi::Region{static_cast<std::uint32_t>(at_x), static_cast<std::uint32_t>(at_y), static_cast<std::uint32_t>(wide + 2), static_cast<std::uint32_t>(high + 2)});
            list.set_pipeline(more_.tiled);
            list.push_uniforms(rhi::Stage::fragment, 0, TiledUniforms{{at_x, at_y, wide, high}, {static_cast<float>(size), 0, 0, 0}});
            list.bind_texture(rhi::Stage::fragment, 0, textures_[which].texture, textures_[which].through);
            list.bind_vertex_buffer(0, cover_);
            list.draw(3);
            list.end_render();
            if (size > 0) at_y += high + 2;
        }
    }
    if (list.empty()) return true;
    auto submitted = device_->submit(list);
    return submitted && device_->wait(*submitted).has_value();
}

const Pass::Sheet* Pass::cover_of(const Material& material, std::uint32_t mesh) const noexcept {
    if (!(material.cutout > 0) || material.texture >= textures_.size() || !textures_[material.texture].texture || mesh >= meshes_.size() || !meshes_[mesh].placed[material.placing.base.set ? 1 : 0])
        return nullptr;
    return &textures_[material.texture];
}

bool Pass::keep_solids(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, std::uint32_t width, std::uint32_t height, math::Vec2 jitter) {
    if (!behind_.solid || !surface_pipeline_ || width == 0 || height == 0) return false;
    if (behind_.solid_width != width || behind_.solid_height != height || !behind_.whole) {
        for (const rhi::Texture made : {behind_.whole, behind_.far_sides, behind_.depth})
            if (made) device_->destroy(made);
        behind_.whole = {}, behind_.far_sides = {}, behind_.depth = {}, behind_.solid_width = 0, behind_.solid_height = 0;
        auto whole = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.behind.whole"});
        auto far_sides = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.behind.far-sides"});
        auto depth = device_->create(rhi::TextureDesc{rhi::Format::d32_float, width, height, rhi::TextureUsage::depth_target, "mrender.mesh.behind.depth"});
        if (whole) behind_.whole = *whole;
        if (far_sides) behind_.far_sides = *far_sides;
        if (depth) behind_.depth = *depth;
        if (!whole || !far_sides || !depth) return false;
        behind_.solid_width = width, behind_.solid_height = height;
    }
    who_pass(list, scene, extracted, view, behind_.whole, behind_.depth, width, height, surface_pipeline_, false, jitter, Which::whole);
    who_pass(list, scene, extracted, view, behind_.far_sides, behind_.depth, width, height, behind_.solid, false, jitter, Which::solids);
    return true;
}

std::uint32_t Pass::keep_behind(rhi::CommandList& list, rhi::Texture colour, std::uint32_t width, std::uint32_t height, std::span<std::array<float, 4>, 16> squares) {
    if (!behind_.drawn || !behind_.halved || width == 0 || height == 0) return 0;
    // Where each size goes: the finest at the sheet's corner, the others one under another beside it.
    std::uint32_t sizes = 0, sheet_height = height;
    for (std::uint32_t wide = width, high = height, below = 0; sizes < squares.size(); ++sizes) {
        squares[sizes] = sizes == 0 ? std::array<float, 4>{0, 0, static_cast<float>(wide), static_cast<float>(high)}
                                    : std::array<float, 4>{static_cast<float>(width), static_cast<float>(below), static_cast<float>(wide), static_cast<float>(high)};
        if (sizes > 0) below += high, sheet_height = std::max(sheet_height, below);
        if (wide == 1 && high == 1) {
            ++sizes;
            break;
        }
        wide = std::max(wide / 2, 1u), high = std::max(high / 2, 1u);
    }
    const std::uint32_t sheet_width = width + std::max(width / 2, 1u);
    if (behind_.width != width || behind_.height != height || !behind_.sheet) {
        if (behind_.sheet) device_->destroy(behind_.sheet);
        if (behind_.scratch) device_->destroy(behind_.scratch);
        behind_.sheet = {}, behind_.scratch = {}, behind_.width = 0, behind_.height = 0;
        auto sheet = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, sheet_width, sheet_height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.behind"});
        auto scratch = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.behind.scratch"});
        if (sheet) behind_.sheet = *sheet;
        if (scratch) behind_.scratch = *scratch;
        if (!sheet || !scratch) return 0;
        behind_.width = width, behind_.height = height;
    }
    struct HalvedUniforms {
        Row from, size;
    };
    const auto one_over = [](std::uint32_t wide, std::uint32_t high) { return Row{0, 0, 1.0f / static_cast<float>(wide), 1.0f / static_cast<float>(high)}; };
    const auto cover = [&](rhi::GraphicsPipeline pipeline, rhi::Texture onto, rhi::LoadOp load, std::uint32_t wide, std::uint32_t high, rhi::Texture from, const HalvedUniforms& said) {
        list.begin_render({onto, load, {0, 0, 0, 0}});
        list.set_viewport(0, 0, static_cast<float>(wide), static_cast<float>(high));
        list.set_scissor(rhi::Region{0, 0, wide, high});
        list.set_pipeline(pipeline);
        list.push_uniforms(rhi::Stage::fragment, 0, said);
        list.bind_texture(rhi::Stage::fragment, 0, from, nearest_);
        list.bind_vertex_buffer(0, cover_);
        list.draw(3);
        list.end_render();
    };
    // The frame's light, then times how much is drawn onto the sheet's corner; each next size from the one before.
    list.copy(colour, rhi::Region{0, 0, width, height}, behind_.scratch);
    cover(behind_.drawn, behind_.sheet, rhi::LoadOp::clear, width, height, behind_.scratch, HalvedUniforms{{}, one_over(width, height)});
    for (std::uint32_t size = 1; size < sizes; ++size) {
        const std::array<float, 4>& finer = squares[size - 1];
        const std::array<float, 4>& here = squares[size];
        const auto whole = [](float value) { return static_cast<std::uint32_t>(value); };
        cover(behind_.halved, behind_.scratch, rhi::LoadOp::clear, whole(here[2]), whole(here[3]), behind_.sheet,
              HalvedUniforms{{finer[0], finer[1], finer[2], finer[3]}, one_over(sheet_width, sheet_height)});
        list.copy(behind_.scratch, rhi::Region{0, 0, whole(here[2]), whole(here[3])}, behind_.sheet, whole(here[0]), whole(here[1]));
    }
    return sizes;
}

void Pass::keep_shares(rhi::CommandList& list, bool sheen) {
    // Red and green: `share_table`; blue: `sheen_table` (the same rows and columns), 0 until a sheen is drawn.
    const std::span<const math::Vec2> shares = share_table();
    const std::span<const float> sheens = sheen ? sheen_table() : std::span<const float>{};
    std::vector<std::uint16_t> table;
    table.reserve(shares.size() * 4);
    for (std::size_t at = 0; at < shares.size(); ++at) table.insert(table.end(), {half_of(shares[at].x), half_of(shares[at].y), half_of(sheen ? sheens[at] : 0.0f), half_of(1.0f)});
    list.upload(shares_, rhi::Region{0, 0, static_cast<std::uint32_t>(share_table_side), static_cast<std::uint32_t>(share_table_side)}, std::as_bytes(std::span<const std::uint16_t>(table)));
    sheen_kept_ = sheen;
}

void Pass::record(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, std::span<const Material> materials, rhi::Texture colour,
                  rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options, const Shadows* shadows, const Layers* layers) {
    last_ = {};
    // The sheen's table is summed on the CPU (0.4 s the first time): kept for the first frame that draws a sheen.
    if (!sheen_kept_ && std::ranges::any_of(extracted.draws, [&](const scene::Draw& draw) {
            return draw.material < materials.size() && std::max({materials[draw.material].sheen.x, materials[draw.material].sheen.y, materials[draw.material].sheen.z}) > 0;
        }))
        keep_shares(list, true);
    // The sheet of the materials' other pictures is made for the pictures these materials name; else again.
    if (more_.tiled) {
        wanted_more(materials, asked_more_);
        if (asked_more_ != more_.wanted) static_cast<void>(keep_more(materials));
    }
    const Mat4 clip = view.projection * view.view;
    const bool many = samples_ > 1 && options.samples >= 4;  // four looks a pixel, where the frame asks and the pass can
    const FarCut cut = far_cut(view.projection, reversed_, many);
    const std::optional<Mat4> camera = math::inverse(view.view);
    const Vec3 eye = camera ? math::point(*camera, {0, 0, 0}) : Vec3{};
    const std::span<const scene::Instance> instances = scene.instances();

    SurfaceUniforms surface{};
    std::array<float, most_lamps> cones{};  // each lamp's half angle, as the scene says it
    for (const std::uint32_t index : extracted.lights) {
        if (index >= scene.lights().size()) continue;
        if (last_.lamps == most_lamps) {
            ++last_.lamps_left_out;
            continue;
        }
        const scene::Light& light = scene.lights()[index];
        const float kind = light.kind == scene::LightKind::sun ? 0.0f : light.kind == scene::LightKind::spot ? 2.0f : 1.0f;
        cones[last_.lamps] = light.cone;
        const LampShape shape = lamp_shape(light);
        last_.lamps_sized += light.radius > 0 && light.kind != scene::LightKind::sun;
        // A ball's places, turned this moment (the reference's draw), and its size: what rays ask.
        if (light.radius > 0 && light.kind != scene::LightKind::sun) {
            const std::uint64_t turned = math::mix64(options.lamp_seed) + 2 * last_.lamps;
            surface.lamp_draw[last_.lamps] = {static_cast<float>(math::unit24(math::mix64(turned))), static_cast<float>(math::unit24(math::mix64(turned + 1))), light.radius, 0};
        }
        surface.lamps[last_.lamps++] = {of(shape.colour, kind), of(light.at, std::max(light.range, 1e-6f)), of(math::normalized(light.toward), shape.cone_cosine), {-1, 0, 0, 0},
                                        {shape.physical ? 1.0f : 0.0f, shape.inner_cosine, light.highlight ? 0.0f : 1.0f, 0},
                                        of(light.radiance, light.kind != scene::LightKind::sun && light.highlight ? light.radius : 0.0f)};
    }
    surface.ambient = of(options.ambient);
    surface.above = of(options.environment.above, options.environment.on ? 1.0f : 0.0f), surface.level = of(options.environment.level), surface.below = of(options.environment.below);
    surface.eye = of(eye, static_cast<float>(last_.lamps));
    surface.cut = {cut.way, 0, 0, 0};
    // What is seen through hides nothing from a light (as the reference has it).
    const auto lets_light = [&](const scene::Instance& instance) { return instance.material < materials.size() && materials[instance.material].see_through; };
    // A shadow view's question of a caster: where its material cuts the surface out, it casts nothing.
    const auto casting = [&](const scene::Instance& instance, Row at_range) {
        CastingUniforms asked{at_range, {}, {}};
        const Sheet* sheet = nullptr;
        if (instance.material < materials.size()) {
            const Material& material = materials[instance.material];
            sheet = cover_of(material, instance.mesh);
            asked.picture = {0, 0, sheet ? 1.0f : 0.0f, 0}, asked.cut = {material.cutout, material.opacity, 0, 0};
            asked.placing_across = across_of(material.placing.base), asked.placing_down = down_of(material.placing.base);
        }
        list.bind_texture(rhi::Stage::fragment, 0, sheet ? sheet->texture : no_shadow_, sheet ? sheet->through : nearest_);
        list.push_uniforms(rhi::Stage::fragment, 0, asked);
    };
    surface.fog = of(options.fog.colour, options.fog.density);
    surface.fog_shape = {options.fog.base, options.fog.falloff, options.fog.clear, 0};
    if (options.edges) surface.edges = of(*options.edges, 1);
    surface.through = {0, 0, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};

    // The trees' changes and the frame's things, where rays are to shadow or mirror.
    if (options.shadows || options.reflection_rays > 0) last_.traced = keep_rays(list, scene, materials);
    const bool traced = last_.traced > 0;
    last_.untraced = rays_.unable && (options.shadows || options.reflection_rays > 0);
    if (traced) {
        const std::uint64_t stream = math::mix64(options.occlusion_seed ^ reflection_stream);
        surface.rays = {static_cast<float>(last_.traced), static_cast<float>(options.reflection_rays), options.reflection_rough, static_cast<float>(width)};
        surface.rays_jitter = {options.jitter.x, options.jitter.y, options.shadows ? 1.0f : 0.0f, 0};
        surface.rays_seed[0] = static_cast<std::uint32_t>(stream), surface.rays_seed[1] = static_cast<std::uint32_t>(stream >> 32);
        surface.ball_rule = {ball_rays.small, ball_rays.far, ball_rays.span, ray_lift};
        const std::uint32_t places = static_cast<std::uint32_t>(ball_rays.places.size()), together = std::max(options.instants, 1u);
        surface.of_instants = {static_cast<float>(together), static_cast<float>(options.instant % places), static_cast<float>(std::max(1u, (places + together - 1) / together)), static_cast<float>(options.instant)};
        for (std::size_t pair = 0; pair < 8; ++pair)
            surface.ball_places[pair] = {ball_rays.places[pair * 2][0] / 16.0f, ball_rays.places[pair * 2][1] / 16.0f, ball_rays.places[pair * 2 + 1][0] / 16.0f, ball_rays.places[pair * 2 + 1][1] / 16.0f};
    }

    // The sun's map, before the frame: what the first sun sees of everything that casts, over the part of the
    // view within `distance` of the eye — a ball about that part, looked at along the sun's way.
    rhi::Texture map = no_shadow_;
    if (shadows && options.shadows && !traced && shadows->map && shadows->depth && camera) {
        std::optional<std::uint32_t> sun;
        for (std::uint32_t index = 0; index < last_.lamps && !sun; ++index)
            if (surface.lamps[index].colour_kind.w < 0.5f) sun = index;
        const std::optional<Mat4> from_clip = math::inverse(clip);
        if (sun && from_clip) {
            const Vec3 forward{surface.lamps[*sun].toward_cone.x, surface.lamps[*sun].toward_cone.y, surface.lamps[*sun].toward_cone.z};
            std::array<Vec3, 8> corners{};
            Vec3 centre{};
            for (int corner = 0; corner < 4; ++corner) {
                const Vec3 near = math::point(*from_clip, {corner & 1 ? 1.0f : -1.0f, corner & 2 ? 1.0f : -1.0f, reversed_ ? 1.0f : 0.0f});
                const Vec3 along = math::normalized(near - eye);
                corners[static_cast<std::size_t>(corner)] = near, corners[static_cast<std::size_t>(corner) + 4] = eye + along * shadows->distance;
            }
            for (const Vec3& corner : corners) centre = centre + corner * 0.125f;
            float radius = 0;
            for (const Vec3& corner : corners) radius = std::max(radius, math::length(corner - centre));
            const Vec3 aside = math::normalized(math::cross(std::abs(forward.y) < 0.99f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, forward)), above = math::cross(forward, aside);
            const float deep = shadows->behind + 2 * radius;
            Mat4 to_light;  // rows: aside, above, forward — each a share of the map
            const auto row = [&](int which, Vec3 axis, float scale, float shift) {
                to_light.at(0, which) = axis.x * scale, to_light.at(1, which) = axis.y * scale, to_light.at(2, which) = axis.z * scale;
                to_light.at(3, which) = -math::dot(axis, centre) * scale + shift;
            };
            row(0, aside, 1.0f / radius, 0), row(1, above, 1.0f / radius, 0), row(2, forward, 1.0f / deep, (shadows->behind + radius) / deep);
            const float texel = 2 * radius / static_cast<float>(shadows->size);
            for (int which = 0; which < 3; ++which) surface.to_light[which] = row_of(to_light, which);
            surface.shadow = {static_cast<float>(*sun), texel * 2.0f, texel * 1.5f / deep, 0};

            list.begin_render({shadows->map, rhi::LoadOp::clear, {1, 0, 0, 1}}, {shadows->depth, rhi::LoadOp::clear, 1.0f});
            list.set_viewport(0, 0, static_cast<float>(shadows->size), static_cast<float>(shadows->size));
            list.set_pipeline(shadow_pipeline_);
            const mlibs::geom::Frustum sees = mlibs::geom::Frustum::of(to_light);
            for (const scene::Instance& instance : instances) {
                if (instance.hidden || !instance.casts || instance.mesh >= meshes_.size() || !meshes_[instance.mesh].corners || lets_light(instance)) continue;
                const Mat4 through = to_light * instance.world;
                DrawUniforms uniforms{};
                for (int which = 0; which < 4; ++which) uniforms.to_clip[which] = row_of(through, which);
                // The clusters the map can hold: what the sun's box does not reach casts nothing into it.
                if (shadow_runs_for(meshes_[instance.mesh], instance.world, sees, options.cull_clusters)) {
                    casting(instance, {});
                    list.push_uniforms(rhi::Stage::vertex, 0, uniforms);
                    draw_runs(list, meshes_[instance.mesh]);
                }
                ++last_.casters;
            }
            list.end_render();
            map = shadows->map;
        }
    }
    // The lamps' map: six views about each of the first lamps and spots, a row a lamp and a tile a view.
    rhi::Texture lamp_map = no_shadow_;
    if (shadows && options.shadows && !traced && shadows->lamps_map && shadows->lamps_depth && shadows->lamps > 0 && shadows->lamp_size > 0) {
        const float side = static_cast<float>(shadows->lamp_size);
        surface.lamp_shadow = {side, 0, 1.0f / (side * 6), 1.0f / (side * static_cast<float>(shadows->lamps))};
        list.begin_render({shadows->lamps_map, rhi::LoadOp::clear, {1, 0, 0, 1}}, {shadows->lamps_depth, rhi::LoadOp::clear, 1.0f});
        list.set_pipeline(lamp_shadow_pipeline_);
        struct Face {
            Vec3 axis, right, up;
        };
        // The same six, in the same order, as the shader's lookup.
        constexpr std::array<Face, 6> faces{Face{{1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, Face{{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, Face{{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},
                                            Face{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, Face{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  Face{{0, 0, -1}, {1, 0, 0}, {0, 1, 0}}};
        for (std::uint32_t which = 0; which < last_.lamps && last_.lamps_shadowed < shadows->lamps; ++which) {
            LampUniforms& lamp = surface.lamps[which];
            if (lamp.colour_kind.w < 0.5f) continue;  // a sun
            const Vec3 at{lamp.at_range.x, lamp.at_range.y, lamp.at_range.z}, toward{lamp.toward_cone.x, lamp.toward_cone.y, lamp.toward_cone.z};
            const float reach = lamp.at_range.w, near = std::min(0.02f, reach * 0.5f);
            const std::uint32_t row = last_.lamps_shadowed++;
            lamp.shadow = {static_cast<float>(row), 0, 0, 0};
            // A spot looks one way: a view its cone does not reach (a view's corner is 54.7° off its middle) is left clear.
            const float spot_reach = lamp.colour_kind.w > 1.5f ? static_cast<float>(math::det::cos(std::min(static_cast<double>(cones[which]) + 0.9554, 3.14159265))) : -2.0f;
            for (std::uint32_t number = 0; number < faces.size(); ++number) {
                const Face& face = faces[number];
                if (math::dot(face.axis, toward) < spot_reach) continue;
                Mat4 to_face;
                const auto set = [&](int into, Vec3 axis, float scale, float shift) {
                    to_face.at(0, into) = axis.x * scale, to_face.at(1, into) = axis.y * scale, to_face.at(2, into) = axis.z * scale;
                    to_face.at(3, into) = -math::dot(axis, at) * scale + shift;
                };
                const float deepens = reach / (reach - near);
                set(0, face.right, 1, 0), set(1, face.up, 1, 0), set(2, face.axis, deepens, -near * deepens), set(3, face.axis, 1, 0);
                list.set_viewport(static_cast<float>(number) * side, static_cast<float>(row) * side, side, side);
                const mlibs::geom::Frustum sees = mlibs::geom::Frustum::of(to_face);
                for (const scene::Instance& instance : instances) {
                    if (instance.hidden || !instance.casts || instance.mesh >= meshes_.size() || !meshes_[instance.mesh].corners || lets_light(instance)) continue;
                    const Mat4 through = to_face * instance.world;
                    DrawUniforms uniforms{};
                    for (int into = 0; into < 4; ++into) uniforms.to_clip[into] = row_of(through, into);
                    for (int into = 0; into < 3; ++into) uniforms.to_world[into] = row_of(instance.world, into);
                    // One face of the six sees a sixth of what is around the lamp, and no further than it reaches.
                    if (!shadow_runs_for(meshes_[instance.mesh], instance.world, sees, options.cull_clusters)) continue;
                    casting(instance, lamp.at_range);
                    list.push_uniforms(rhi::Stage::vertex, 0, uniforms);
                    draw_runs(list, meshes_[instance.mesh]);
                }
                ++last_.lamp_views;
            }
        }
        list.end_render();
        lamp_map = shadows->lamps_map;
    }
    const auto shown = [&](float linear) {
        if (light_) return linear;
        return static_cast<float>(math::color::display_of_linear(std::clamp(linear, 0.0f, 1.0f)));
    };
    // Surfaces that let light through are drawn after what is whole, reading its light at every size (the
    // reference's second stage) — where the target holds the light itself; else as what lets nothing through.
    const auto lets_through = [&](const scene::Draw& draw) { return light_ && behind_.drawn && materials[draw.material].transmission > 0 && materials[draw.material].metallic < 1; };
    const auto there = [&](const scene::Draw& draw) { return draw.instance < instances.size() && draw.mesh < meshes_.size() && meshes_[draw.mesh].corners && draw.material < materials.size(); };
    const bool glass = std::ranges::any_of(extracted.draws, [&](const scene::Draw& draw) { return there(draw) && lets_through(draw); });
    // Where the target holds the light itself its fourth is how much is drawn at a pixel (the reference's
    // `Targets::clear`, one less it): nothing yet. The depth is kept where the glass is drawn after.
    // Lit by the surroundings' picture: the options name one and one is loaded.
    const bool pictured = options.environment.on && options.environment.picture && about_.sheet;
    // What draws the frame: the pass with rays; else the one that reads the picture, or the pass's own — each made the
    // first time a frame draws with it.
    const bool drawable = traced || (pictured ? made_for(about_.pipeline, *about_.shader, "mrender.mesh.about") : made_for(pipeline_, shaders::mesh::mesh_fs, "mrender.mesh"));
    if (!drawable || (many && !looks(width, height))) {
        // Nothing to draw it with, or to look on: the background alone, and every draw told as missing.
        list.begin_render({colour, rhi::LoadOp::clear, {shown(options.background.x), shown(options.background.y), shown(options.background.z), 1.0f}});
        list.end_render();
        last_.missing += static_cast<std::uint32_t>(extracted.draws.size());
        return;
    }
    rhi::ColorTarget onto{colour, rhi::LoadOp::clear, {shown(options.background.x), shown(options.background.y), shown(options.background.z), light_ ? 0.0f : 1.0f}};
    if (many) onto.texture = many_colour_, onto.resolve = colour;
    list.begin_render(onto, {.texture = many ? many_depth_ : depth, .load = rhi::LoadOp::clear, .clear_depth = reversed_ ? 0.0f : 1.0f, .store = glass});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    // The background through the fog, before anything: each pixel along its own ray — the surroundings' picture
    // there, where that is what is behind.
    const bool behind = pictured && options.environment.behind && about_sky_[0];
    // Surfaces that fade into what is behind them: into the background, or (2) into the picture there.
    if (options.fog.into_background) surface.fog_shape.w = behind ? 2.0f : 1.0f;
    if (const std::optional<Mat4> from_clip = options.fog.density > 0 || behind || options.edges ? math::inverse(clip) : std::nullopt) {
        struct SkyUniforms {
            Row from_clip[4];
            Row eye, background, fog, fog_shape, edges;
        } sky{};
        for (int row = 0; row < 4; ++row) sky.from_clip[row] = row_of(*from_clip, row);
        sky.eye = of(eye), sky.background = of(options.background, light_ ? 1.0f : 0.0f), sky.fog = surface.fog, sky.fog_shape = surface.fog_shape, sky.edges = surface.edges;
        list.set_pipeline((behind ? about_sky_ : sky_pipeline_)[many ? 1 : 0]);
        list.push_uniforms(rhi::Stage::fragment, 0, sky);
        if (behind) list.bind_texture(rhi::Stage::fragment, 0, about_.sheet, about_.between), list.push_uniforms(rhi::Stage::fragment, 1, about_.said);
        list.bind_vertex_buffer(0, cover_);
        list.draw(3);
    }
    last_.about = pictured ? 1 : 0;
    surface.rays_jitter.w = pictured ? 1.0f : 0.0f;
    // What a pass of the frame binds of the surroundings and of the rays (the pass with rays reads both always).
    const auto bind_about = [&] {
        if (!pictured && !traced) return;
        list.bind_texture(rhi::Stage::fragment, 15, pictured ? about_.sheet : no_shadow_, pictured ? about_.between : nearest_);
        list.push_uniforms(rhi::Stage::fragment, 1, about_.said);
        if (!traced) return;
        const std::array<rhi::Buffer, 4> read{rays_.nodes, rays_.triangles, rays_.corners, rays_.things};
        for (std::uint32_t slot = 0; slot < read.size(); ++slot) list.bind_storage(rhi::Stage::fragment, slot, read[slot]);
    };
    const bool opened = shadows && shadows->open && width > 0 && height > 0;
    // The frame's pass, and what every draw of it reads.
    const auto bind_pass = [&] {
        list.set_pipeline((traced ? rays_.pipeline : pictured ? about_.pipeline : pipeline_)[many ? 1 : 0]);
        bind_about();
        list.bind_texture(rhi::Stage::fragment, 10, shares_, share_between_);
        list.bind_texture(rhi::Stage::fragment, 14, more_.sheet ? more_.sheet : no_shadow_, more_.sheet ? share_between_ : nearest_);
        list.bind_texture(rhi::Stage::fragment, 0, map, nearest_);
        list.bind_texture(rhi::Stage::fragment, 1, lamp_map, nearest_);
        list.bind_texture(rhi::Stage::fragment, 3, opened ? shadows->open : no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 8, no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 9, no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 11, no_shadow_, nearest_);
    };
    bind_pass();
    if (opened) surface.open = {1, 0, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};
    surface.background = of(options.background);
    for (int row = 0; row < 4; ++row) surface.to_screen[row] = row_of(clip, row);
    // What the frame's view holds, aside by its jitter as the corners are drawn.
    const mlibs::geom::Frustum frustum = mlibs::geom::Frustum::of(aside_of(options.jitter, width, height) * clip);
    // The surfaces seen through are laid over the frame afterwards, where the caller gave the layers' textures
    // and the target holds the light itself; else they are drawn here, whole.
    const bool layered = layers && light_ && layers->count > 0 && layers->behind && layers->deep[0] && layers->deep[1] && layers->depth && layers->layer && layers->gathered &&
                         std::ranges::any_of(extracted.draws, [&](const scene::Draw& draw) { return there(draw) && materials[draw.material].see_through; }) && layers_made(traced, pictured);
    // One draw: its uniforms, its pictures, its clusters that may show. `counted`: into the frame's numbers.
    // `farther`: its depth that much farther than it lies.
    const auto put = [&](const scene::Draw& draw, bool counted, float farther = 0) {
        const scene::Instance& instance = instances[draw.instance];
        const Mat4 to_clip = aside_of(options.jitter, width, height) * cut.further * clip * instance.world;
        const std::optional<Mat4> back = math::inverse(instance.world);
        const Mat4 for_normals = back ? math::transposed(*back) : instance.world;
        DrawUniforms uniforms{};
        for (int row = 0; row < 4; ++row) uniforms.to_clip[row] = row_of(to_clip, row);
        const Row& w = uniforms.to_clip[3];
        Row&       z = uniforms.to_clip[2];
        if (farther != 0) z = {z.x + farther * w.x, z.y + farther * w.y, z.z + farther * w.z, z.w + farther * w.w};
        for (int row = 0; row < 3; ++row) uniforms.to_world[row] = row_of(instance.world, row), uniforms.normals[row] = row_of(for_normals, row);
        const Material& material = materials[draw.material];
        surface.base = of(material.base), surface.emissive = of(material.emissive);
        surface.shine = {std::clamp(material.roughness, 0.04f, 1.0f), std::clamp(material.metallic, 0.0f, 1.0f), 0.0f, light_ ? 1.0f : 0.0f};
        // Its picture, where the material names one that is loaded and the mesh says where its corners are in it
        // by the set the picture is laid by.
        const auto sheet_of = [&](std::uint32_t which, const Placing& placing) {
            return which < textures_.size() && textures_[which].texture && meshes_[draw.mesh].placed[placing.set ? 1 : 0] ? &textures_[which] : nullptr;
        };
        const auto said = [](const Sheet* named, float last) { return named ? Row{named->width, named->height, named->sizes, last} : Row{}; };
        const Sheet* sheet = sheet_of(material.texture, material.placing.base);
        surface.picture = said(sheet, 0);
        // The surface's other pictures (roughness and metal, the normal, emission, shade), as the reference reads them.
        const std::array<const Sheet*, 4> more{sheet_of(material.surface, material.placing.surface), sheet_of(material.normal, material.placing.normal), sheet_of(material.glow, material.placing.glow),
                                               sheet_of(material.shade, material.placing.shade)};
        surface.surface_picture = said(more[0], 0), surface.normal_picture = said(more[1], material.normal_scale);
        surface.glow_picture = said(more[2], 0), surface.shade_picture = said(more[3], material.shade_strength);
        surface.own = {material.roughness, material.metallic, material.unlit ? 1.0f : 0.0f, mirrors(instance.world) ? 1.0f : 0.0f};
        const std::array<const Placing*, 5> laid{&material.placing.base, &material.placing.surface, &material.placing.normal, &material.placing.glow, &material.placing.shade};
        for (std::size_t which = 0; which < laid.size(); ++which) surface.placing[which * 2] = across_of(*laid[which]), surface.placing[which * 2 + 1] = down_of(*laid[which]);
        surface.cut = {cut.way, material.cutout, material.opacity, material.two_sided ? 1.0f : 0.0f};
        // What goes through it, and its pictures of that.
        const std::array<const Sheet*, 2> clearness{sheet_of(material.clearness, material.placing.clearness), sheet_of(material.thick, material.placing.thick)};
        const bool infinite = !(material.attenuation_distance < std::numeric_limits<float>::infinity());
        // (Where the target does not hold the light itself nothing is read behind: the surface lets nothing through.)
        surface.lets = {light_ && behind_.drawn ? std::clamp(material.transmission, 0.0f, 1.0f) : 0.0f, std::max(material.thickness, 0.0f), material.ior, infinite ? 0.0f : material.attenuation_distance};
        surface.attenuation = of(material.attenuation);
        // What it mirrors, as the reference works it out (a metal's part is the shader's, by its picture).
        Material dielectric = material;
        dielectric.metallic = 0;
        const Mirrors ends = mirrors_of(dielectric);
        surface.mirrors = of(ends.head_on, ends.edge);
        surface.sheen = of(material.sheen, material.sheen_roughness);
        surface.film = {std::clamp(material.iridescence, 0.0f, 1.0f), material.film_ior, material.film_thickness, material.film_thinnest};
        surface.drawn = {std::clamp(material.anisotropy, 0.0f, 1.0f), static_cast<float>(math::det::cos(static_cast<double>(material.anisotropy_rotation))),
                         static_cast<float>(math::det::sin(static_cast<double>(material.anisotropy_rotation))), 0};
        surface.coat = {std::clamp(material.clearcoat, 0.0f, 1.0f), std::clamp(material.clearcoat_roughness, 0.04f, 1.0f), material.clearcoat_roughness, 0};
        // Its other pictures, where they are on the sheet and the mesh says where its corners are in them.
        surface.more_shape = more_.sheet ? Row{1, 0, 1.0f / more_.width, 1.0f / more_.height} : Row{};
        const std::array<std::pair<std::uint32_t, const Placing*>, 7> others{std::pair{material.coat, &material.placing.coat}, std::pair{material.coat_rough, &material.placing.coat_rough},
                                                                             std::pair{material.coat_normal, &material.placing.coat_normal}, std::pair{material.sheen_picture, &material.placing.sheen},
                                                                             std::pair{material.anisotropy_picture, &material.placing.anisotropy}, std::pair{material.film, &material.placing.film},
                                                                             std::pair{material.film_thick, &material.placing.film_thick}};
        for (std::size_t which = 0; which < others.size(); ++which) {
            const auto [texture, laid_by] = others[which];
            const bool there = more_.sheet && texture < more_.tiles.size() && more_.tiles[texture][2] > 0 && meshes_[draw.mesh].placed[laid_by->set ? 1 : 0];
            const std::array<float, 8> tile = there ? more_.tiles[texture] : std::array<float, 8>{};
            surface.more[which * 2] = {tile[0], tile[1], tile[2], tile[3]};
            surface.more[which * 2 + 1] = {tile[4], tile[5], tile[6], which == 2 ? material.coat_normal_scale : 0.0f};
            surface.more_placing[which * 2] = across_of(*laid_by), surface.more_placing[which * 2 + 1] = down_of(*laid_by);
            if (counted && there) ++last_.textured;
        }
        surface.clearness_picture = said(clearness[0], 0), surface.thick_picture = said(clearness[1], 0);
        surface.placing[10] = across_of(material.placing.clearness), surface.placing[11] = down_of(material.placing.clearness);
        surface.placing[12] = across_of(material.placing.thick), surface.placing[13] = down_of(material.placing.thick);
        for (int row = 0; row < 3; ++row) surface.world[row] = row_of(instance.world, row), surface.back[row] = row_of(back ? *back : instance.world, row);
        // Its clusters that may show: one outside the view or wholly facing away is left out (as the reference
        // leaves it out), and those that follow one another in the corners are one draw call.
        const Loaded& loaded = meshes_[draw.mesh];
        // (A surface seen from both sides has no side to be turned away.)
        runs_for(loaded, instance.world, material.two_sided ? std::nullopt : back, frustum, eye, options.cull_clusters, counted);
        if (runs_.empty()) return;  // nothing of it may show: no draw, nothing bound
        list.bind_texture(rhi::Stage::fragment, 2, sheet ? sheet->texture : no_shadow_, sheet ? sheet->through : nearest_);
        for (std::uint32_t slot = 0; slot < more.size(); ++slot) list.bind_texture(rhi::Stage::fragment, 4 + slot, more[slot] ? more[slot]->texture : no_shadow_, more[slot] ? more[slot]->through : nearest_);
        for (std::uint32_t slot = 0; slot < clearness.size(); ++slot)
            list.bind_texture(rhi::Stage::fragment, 12 + slot, clearness[slot] ? clearness[slot]->texture : no_shadow_, clearness[slot] ? clearness[slot]->through : nearest_);
        if (counted && (sheet || more[0] || more[1] || more[2] || more[3] || clearness[0] || clearness[1])) ++last_.textured;
        if (counted && material.transmission > 0) ++last_.glass;
        list.push_uniforms(rhi::Stage::vertex, 0, uniforms);
        list.push_uniforms(rhi::Stage::fragment, 0, surface);
        draw_runs(list, loaded);
        if (counted) {
            ++last_.draws, last_.runs += static_cast<std::uint32_t>(runs_.size());
            for (const Run& run : runs_) last_.triangles += run.count / 3;
        }
    };
    // By rays a pixel is dear: depth alone first, so that what another surface hides is not shaded — a closed thing's
    // far side, what stands behind. The picture is the same to the byte: that depth lies a hair farther than the
    // surfaces do (`mesh_ahead_fs`). Only where a pixel is looked at once: with four looks the software device's
    // picture is not the same after it.
    if (traced && !many) {
        list.set_pipeline(rays_.ahead);
        for (const scene::Draw& draw : extracted.draws)
            if (there(draw) && !materials[draw.material].see_through && !lets_through(draw) && !(materials[draw.material].cutout > 0))
                put(draw, false, reversed_ ? -4e-6f : 4e-6f);
        bind_pass();
    }
    for (const scene::Draw& draw : extracted.draws) {
        if (!there(draw)) {
            ++last_.missing;
            continue;
        }
        if (materials[draw.material].see_through) {
            ++last_.through;
            if (layered) continue;
            ++last_.through_whole;
        } else if (lets_through(draw)) {
            continue;
        }
        put(draw, true);
    }
    list.end_render();
    // The light of what is whole at every size, then what lets light through over it.
    rhi::Texture behind_sheet = no_shadow_;
    if (glass) {
        std::array<std::array<float, 4>, 16> squares{};
        last_.behind_sizes = keep_behind(list, colour, width, height, squares);
        if (last_.behind_sizes > 0) {
            behind_sheet = behind_.sheet;
            const std::uint32_t sheet_width = width + std::max(width / 2, 1u);
            std::uint32_t sheet_height = height;
            for (std::uint32_t size = 1; size < last_.behind_sizes; ++size) sheet_height = std::max(sheet_height, static_cast<std::uint32_t>(squares[size][1] + squares[size][3]));
            surface.behind = {1, static_cast<float>(last_.behind_sizes), 1.0f / static_cast<float>(sheet_width), 1.0f / static_cast<float>(sheet_height)};
            for (std::size_t size = 0; size < squares.size(); ++size) surface.behind_squares[size] = {squares[size][0], squares[size][1], squares[size][2], squares[size][3]};
        }
        // Where a solid lets light through: how far what is whole is and the solids' far sides, for the way out.
        const bool solids = std::ranges::any_of(extracted.draws, [&](const scene::Draw& draw) { return there(draw) && lets_through(draw) && !materials[draw.material].see_through && materials[draw.material].thickness > 0; }) &&
                            keep_solids(list, scene, extracted, view, width, height, options.jitter);
        surface.solid = solids ? Row{1, 0, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)} : Row{};
        if (many) {
            // Four looks again, each beginning from the mean of what is whole (the looks themselves are not kept past
            // their resolve), with the depth of each.
            list.copy(colour, rhi::Region{0, 0, width, height}, many_kept_);
            list.begin_render({many_colour_, rhi::LoadOp::clear, {0, 0, 0, 0}, colour}, {.texture = many_depth_, .load = rhi::LoadOp::load});
            list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
            list.set_pipeline(again_pipeline_);
            list.push_uniforms(rhi::Stage::fragment, 0, Row{0, 0, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)});
            list.bind_texture(rhi::Stage::fragment, 0, many_kept_, nearest_);
            list.bind_vertex_buffer(0, cover_);
            list.draw(3);
        } else {
            list.begin_render({colour, rhi::LoadOp::load}, {.texture = depth, .load = rhi::LoadOp::load});
            list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
        }
        list.set_pipeline((traced ? rays_.pipeline : pictured ? about_.pipeline : pipeline_)[many ? 1 : 0]);
        bind_about();
        list.bind_texture(rhi::Stage::fragment, 10, shares_, share_between_);
        list.bind_texture(rhi::Stage::fragment, 14, more_.sheet ? more_.sheet : no_shadow_, more_.sheet ? share_between_ : nearest_);
        list.bind_texture(rhi::Stage::fragment, 0, map, nearest_);
        list.bind_texture(rhi::Stage::fragment, 1, lamp_map, nearest_);
        list.bind_texture(rhi::Stage::fragment, 3, opened ? shadows->open : no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 8, solids ? behind_.whole : no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 9, solids ? behind_.far_sides : no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 11, behind_sheet, share_between_);
        for (const scene::Draw& draw : extracted.draws)
            if (there(draw) && !materials[draw.material].see_through && lets_through(draw)) put(draw, true);
        list.end_render();
    }
    if (!layered || last_.through == 0) return;

    // How deep what stops the eye is, as a picture the layers read: the same corners through the same view, the
    // pixels the frame left out left out.
    const float far = reversed_ ? 0.0f : 1.0f;
    {
        struct Who {
            Row           eye;
            std::uint32_t number = 0, spare[3]{};
            WholeUniforms whole;
        };
        list.begin_render({layers->behind, rhi::LoadOp::clear, {far, 0, 0, 0}}, {layers->depth, rhi::LoadOp::clear, far});
        list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
        list.set_pipeline(deep_pipeline_);
        for (const scene::Draw& draw : extracted.draws) {
            if (!there(draw) || materials[draw.material].see_through) continue;
            const scene::Instance& instance = instances[draw.instance];
            const Material& material = materials[draw.material];
            const Mat4 to_clip = aside_of(options.jitter, width, height) * cut.further * clip * instance.world;
            const std::optional<Mat4> back = math::inverse(instance.world);
            const Mat4 for_normals = back ? math::transposed(*back) : instance.world;
            DrawUniforms uniforms{};
            for (int row = 0; row < 4; ++row) uniforms.to_clip[row] = row_of(to_clip, row);
            for (int row = 0; row < 3; ++row) uniforms.to_world[row] = row_of(instance.world, row), uniforms.normals[row] = row_of(for_normals, row);
            const Sheet* sheet = cover_of(material, draw.mesh);
            const WholeUniforms whole{sheet ? Row{sheet->width, sheet->height, sheet->sizes, 0} : Row{}, {material.cutout, material.opacity, material.two_sided ? 1.0f : 0.0f, mirrors(instance.world) ? 1.0f : 0.0f}, across_of(material.placing.base), down_of(material.placing.base)};
            runs_for(meshes_[draw.mesh], instance.world, material.two_sided ? std::nullopt : back, frustum, eye, options.cull_clusters, false);
            if (runs_.empty()) continue;
            list.bind_texture(rhi::Stage::fragment, 0, sheet ? sheet->texture : no_shadow_, sheet ? sheet->through : nearest_);
            list.push_uniforms(rhi::Stage::vertex, 0, uniforms);
            list.push_uniforms(rhi::Stage::fragment, 0, Who{of(eye, cut.way), 0, {}, whole});
            draw_runs(list, meshes_[draw.mesh]);
        }
        list.end_render();
    }
    // The layers, from the nearest: each drawn by itself, then put under the ones before it. In them the slots of the
    // solids' pictures hold the layers' depths, so no solid's far side is asked: a see-through surface that lets light
    // through goes its material's thickness straight on.
    surface.solid = {};
    struct LaidUniforms {
        Row size;
    } const laid{{static_cast<float>(width), static_cast<float>(height), 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)}};
    const auto lay = [&](rhi::GraphicsPipeline pipeline, rhi::Texture onto, rhi::LoadOp load, rhi::Texture from) {
        list.begin_render({onto, load, {0, 0, 0, 0}});
        list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
        list.set_pipeline(pipeline);
        list.push_uniforms(rhi::Stage::fragment, 0, laid);
        list.bind_texture(rhi::Stage::fragment, 0, from, nearest_);
        list.bind_vertex_buffer(0, cover_);
        list.draw(3);
        list.end_render();
    };
    last_.layers = std::min(layers->count, 16u);
    for (std::uint32_t layer = 0; layer < last_.layers; ++layer) {
        const std::array<rhi::ColorTarget, 1> and_deep{rhi::ColorTarget{layers->deep[layer % 2], rhi::LoadOp::clear, {far, 0, 0, 0}}};
        list.begin_render({layers->layer, rhi::LoadOp::clear, {0, 0, 0, 0}}, {layers->depth, rhi::LoadOp::clear, far}, and_deep);
        list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
        list.set_pipeline(traced ? rays_.through : pictured ? about_.through : through_pipeline_);
        bind_about();
        list.bind_texture(rhi::Stage::fragment, 10, shares_, share_between_);
        list.bind_texture(rhi::Stage::fragment, 14, more_.sheet ? more_.sheet : no_shadow_, more_.sheet ? share_between_ : nearest_);
        list.bind_texture(rhi::Stage::fragment, 0, map, nearest_);
        list.bind_texture(rhi::Stage::fragment, 1, lamp_map, nearest_);
        list.bind_texture(rhi::Stage::fragment, 3, opened ? shadows->open : no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 8, layers->behind, nearest_);
        list.bind_texture(rhi::Stage::fragment, 9, layer > 0 ? layers->deep[(layer + 1) % 2] : no_shadow_, nearest_);
        list.bind_texture(rhi::Stage::fragment, 11, behind_sheet, share_between_);
        surface.through = {1, layer > 0 ? 1.0f : 0.0f, laid.size.z, laid.size.w};
        for (const scene::Draw& draw : extracted.draws)
            if (there(draw) && materials[draw.material].see_through) put(draw, layer == 0);
        list.end_render();
        lay(under_pipeline_, layers->gathered, layer == 0 ? rhi::LoadOp::clear : rhi::LoadOp::load, layers->layer);
    }
    lay(laid_pipeline_, colour, rhi::LoadOp::load, layers->gathered);
}

rhi::Result<Glow> Glow::make(rhi::Device& device) {
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
    auto spread = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::glow::glow_vs,
                                                          .fragment = &shaders::glow::spread_fs,
                                                          .vertex_buffers = layout,
                                                          .target = rhi::Format::rgba16_float,
                                                          .blend = rhi::Blend::replace(),
                                                          .label = "mrender.mesh.glow.spread"});
    auto shown = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::glow::glow_vs,
                                                         .fragment = &shaders::glow::shown_fs,
                                                         .vertex_buffers = layout,
                                                         .blend = rhi::Blend::replace(),
                                                         .label = "mrender.mesh.glow.shown"});
    const rhi::Blend adds{true, rhi::BlendFactor::one, rhi::BlendFactor::one, rhi::BlendOp::add, rhi::BlendFactor::one, rhi::BlendFactor::one, rhi::BlendOp::add};
    auto gathered = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::glow::glow_vs,
                                                            .fragment = &shaders::glow::gathered_fs,
                                                            .vertex_buffers = layout,
                                                            .target = rhi::Format::rgba16_float,
                                                            .blend = adds,
                                                            .label = "mrender.mesh.glow.gathered"});
    auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
    auto cover = device.create(rhi::BufferDesc{3 * sizeof(Corner), rhi::BufferUsage::vertex, "mrender.mesh.glow.cover"});
    Glow glow;
    glow.device_ = &device;
    if (spread) glow.spread_ = *spread;
    if (shown) glow.shown_ = *shown;
    if (gathered) glow.gathered_ = *gathered;
    if (nearest) glow.nearest_ = *nearest;
    if (cover) glow.cover_ = *cover;
    if (!spread) return std::unexpected(spread.error());  // `glow` releases what was made
    if (!shown) return std::unexpected(shown.error());
    if (!gathered) return std::unexpected(gathered.error());
    if (!nearest) return std::unexpected(nearest.error());
    if (!cover) return std::unexpected(cover.error());
    const std::array<Corner, 3> corners{Corner{{-1, -1, 0}, {}}, Corner{{3, -1, 0}, {}}, Corner{{-1, 3, 0}, {}}};
    rhi::CommandList list;
    list.upload(*cover, 0, std::span<const Corner>(corners));
    auto submitted = device.submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    if (auto waited = device.wait(*submitted); !waited) return std::unexpected(waited.error());
    return glow;
}
Glow::Glow(Glow&& other) noexcept
    : device_(std::exchange(other.device_, nullptr)), spread_(std::exchange(other.spread_, {})), shown_(std::exchange(other.shown_, {})), gathered_(std::exchange(other.gathered_, {})), nearest_(std::exchange(other.nearest_, {})),
      cover_(std::exchange(other.cover_, {})), lens_(std::exchange(other.lens_, {})), lens_width_(other.lens_width_), lens_height_(other.lens_height_) {}
Glow& Glow::operator=(Glow&& other) noexcept {
    if (this != &other) {
        release();
        device_ = std::exchange(other.device_, nullptr), spread_ = std::exchange(other.spread_, {}), shown_ = std::exchange(other.shown_, {}), gathered_ = std::exchange(other.gathered_, {});
        nearest_ = std::exchange(other.nearest_, {}), cover_ = std::exchange(other.cover_, {}), lens_ = std::exchange(other.lens_, {}), lens_width_ = other.lens_width_, lens_height_ = other.lens_height_;
    }
    return *this;
}
Glow::~Glow() { release(); }
void Glow::release() noexcept {
    if (!device_) return;
    if (spread_) device_->destroy(spread_);
    if (shown_) device_->destroy(shown_);
    if (gathered_) device_->destroy(gathered_);
    if (nearest_) device_->destroy(nearest_);
    if (cover_) device_->destroy(cover_);
    if (lens_) device_->destroy(lens_);
    device_ = nullptr;
}

void Glow::record(rhi::CommandList& list, rhi::Texture light, rhi::Texture one, rhi::Texture other, rhi::Texture colour, std::uint32_t width, std::uint32_t height, const Develop& how) {
    struct Uniforms {
        Row size, along, amount, lens, grade, shadows, lights;
        std::uint32_t frame[4]{};
    } uniforms{};
    const Bloom& bloom = how.bloom;
    const Tone& tone = how.tone;
    uniforms.size = {static_cast<float>(width), static_cast<float>(height), 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};
    uniforms.amount = {bloom.threshold, 0, tone.exposure, tone.neutral ? 2.0f : tone.filmic ? 1.0f : 0.0f};
    const bool graded = !(how.grade == Grade{});
    uniforms.lens = {how.vignette, how.grain, tone.dithered ? 1.0f : 0.0f, graded ? 1.0f : 0.0f};
    uniforms.grade = {how.grade.contrast, how.grade.saturation, 0, 0};
    const auto even = [](Vec3 of) { return of * (1 / std::max(0.2126f * of.x + 0.7152f * of.y + 0.0722f * of.z, 1e-4f)); };
    uniforms.shadows = of(even(how.grade.shadows)), uniforms.lights = of(even(how.grade.lights));
    const std::uint64_t frame = how.frame * math::golden;
    uniforms.frame[0] = static_cast<std::uint32_t>(frame), uniforms.frame[1] = static_cast<std::uint32_t>(frame >> 32);
    const auto pass = [&](rhi::GraphicsPipeline pipeline, rhi::Texture onto, rhi::LoadOp load, rhi::Texture from, rhi::Texture beside) {
        list.begin_render({onto, load, {0, 0, 0, 1}});
        list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
        list.set_pipeline(pipeline);
        list.push_uniforms(rhi::Stage::fragment, 0, uniforms);
        list.bind_texture(rhi::Stage::fragment, 0, from, nearest_);
        list.bind_texture(rhi::Stage::fragment, 1, beside, nearest_);
        list.bind_vertex_buffer(0, cover_);
        list.draw(3);
        list.end_render();
    };
    // One box of `radius` three times: along the rows (the first time from the light, taking what is above the
    // threshold), then down the columns; `other` then holds it.
    const auto spread = [&](int radius) {
        for (int number = 0; number < 3; ++number) {
            uniforms.along = {1, 0, static_cast<float>(radius), number == 0 ? 1.0f : 0.0f};
            pass(spread_, one, rhi::LoadOp::clear, number == 0 ? light : other, light);
            uniforms.along = {0, 1, static_cast<float>(radius), 0};
            pass(spread_, other, rhi::LoadOp::clear, one, light);
        }
    };
    // What is added to the light: nothing, the one spread, or the lens's three summed.
    rhi::Texture added{};
    if (bloom.strength > 0 && !bloom.wide && static_cast<int>(bloom.radius) >= 1) {
        spread(static_cast<int>(bloom.radius));
        added = other;
    } else if (bloom.strength > 0 && bloom.wide) {
        if (lens_width_ != width || lens_height_ != height) {
            if (lens_) device_->destroy(lens_);
            lens_ = {}, lens_width_ = width, lens_height_ = height;
            if (const auto made = device_->create(rhi::TextureDesc{rhi::Format::rgba16_float, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "mrender.mesh.glow.lens"})) lens_ = *made;
            else lens_width_ = 0;
        }
        for (const Vec2 part : lens_spreads) {
            const int radius = static_cast<int>(bloom.radius * part.x);
            if (radius < 1 || !lens_) continue;
            spread(radius);
            uniforms.amount.y = part.y;
            pass(gathered_, lens_, added ? rhi::LoadOp::load : rhi::LoadOp::clear, other, light);
            added = lens_;
        }
    }
    // With nothing added the strength is 0 and what is beside the light is the light itself: not read into the sum.
    uniforms.amount.y = added ? bloom.strength : 0.0f;
    pass(shown_, colour, rhi::LoadOp::clear, light, added ? added : light);
}

// The runs found of a mesh, a call each.
void Pass::draw_runs(rhi::CommandList& list, const Loaded& loaded) const {
    list.bind_vertex_buffer(0, loaded.corners);
    list.bind_index_buffer(loaded.indices, loaded.wide);
    for (const Run& run : runs_) list.draw_indexed(run.count, 1, run.first);
}

// A mesh's runs of triangles that may show in a view: every cluster but those outside it or wholly facing away
// from the eye (the reference's rule), the clusters that follow one another joined.
void Pass::runs_for(const Loaded& loaded, const Mat4& world, const std::optional<Mat4>& back, const mlibs::geom::Frustum& frustum, Vec3 eye, bool cull, bool counted) {
    runs_.clear();
    if (!cull || loaded.clusters.empty()) {
        runs_.push_back({0, loaded.count});
        if (counted) last_.clusters += static_cast<std::uint32_t>(loaded.clusters.size());
        return;
    }
    const std::array<float, 3> stretch{math::length(math::direction(world, {1, 0, 0})), math::length(math::direction(world, {0, 1, 0})), math::length(math::direction(world, {0, 0, 1}))};
    const float largest = std::max({stretch[0], stretch[1], stretch[2]}), smallest = std::min({stretch[0], stretch[1], stretch[2]});
    // A cluster's cone is a cone still only where the instance is stretched the same every way.
    const bool even = back && largest - smallest <= largest * 1e-4f;
    const Vec3 eye_in_mesh = even ? math::point(*back, eye) : Vec3{};
    for (const mlibs::geom::Cluster& cluster : loaded.clusters) {
        if (counted) ++last_.clusters;
        if (!frustum.holds(mlibs::geom::Sphere{math::point(world, cluster.bounds.centre), cluster.bounds.radius * largest})) {
            if (counted) ++last_.clusters_outside;
            continue;
        }
        if (even && mlibs::geom::faces_away(cluster, eye_in_mesh)) {
            if (counted) ++last_.clusters_away;
            continue;
        }
        const std::uint32_t first = std::min(cluster.first_index, loaded.count), count = std::min(cluster.triangle_count * 3, loaded.count - first);
        if (count == 0) continue;
        if (!runs_.empty() && runs_.back().first + runs_.back().count == first) runs_.back().count += count;
        else runs_.push_back({first, count});
    }
}

// A mesh's runs of corners a light's view can hold (false: none). Both sides of what casts are in a map, so
// nothing is left out for facing away.
bool Pass::shadow_runs_for(const Loaded& loaded, const Mat4& world, const mlibs::geom::Frustum& sees, bool cull) {
    const std::uint32_t before = last_.clusters, outside = last_.clusters_outside;
    runs_for(loaded, world, std::nullopt, sees, {}, cull, true);
    // Counted as the shadow views', not as the eye's.
    last_.shadow_clusters += last_.clusters - before, last_.shadow_clusters_outside += last_.clusters_outside - outside;
    last_.clusters = before, last_.clusters_outside = outside;
    last_.shadow_runs += static_cast<std::uint32_t>(runs_.size());
    for (const Run& run : runs_) last_.shadow_triangles += run.count / 3;
    return !runs_.empty();
}

void Pass::record_ids(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture ids, rhi::Texture depth, std::uint32_t width,
                      std::uint32_t height) {
    who_pass(list, scene, extracted, view, ids, depth, width, height, ids_pipeline_, false, {0, 0});
}
void Pass::record_depth(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture deep, rhi::Texture depth, std::uint32_t width,
                        std::uint32_t height) {
    who_pass(list, scene, extracted, view, deep, depth, width, height, depth_pipeline_, false, {0, 0}, Which::all, reversed_ ? 0.0f : 1.0f);
}
void Pass::record_who(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture who, rhi::Texture depth, std::uint32_t width,
                      std::uint32_t height, const Options& options) {
    who_pass(list, scene, extracted, view, who, depth, width, height, who_pipeline_, true, options.jitter);
}
void Pass::record_surface(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture surface, rhi::Texture depth,
                          std::uint32_t width, std::uint32_t height, const Options& options) {
    who_pass(list, scene, extracted, view, surface, depth, width, height, surface_pipeline_, false, options.jitter);
}
void Pass::who_pass(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture ids, rhi::Texture depth, std::uint32_t width,
                    std::uint32_t height, rhi::GraphicsPipeline pipeline, bool by_instance, math::Vec2 jitter, Which which, float cleared) {
    struct Who {
        Row           eye;
        std::uint32_t number = 0, spare[3]{};
        WholeUniforms whole;
    };
    const Mat4 clip = aside_of(jitter, width, height) * view.projection * view.view;
    const FarCut cut = far_cut(view.projection, reversed_);
    const std::optional<Mat4> camera = math::inverse(view.view);
    const Vec3 eye = camera ? math::point(*camera, {0, 0, 0}) : Vec3{};
    const std::span<const scene::Instance> instances = scene.instances();
    const mlibs::geom::Frustum frustum = mlibs::geom::Frustum::of(clip);
    list.begin_render({ids, rhi::LoadOp::clear, {cleared, 0, 0, 0}}, {depth, rhi::LoadOp::clear, reversed_ ? 0.0f : 1.0f});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    list.set_pipeline(pipeline);
    for (std::uint32_t number = 0; number < extracted.draws.size(); ++number) {
        const scene::Draw& draw = extracted.draws[number];
        if (draw.instance >= instances.size() || draw.mesh >= meshes_.size() || !meshes_[draw.mesh].corners) continue;
        const scene::Instance& instance = instances[draw.instance];
        const Mat4 to_clip = cut.further * clip * instance.world;
        const std::optional<Mat4> back = math::inverse(instance.world);
        const Mat4 for_normals = back ? math::transposed(*back) : instance.world;
        DrawUniforms uniforms{};
        for (int row = 0; row < 4; ++row) uniforms.to_clip[row] = row_of(to_clip, row);
        for (int row = 0; row < 3; ++row) uniforms.to_world[row] = row_of(instance.world, row), uniforms.normals[row] = row_of(for_normals, row);
        const Material* material = draw.material < materials_.size() ? &materials_[draw.material] : nullptr;
        if (material && material->see_through) continue;  // not what stops the eye
        const bool solid = material && material->transmission > 0 && material->thickness > 0;
        if ((which == Which::whole && material && material->transmission > 0) || (which == Which::solids && !solid)) continue;
        const Sheet* sheet = material ? cover_of(*material, draw.mesh) : nullptr;
        WholeUniforms whole{};
        if (material) whole = {sheet ? Row{sheet->width, sheet->height, sheet->sizes, 0} : Row{}, {material->cutout, material->opacity, material->two_sided ? 1.0f : 0.0f, 0}, across_of(material->placing.base), down_of(material->placing.base)};
        whole.cut.w = mirrors(instance.world) ? 1.0f : 0.0f;
        // (A solid's far side is wanted: no cluster is left out for facing away.)
        runs_for(meshes_[draw.mesh], instance.world, (material && material->two_sided) || which == Which::solids ? std::nullopt : back, frustum, eye, camera.has_value(), false);
        if (runs_.empty()) continue;
        list.bind_texture(rhi::Stage::fragment, 0, sheet ? sheet->texture : no_shadow_, sheet ? sheet->through : nearest_);
        list.push_uniforms(rhi::Stage::vertex, 0, uniforms);
        list.push_uniforms(rhi::Stage::fragment, 0, Who{of(eye, cut.way), by_instance ? static_cast<std::uint32_t>(instance.id & 0xffffffu) + 1 : number + 1, {}, whole});
        draw_runs(list, meshes_[draw.mesh]);
    }
    list.end_render();
}

void Pass::record_velocity(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture velocity, rhi::Texture depth,
                           std::uint32_t width, std::uint32_t height, const Options& options) {
    velocity_pass(list, scene, extracted, view, velocity, {}, depth, width, height, options);
}
void Pass::record_velocity_and_who(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture velocity, rhi::Texture who,
                                   rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options) {
    if (velocity_who_pipeline_) {
        velocity_pass(list, scene, extracted, view, velocity, who, depth, width, height, options);
        return;
    }
    record_who(list, scene, extracted, view, who, depth, width, height, options);
    record_velocity(list, scene, extracted, view, velocity, depth, width, height, options);
}
void Pass::velocity_pass(rhi::CommandList& list, const scene::Scene& scene, const scene::Extracted& extracted, const scene::View& view, rhi::Texture velocity, rhi::Texture who,
                         rhi::Texture depth, std::uint32_t width, std::uint32_t height, const Options& options) {
    struct VelocityDraw {
        Row to_clip[4];
        Row to_world[3];
        Row normals[3];
        Row before[4];
    };
    struct Moved {
        Row           eye, size_jitter, still;
        WholeUniforms whole;
    };
    const FarCut cut = far_cut(view.projection, reversed_);
    const Mat4 clip = view.projection * view.view, drawn_clip = aside_of(options.jitter, width, height) * cut.further * clip;
    const std::optional<Mat4> camera = math::inverse(view.view);
    const Vec3 eye = camera ? math::point(*camera, {0, 0, 0}) : Vec3{};
    const std::span<const scene::Instance> instances = scene.instances();
    const mlibs::geom::Frustum frustum = mlibs::geom::Frustum::of(drawn_clip);
    const rhi::DepthTarget cleared{depth, rhi::LoadOp::clear, reversed_ ? 0.0f : 1.0f};
    if (who) list.begin_render({velocity, rhi::LoadOp::clear, {0, 0, 0, 1}}, cleared, std::array<rhi::ColorTarget, 1>{rhi::ColorTarget{who, rhi::LoadOp::clear, {0, 0, 0, 0}}});
    else list.begin_render({velocity, rhi::LoadOp::clear, {0, 0, 0, 1}}, cleared);
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    list.set_pipeline(who ? velocity_who_pipeline_ : velocity_pipeline_);
    for (const scene::Draw& draw : extracted.draws) {
        if (draw.instance >= instances.size() || draw.mesh >= meshes_.size() || !meshes_[draw.mesh].corners) continue;
        const scene::Instance& instance = instances[draw.instance];
        const Mat4 to_clip = clip * instance.world, jittered = drawn_clip * instance.world;
        // Where it was a frame ago: its own place then, through the view then. New this frame: where it is.
        Mat4 before = to_clip;
        if (remembered_) {
            const auto found = std::ranges::lower_bound(before_ids_, instance.id);
            before = before_clip_ * (found != before_ids_.end() && *found == instance.id ? before_world_[static_cast<std::size_t>(found - before_ids_.begin())] : instance.world);
        }
        // A mesh given new corners since the last velocity: each corner from where it was then.
        const Loaded& loaded = meshes_[draw.mesh];
        const bool bent = remembered_ && loaded.bent && loaded.before;
        const std::optional<Mat4> back = math::inverse(instance.world);
        const Mat4 for_normals = back ? math::transposed(*back) : instance.world;
        const Material* material = draw.material < materials_.size() ? &materials_[draw.material] : nullptr;
        if (material && material->see_through) continue;  // not what stops the eye
        const Sheet* sheet = material ? cover_of(*material, draw.mesh) : nullptr;
        WholeUniforms whole{};
        if (material) whole = {sheet ? Row{sheet->width, sheet->height, sheet->sizes, 0} : Row{}, {material->cutout, material->opacity, material->two_sided ? 1.0f : 0.0f, 0}, across_of(material->placing.base), down_of(material->placing.base)};
        whole.cut.w = mirrors(instance.world) ? 1.0f : 0.0f;
        runs_for(meshes_[draw.mesh], instance.world, material && material->two_sided ? std::nullopt : back, frustum, eye, options.cull_clusters && camera.has_value(), false);
        if (runs_.empty()) continue;
        list.bind_texture(rhi::Stage::fragment, 0, sheet ? sheet->texture : no_shadow_, sheet ? sheet->through : nearest_);
        VelocityDraw uniforms{};
        for (int row = 0; row < 4; ++row) uniforms.to_clip[row] = row_of(jittered, row), uniforms.before[row] = row_of(before, row);
        for (int row = 0; row < 3; ++row) uniforms.to_world[row] = row_of(instance.world, row), uniforms.normals[row] = row_of(for_normals, row);
        list.push_uniforms(rhi::Stage::vertex, 0, uniforms);
        list.push_uniforms(rhi::Stage::fragment, 0,
                           Moved{of(eye, cut.way),
                                 {static_cast<float>(width), static_cast<float>(height), options.jitter.x, options.jitter.y},
                                 {before.values == to_clip.values ? 1.0f : 0.0f, static_cast<float>(static_cast<std::uint32_t>(instance.id & 0xffffffu) + 1), 0, 0},
                                 whole});
        list.bind_vertex_buffer(1, bent ? loaded.before : loaded.corners);
        draw_runs(list, loaded);
    }
    list.end_render();
    for (Loaded& loaded : meshes_) loaded.bent = false;
    // The scene's instances are in id order: what the next frame looks its things up in.
    before_ids_.clear(), before_world_.clear();
    for (const scene::Instance& instance : instances) before_ids_.push_back(instance.id), before_world_.push_back(instance.world);
    before_clip_ = clip;
    remembered_ = true;
}

rhi::Result<Temporal> Temporal::make(rhi::Device& device) {
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
    auto pipeline = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::resolve::resolve_vs,
                                                            .fragment = &shaders::resolve::resolve_fs,
                                                            .vertex_buffers = layout,
                                                            .target = rhi::Format::rgba16_float,
                                                            .blend = rhi::Blend::replace(),
                                                            .label = "mrender.mesh.resolve"});
    auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
    auto cover = device.create(rhi::BufferDesc{3 * sizeof(Corner), rhi::BufferUsage::vertex, "mrender.mesh.resolve.cover"});
    Temporal made;
    made.device_ = &device;
    if (pipeline) made.pipeline_ = *pipeline;
    if (nearest) made.nearest_ = *nearest;
    if (cover) made.cover_ = *cover;
    if (!pipeline) return std::unexpected(pipeline.error());  // `made` releases what was made
    if (!nearest) return std::unexpected(nearest.error());
    if (!cover) return std::unexpected(cover.error());
    const std::array<Corner, 3> corners{Corner{{-1, -1, 0}, {}}, Corner{{3, -1, 0}, {}}, Corner{{-1, 3, 0}, {}}};
    rhi::CommandList list;
    list.upload(*cover, 0, std::span<const Corner>(corners));
    auto submitted = device.submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    if (auto waited = device.wait(*submitted); !waited) return std::unexpected(waited.error());
    return made;
}
Temporal::Temporal(Temporal&& other) noexcept
    : device_(std::exchange(other.device_, nullptr)), pipeline_(std::exchange(other.pipeline_, {})), nearest_(std::exchange(other.nearest_, {})), cover_(std::exchange(other.cover_, {})) {}
Temporal& Temporal::operator=(Temporal&& other) noexcept {
    if (this != &other) {
        release();
        device_ = std::exchange(other.device_, nullptr), pipeline_ = std::exchange(other.pipeline_, {}), nearest_ = std::exchange(other.nearest_, {}), cover_ = std::exchange(other.cover_, {});
    }
    return *this;
}
Temporal::~Temporal() { release(); }
void Temporal::release() noexcept {
    if (!device_) return;
    if (pipeline_) device_->destroy(pipeline_);
    if (nearest_) device_->destroy(nearest_);
    if (cover_) device_->destroy(cover_);
    device_ = nullptr;
}

void Temporal::record(rhi::CommandList& list, rhi::Texture light, rhi::Texture velocity, rhi::Texture who, rhi::Texture who_before, rhi::Texture gathered_before, rhi::Texture gathered,
                      std::uint32_t width, std::uint32_t height, bool begun, float least) {
    struct Uniforms {
        Row size, how;
    } uniforms{{static_cast<float>(width), static_cast<float>(height), 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)}, {begun ? 1.0f : 0.0f, least, 0, 0}};
    list.begin_render({gathered, rhi::LoadOp::clear, {0, 0, 0, 0}});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    list.set_pipeline(pipeline_);
    list.push_uniforms(rhi::Stage::fragment, 0, uniforms);
    list.bind_texture(rhi::Stage::fragment, 0, light, nearest_);
    list.bind_texture(rhi::Stage::fragment, 1, velocity, nearest_);
    list.bind_texture(rhi::Stage::fragment, 2, who, nearest_);
    // With no last result the two are not read: something of the right kind stands in their places.
    list.bind_texture(rhi::Stage::fragment, 3, begun ? who_before : who, nearest_);
    list.bind_texture(rhi::Stage::fragment, 4, begun ? gathered_before : light, nearest_);
    list.bind_vertex_buffer(0, cover_);
    list.draw(3);
    list.end_render();
}

rhi::Result<Open> Open::make(rhi::Device& device) {
    const std::array<rhi::VertexBufferLayout, 1> layout{rhi::VertexBufferLayout{sizeof(Corner), false, attributes}};
    auto pipeline = device.create(rhi::GraphicsPipelineDesc{.vertex = &shaders::open::open_vs,
                                                            .fragment = &shaders::open::open_fs,
                                                            .vertex_buffers = layout,
                                                            .target = rhi::Format::r32_float,
                                                            .blend = rhi::Blend::replace(),
                                                            .label = "mrender.mesh.open"});
    auto nearest = device.create(rhi::SamplerDesc{rhi::Filter::nearest, rhi::Filter::nearest});
    auto cover = device.create(rhi::BufferDesc{3 * sizeof(Corner), rhi::BufferUsage::vertex, "mrender.mesh.open.cover"});
    Open made;
    made.device_ = &device;
    if (pipeline) made.pipeline_ = *pipeline;
    if (nearest) made.nearest_ = *nearest;
    if (cover) made.cover_ = *cover;
    if (!pipeline) return std::unexpected(pipeline.error());  // `made` releases what was made
    if (!nearest) return std::unexpected(nearest.error());
    if (!cover) return std::unexpected(cover.error());
    const std::array<Corner, 3> corners{Corner{{-1, -1, 0}, {}}, Corner{{3, -1, 0}, {}}, Corner{{-1, 3, 0}, {}}};
    rhi::CommandList list;
    list.upload(*cover, 0, std::span<const Corner>(corners));
    auto submitted = device.submit(list);
    if (!submitted) return std::unexpected(submitted.error());
    if (auto waited = device.wait(*submitted); !waited) return std::unexpected(waited.error());
    return made;
}
Open::Open(Open&& other) noexcept
    : device_(std::exchange(other.device_, nullptr)), pipeline_(std::exchange(other.pipeline_, {})), nearest_(std::exchange(other.nearest_, {})), cover_(std::exchange(other.cover_, {})) {}
Open& Open::operator=(Open&& other) noexcept {
    if (this != &other) {
        release();
        device_ = std::exchange(other.device_, nullptr), pipeline_ = std::exchange(other.pipeline_, {}), nearest_ = std::exchange(other.nearest_, {}), cover_ = std::exchange(other.cover_, {});
    }
    return *this;
}
Open::~Open() { release(); }
void Open::release() noexcept {
    if (!device_) return;
    if (pipeline_) device_->destroy(pipeline_);
    if (nearest_) device_->destroy(nearest_);
    if (cover_) device_->destroy(cover_);
    device_ = nullptr;
}

void Open::record(rhi::CommandList& list, const scene::View& view, rhi::Texture surface, rhi::Texture open, std::uint32_t width, std::uint32_t height, const Options& options,
                  std::uint32_t steps) {
    struct Uniforms {
        Row to_clip[4], from_clip[4];
        Row eye, size, how;
    } uniforms{};
    const Mat4 clip = aside_of(options.jitter, width, height) * view.projection * view.view;
    const std::optional<Mat4> back = math::inverse(clip);
    const std::optional<Mat4> camera = math::inverse(view.view);
    for (int row = 0; row < 4; ++row) uniforms.to_clip[row] = row_of(clip, row), uniforms.from_clip[row] = row_of(back ? *back : Mat4{}, row);
    uniforms.eye = of(camera ? math::point(*camera, {0, 0, 0}) : Vec3{});
    uniforms.size = {static_cast<float>(width), static_cast<float>(height), 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};
    // With no way back from clip space there is nothing to step through: every place is open.
    uniforms.how = {back ? static_cast<float>(std::min(options.occlusion_rays, 32u)) : 0.0f, options.occlusion_reach, static_cast<float>(options.occlusion_seed & 0xffffffu),
                    static_cast<float>(std::clamp(steps, 1u, 64u))};
    list.begin_render({open, rhi::LoadOp::clear, {1, 0, 0, 1}});
    list.set_viewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    list.set_pipeline(pipeline_);
    list.push_uniforms(rhi::Stage::fragment, 0, uniforms);
    list.bind_texture(rhi::Stage::fragment, 0, surface, nearest_);
    list.bind_vertex_buffer(0, cover_);
    list.draw(3);
    list.end_render();
}

std::uint32_t who(std::span<const std::byte> pixels, std::uint32_t width, std::uint32_t x, std::uint32_t y) noexcept {
    const std::size_t at = (static_cast<std::size_t>(y) * width + x) * 4;
    if (at + 3 >= pixels.size()) return none;
    const std::uint32_t number = std::to_integer<std::uint32_t>(pixels[at]) | std::to_integer<std::uint32_t>(pixels[at + 1]) << 8 | std::to_integer<std::uint32_t>(pixels[at + 2]) << 16 |
                                 std::to_integer<std::uint32_t>(pixels[at + 3]) << 24;
    return number == 0 ? none : number - 1;
}

}  // namespace mrender::mesh::gpu
