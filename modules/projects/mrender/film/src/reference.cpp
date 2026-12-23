// The reference's passes: a film exposed and developed on the CPU, the same bytes on every machine.
module mrender.film;

import std;
import mlibs.geom;
import mlibs.math;
import :passes;

namespace mrender::film {
namespace {

namespace math = mlibs::math;

// Rows shared among the threads the mesh pass's are.
template <class Work>
void over_rows(int from, int until, const Work& work) {
    if (until > from) mesh::in_parallel(static_cast<std::size_t>(until - from), 0, [&](std::size_t row) { work(from + static_cast<int>(row)); });
}

// A byte as a display takes it, as light.
const std::array<float, 256>& light_of_bytes() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> made{};
        for (std::size_t byte = 0; byte < made.size(); ++byte) {
            const double shown = static_cast<double>(byte) / 255;
            made[byte] = static_cast<float>(shown <= 0.04045 ? shown / 12.92 : math::det::pow((shown + 0.055) / 1.055, 2.4));
        }
        return made;
    }();
    return table;
}

class Reference final : public Passes {
public:
    Done begin(int width, int height) override {
        width_ = width, height_ = height, kept_ = false, last_ = {};
        return {};
    }

    Done world(const Instant& instant) override {
        static const scene::Scene nothing;
        const World& world = instant.world;
        const scene::Scene& scene = world.scene ? *world.scene : nothing;
        scene::extract(scene, world.view, seen_);
        targets_.resize(width_, height_);
        const bool rays = instant.options.shadows || instant.options.reflection_rays > 0 || instant.options.occlusion_rays > 0;
        pass_.forget();
        pass_.draw(scene, seen_, world.view, {.meshes = world.meshes, .materials = world.materials, .trees = rays ? trees_.of(world) : std::span<const mlibs::geom::Bvh* const>{}, .textures = world.textures},
                   targets_, instant.options);
        air(instant);
        ++last_.instants, last_.world = pass_.last();
        return {};
    }

    Done points(const Instant& instant) override {
        last_.points = particle::draw(instant.points, instant.world.view, targets_);
        return {};
    }

    void halo(const Halo& halo) override {
        const int left = std::max(0, static_cast<int>(halo.at.x - halo.reach)), right = std::min(width_, static_cast<int>(halo.at.x + halo.reach) + 1);
        const int top = std::max(0, static_cast<int>(halo.at.y - halo.reach)), bottom = std::min(height_, static_cast<int>(halo.at.y + halo.reach) + 1);
        const float pale = 0.2126f * halo.colour.x + 0.7152f * halo.colour.y + 0.0722f * halo.colour.z;
        const Vec3 colour = halo.colour * 0.75f + Vec3{pale, pale, pale} * 0.25f;
        over_rows(top, bottom, [&](int y) {
            Vec3* row = light(y);
            for (int x = left; x < right; ++x) {
                const float across = static_cast<float>(x) + 0.5f - halo.at.x, down = static_cast<float>(y) + 0.5f - halo.at.y;
                const float near = 1 - std::sqrt(across * across + down * down) / halo.reach;
                if (near > 0) row[x] = row[x] + colour * (halo.share * near * near * near * near);
            }
        });
    }

    Done plane(const Plane& plane, std::span<const Lamp> lamps) override {
        if (over_.width() != width_ || over_.height() != height_) over_.resize(width_, height_);
        const auto report = renderer_.render(*plane.list, over_, plane.resources, {.scale = plane.scale, .background = mlibs::geom::Color{0, 0, 0, 0}});
        if (report.invalid_paints || report.effects_skipped) return std::unexpected(std::string("the renderer skipped part of a plane"));
        const std::array<float, 256>& linear = light_of_bytes();
        over_rows(0, height_, [&](int y) {
            const raster::Rgba8* row = over_.row(y);
            Vec3* under = light(y);
            for (int x = 0; x < width_; ++x) {
                const raster::Rgba8 over = row[x];
                if (over.a == 0 && over.r == 0 && over.g == 0 && over.b == 0) continue;
                const float alpha = static_cast<float>(over.a) / 255;
                // Light added (an emitter's) may be more than its cover: the colour is as bright as it is, over what cover it has.
                const auto of = [&](std::uint8_t part) {
                    const int straight = over.a == 0 ? part : std::min(255, (part * 255 + over.a / 2) / over.a);
                    return linear[static_cast<std::size_t>(straight)] * (over.a == 0 ? 1.0f : std::max(alpha, static_cast<float>(part) / 255));
                };
                Vec3 drawn = Vec3{of(over.r), of(over.g), of(over.b)} * (1 + plane.gives);
                for (const Lamp& lamp : lamps) {
                    const float across = static_cast<float>(x) + 0.5f - lamp.at.x, down = static_cast<float>(y) + 0.5f - lamp.at.y;
                    const float left = 1 - (across * across + down * down) / (lamp.reach * lamp.reach);
                    if (left <= 0) continue;
                    const Vec3  falls = lamp.colour * (left * left);
                    const float whole = 1 + 0.8f * std::max({falls.x, falls.y, falls.z});
                    drawn = {drawn.x * (1 + falls.x) / whole, drawn.y * (1 + falls.y) / whole, drawn.z * (1 + falls.z) / whole};
                }
                under[x] = under[x] * (1 - alpha) + drawn;
            }
        });
        return {};
    }

    Done keep(float weight) override {
        sum_.resize(targets_.light.size());
        const auto wide = static_cast<std::size_t>(width_);
        over_rows(0, height_, [&](int y) {
            const Vec3* from = light(y);
            Vec3* into = sum_.data() + static_cast<std::size_t>(y) * wide;
            for (std::size_t x = 0; x < wide; ++x) into[x] = kept_ ? into[x] + from[x] * weight : from[x] * weight;
        });
        kept_ = true;
        return {};
    }

    Done develop(const Develop& how) override {
        std::vector<Vec3>& light = kept_ ? sum_ : targets_.light;
        if (how.vignette > 0)
            over_rows(0, height_, [&](int y) {
                for (int x = 0; x < width_; ++x) {
                    const float across = 2 * (static_cast<float>(x) + 0.5f) / static_cast<float>(width_) - 1, down = 2 * (static_cast<float>(y) + 0.5f) / static_cast<float>(height_) - 1;
                    const float far = (across * across + down * down) / 2;
                    Vec3& pixel = light[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x)];
                    pixel = pixel * (1 - how.vignette * far * far * (3 - 2 * far));
                }
            });
        if (how.wide && how.bloom.radius > 0) {
            const std::vector<Vec3> sharp = light;
            for (const auto& [wide, share] : {std::pair{0.35f, 0.5f}, std::pair{1.0f, 0.32f}, std::pair{2.8f, 0.18f}}) {
                glow_.gather(sharp, width_, height_, {.threshold = how.bloom.threshold, .radius = how.bloom.radius * wide, .strength = 1});
                const auto spread = glow_.spread();
                const float strength = how.bloom.strength * share;
                if (spread.size() == light.size())
                    for (std::size_t pixel = 0; pixel < light.size(); ++pixel) light[pixel] = light[pixel] + spread[pixel] * strength;
            }
        }
        mesh::graded(light, how.grade);
        mesh::grained(light, width_, height_, how.grain, how.frame);
        last_.bright = glow_.show(light, width_, height_, how.wide ? mesh::Bloom{} : how.bloom, shown_, how.tone).bright;
        return {};
    }

    Done copy(raster::Surface& picture) override {
        if (shown_.empty()) return std::unexpected(std::string("nothing is developed"));
        picture.resize(width_, height_);
        for (int y = 0; y < height_; ++y) std::memcpy(picture.row(y), shown_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) * 4, static_cast<std::size_t>(width_) * 4);
        return {};
    }

    [[nodiscard]] const mesh::Targets* targets() const noexcept override { return &targets_; }

private:
    [[nodiscard]] Vec3* light(int y) noexcept { return targets_.light.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_); }

    // What is drawn goes into the air as the points do; behind it all, the background, by how much of it a pixel shows.
    void air(const Instant& instant) {
        const Air& air = instant.air;
        if (!air.edges && !(air.fade > 0)) return;
        const Vec3 flat = instant.options.background;
        const auto wide = static_cast<std::size_t>(width_);
        over_rows(0, height_, [&](int row) {
            for (std::size_t pixel = static_cast<std::size_t>(row) * wide; pixel < (static_cast<std::size_t>(row) + 1) * wide; ++pixel) {
                const std::size_t x = pixel % wide, y = pixel / wide;
                Vec3 behind = flat;
                if (air.edges) {
                    const float across = 2 * (static_cast<float>(x) + 0.5f) / static_cast<float>(width_) - 1, down = 2 * (static_cast<float>(y) + 0.5f) / static_cast<float>(height_) - 1;
                    const float far = std::min(1.0f, (across * across + down * down) / 1.5f);
                    behind = flat + (*air.edges - flat) * (far * (2 - far));
                }
                const float covered = 1 - targets_.clear[pixel];
                if (covered <= 0) {
                    targets_.light[pixel] = behind;
                    continue;
                }
                float left = 1;
                if (air.fade > 0) {
                    float depth = targets_.depth[pixel];
                    if (depth >= 1)
                        for (std::size_t below = std::max<std::size_t>(y, 1) - 1; below < std::min(y + 2, static_cast<std::size_t>(height_)); ++below)
                            for (std::size_t beside = std::max<std::size_t>(x, 1) - 1; beside < std::min(x + 2, wide); ++beside) depth = std::min(depth, targets_.depth[below * wide + beside]);
                    const float off = air.nearest * air.farthest / (air.farthest - depth * (air.farthest - air.nearest));
                    if (off > air.clear) left = static_cast<float>(math::det::exp(-(off - air.clear) / air.fade));
                }
                targets_.light[pixel] = (targets_.light[pixel] - flat * targets_.clear[pixel]) * left + behind * (1 - covered * left);
            }
        });
    }

    int                       width_ = 0, height_ = 0;
    bool                      kept_ = false;  // `sum_` holds the instants before
    scene::Extracted          seen_;
    mesh::Pass                pass_;
    mesh::Targets             targets_;  // the instant's light, and what drew it
    Trees                     trees_;
    CpuRenderer               renderer_;
    raster::Surface           over_;     // a plane, before it is laid
    std::vector<Vec3>         sum_;
    mesh::Glow                glow_;
    std::vector<std::uint8_t> shown_;
};

}  // namespace

std::unique_ptr<Passes> reference() { return std::make_unique<Reference>(); }

}  // namespace mrender::film
