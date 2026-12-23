// mrender.particle: particles over a frame the mesh pass drew — where they land, their order, how they fade at
// a wall and hide behind it, which one is under a point, a picture's shape.

import std;
import mrender.particle;
import mlibs.geom;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace particle = mrender::particle;
namespace mesh = mrender::mesh;
namespace scene = mrender::scene;
namespace math = mlibs::math;
namespace geom = mlibs::geom;

namespace {

constexpr int width = 160, height = 120;

// A wall 6 ahead of the eye (a sheet stood up, facing it), dark, and the eye at the origin looking down −z.
struct Room {
    std::vector<geom::ClusteredMesh> made;
    std::vector<const geom::ClusteredMesh*> meshes;
    std::vector<mesh::Material> materials{{{0.05f, 0.05f, 0.05f}, {}}};
    scene::Scene world;
    scene::View view{.view = math::look_at({0, 0, 0}, {0, 0, -1}, {0, 1, 0}), .projection = math::perspective(1.0f, static_cast<float>(width) / height, 0.1f, 100.0f)};
    explicit Room(bool wall = true) {
        made.push_back(*geom::clustered(geom::sheet(40, 40, 1, 1)));
        meshes.push_back(&made[0]);
        if (wall) expect(world.add({.id = 1, .mesh = 0, .material = 0, .world = math::translation({0, 0, -6}) * math::rotation(math::Quat::about({1, 0, 0}, 1.5707964f)), .bounds = geom::bounds(made[0].mesh)}).has_value());
    }
    mesh::Targets frame() const {
        mesh::Targets out;
        out.resize(width, height);
        scene::Extracted seen;
        scene::extract(world, view, seen);
        mesh::Pass pass;
        pass.draw(world, seen, view, {meshes, materials}, out, {.background = {0, 0, 0}, .ambient = {0, 0, 0}, .shadows = false});
        return out;
    }
};
float brightness(const mesh::Targets& frame, int x, int y) {
    const math::Vec3 light = frame.light[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)];
    return light.x + light.y + light.z;
}

}  // namespace

UTest cases{"mrender.particle", [] {
    "a spark lands where the view puts it: its middle whole, its edge soft, nothing past its size — and the same bits again"_test = [] {
        const Room room(false);
        const std::array<particle::Particle, 1> spark{{{.at = {0, 0, -3}, .size = 0.5f, .colour = {2, 1, 0.5f, 1}, .id = 7}}};
        const std::array<particle::Batch, 1> batches{{{.particles = spark, .blend = particle::Blend::add, .id = 40}}};
        mesh::Targets frame = room.frame();
        const particle::Drawn drawn = particle::draw(batches, room.view, frame);
        // Its middle is the frame's; 0.5 across at 3 with a vertical view of 1 radian is 0.5 / (2·3·tan 0.5) of the height.
        const float across = 0.5f / (2 * 3 * std::tan(0.5f)) * height;
        const math::Vec3 middle = frame.light[static_cast<std::size_t>(height / 2) * width + width / 2];
        std::println("a spark {:.1f} pixels across: {} pixels reached; its middle ({:.3f}, {:.3f}, {:.3f})", across, drawn.pixels, middle.x, middle.y, middle.z);
        expect(eq(drawn.particles, 1u) && eq(drawn.outside, 0u));
        expect(lt(std::abs(middle.x - 2), 1e-5f) && lt(std::abs(middle.y - 1), 1e-5f) && lt(std::abs(middle.z - 0.5f), 1e-5f)) << "whole at its middle";
        // Every reached pixel within the round spot's radius; nothing past it.
        std::size_t lit = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const float apart = std::hypot(static_cast<float>(x) + 0.5f - width / 2.0f, static_cast<float>(y) + 0.5f - height / 2.0f);
                if (brightness(frame, x, y) > 0) {
                    ++lit;
                    expect(le(apart, across * 0.5f + 0.01f)) << x << "," << y;
                }
            }
        // A disc whole to half its radius and soft beyond: about π r² pixels, a little less.
        const float disc = 3.14159265f * across * across / 4;
        expect(gt(static_cast<float>(lit), 0.85f * disc) && le(static_cast<float>(lit), disc * 1.02f)) << lit << " of about " << disc;
        mesh::Targets again = room.frame();
        particle::draw(batches, room.view, again);
        expect(frame.light == again.light) << "the same bits";
    };

    "laid over by how much they hide, the farthest first, whatever order they are given in; added, the order is the sum's"_test = [] {
        const Room room(false);
        const particle::Particle near_red{.at = {0, 0, -3}, .size = 1, .colour = {1, 0, 0, 0.6f}}, far_blue{.at = {0.1f, 0, -4}, .size = 1.4f, .colour = {0, 0, 1, 0.8f}};
        const std::array<particle::Particle, 2> one_way{near_red, far_blue}, other_way{far_blue, near_red};
        mesh::Targets first = room.frame(), second = room.frame();
        particle::draw(std::array<particle::Batch, 1>{{{.particles = one_way, .blend = particle::Blend::over}}}, room.view, first);
        particle::draw(std::array<particle::Batch, 1>{{{.particles = other_way, .blend = particle::Blend::over}}}, room.view, second);
        expect(first.light == second.light && first.clear == second.clear) << "the farthest first, either way";
        const math::Vec3 middle = first.light[static_cast<std::size_t>(height / 2) * width + width / 2];
        // Blue (0.8) under red (0.6): red 0.6, blue 0.8 × 0.4.
        expect(lt(std::abs(middle.x - 0.6f), 1e-5f) && lt(std::abs(middle.z - 0.32f), 1e-5f)) << middle.x << " " << middle.z;
        expect(lt(std::abs(first.clear[static_cast<std::size_t>(height / 2) * width + width / 2] - 0.08f), 1e-5f)) << "what shows through both: 0.2 × 0.4";
        // Two batches interleave by distance too: the near red in one, the far blue in the other.
        mesh::Targets split = room.frame();
        const std::array<particle::Particle, 1> reds{near_red}, blues{far_blue};
        particle::draw(std::array<particle::Batch, 2>{{{.particles = reds, .blend = particle::Blend::over}, {.particles = blues, .blend = particle::Blend::over}}}, room.view, split);
        expect(split.light == first.light) << "across batches as within one";
    };

    "at a wall a puff fades as it nears it, and behind it is not seen; soft 0 cuts where it goes in"_test = [] {
        const Room room;
        const std::size_t middle = static_cast<std::size_t>(height / 2) * width + width / 2;
        const mesh::Targets bare = room.frame();
        const auto added = [&](float distance, float soft) {
            mesh::Targets frame = room.frame();
            const std::array<particle::Particle, 1> puff{{{.at = {0, 0, -distance}, .size = 1, .colour = {1, 1, 1, 1}}}};
            particle::draw(std::array<particle::Batch, 1>{{{.particles = puff, .blend = particle::Blend::add, .soft = soft}}}, room.view, frame);
            return frame.light[middle].x - bare.light[middle].x;
        };
        const float far_off = added(4, 0.5f), quarter = added(5.875f, 0.5f), half = added(5.75f, 0.5f), behind = added(6.5f, 0.5f), cut = added(5.99f, 0);
        std::println("a puff before the wall at 6: 2 away {:.4f}, 0.25 away {:.4f}, 0.125 away {:.4f}; behind it {:.4f}; cut hard 0.01 away {:.4f}", far_off, half, quarter, behind, cut);
        expect(lt(std::abs(far_off - 1), 1e-5f)) << "far from the wall, whole";
        expect(lt(std::abs(half - 0.5f), 2e-3f) && lt(std::abs(quarter - 0.25f), 2e-3f)) << "by how near, over `soft`";
        expect(eq(behind, 0.0f)) << "behind the wall: nothing";
        expect(lt(std::abs(cut - 1), 1e-5f)) << "soft 0: whole up to the wall";
    };

    "which particle is under a point: the nearest whose shape is there, its batch and its own number; and none past them"_test = [] {
        const Room room(false);
        const std::array<particle::Particle, 2> near_and_far{{{.at = {0, 0, -3}, .size = 0.6f, .id = 1}, {.at = {0, 0, -5}, .size = 3, .id = 2}}};
        const std::array<particle::Batch, 1> batches{{{.particles = near_and_far, .id = 40}}};
        const auto middle = particle::pick(batches, room.view, width / 2.0f, height / 2.0f, width, height);
        expect(middle.has_value() && eq(middle->batch, scene::Id{40}) && eq(middle->particle, 1u) && lt(std::abs(middle->distance - 3), 1e-4f));
        const auto aside = particle::pick(batches, room.view, width / 2.0f + 15, height / 2.0f, width, height);
        expect(aside.has_value() && eq(aside->particle, 2u)) << "past the near one's spot, the far one";
        expect(!particle::pick(batches, room.view, 2, 2, width, height).has_value()) << "a corner of the frame: nothing";
    };

    "a grain's light is the same wherever it falls on the pixel grid, small or large: it does not twinkle as it moves"_test = [] {
        const Room room(false);
        const float a_pixel = 2 * 3 * std::tan(0.5f) / height;  // the world a pixel is, 3 ahead
        // Widths in pixels: under one, about one, and more, up to where the shape is looked at.
        for (const float across : {0.3f, 0.75f, 1.5f, 2.4f}) {
            float least = std::numeric_limits<float>::max(), most = 0, all = 0;
            for (int step = 0; step < 10; ++step) {
                const float aside = static_cast<float>(step) / 10 * a_pixel;
                const std::array<particle::Particle, 1> grain{{{.at = {aside, aside * 0.7f, -3}, .size = across * a_pixel, .colour = {1, 1, 1, 1}}}};
                mesh::Targets frame = room.frame();
                particle::draw(std::array<particle::Batch, 1>{{{.particles = grain, .blend = particle::Blend::add}}}, room.view, frame);
                float sum = 0;
                for (const math::Vec3& light : frame.light) sum += light.x;
                least = std::min(least, sum), most = std::max(most, sum), all += sum;
            }
            // The round spot's light: 0.575 of its disc.
            const float whole = 0.575f * 3.14159265f * across * across / 4, mean = all / 10;
            std::println("a grain {} pixels across: its light {:.4f} … {:.4f} over ten places in a pixel, {:.4f} all told", across, least, most, whole);
            expect(lt((most - least) / mean, 0.02f)) << across << ": " << least << " … " << most;
            expect(lt(std::abs(mean - whole) / whole, 0.03f)) << across << ": " << mean << " of " << whole;
        }
    };

    "from 3 pixels across a grain is its shape as the pixels' middles see it, nothing laid"_test = [] {
        const Room room(false);
        const float a_pixel = 2 * 3 * std::tan(0.5f) / height;
        for (const float across : {3.0f, 4.5f}) {
            const float aside = 0.3f * a_pixel;
            const std::array<particle::Particle, 1> grain{{{.at = {aside, aside, -3}, .size = across * a_pixel, .colour = {1, 1, 1, 1}}}};
            mesh::Targets frame = room.frame();
            particle::draw(std::array<particle::Batch, 1>{{{.particles = grain, .blend = particle::Blend::add}}}, room.view, frame);
            float apart = 0;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x) {
                    // The round spot at the pixel's middle: whole to half its radius, smoothly down to nothing at its edge.
                    const float radius = std::hypot(static_cast<float>(x) + 0.5f - (width / 2.0f + 0.3f), static_cast<float>(y) + 0.5f - (height / 2.0f - 0.3f)) / (across / 2);
                    const float edge = std::clamp((radius - 0.5f) * 2, 0.0f, 1.0f);
                    const float spot = radius >= 1 ? 0 : 1 - edge * edge * (3 - 2 * edge);
                    apart = std::max(apart, std::abs(frame.light[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)].x - spot));
                }
            expect(lt(apart, 1e-3f)) << across << ": " << apart;
        }
    };

    "a particle that goes is on the curve through the three moments it is known at, and one that sets out in the middle does not first go back"_test = [] {
        const auto on_a_circle = [](float angle) { return particle::Particle{.at = {std::cos(angle), std::sin(angle), -3}, .size = 0.1f + 0.02f * angle, .colour = {1 + angle, 1, 1, 1}, .id = 5}; };
        const particle::Particle first = on_a_circle(0.2f), middle = on_a_circle(0.25f), last = on_a_circle(0.3f);
        float apart = 0;
        for (int step = 0; step <= 40; ++step) {
            const float at = static_cast<float>(step) / 40;
            const particle::Particle found = particle::at_of(first, middle, last, at), meant = on_a_circle(0.2f + 0.1f * at);
            apart = std::max(apart, math::length(found.at - meant.at));
            expect(lt(std::abs(found.size - meant.size), 1e-6f) && lt(std::abs(found.colour.x - meant.colour.x), 1e-5f) && eq(found.id, 5u));
        }
        std::println("a tenth of a radian of a circle a unit wide, known at three moments: {:.6f} units off at the most", apart);
        expect(lt(apart, 3e-5f));
        expect(particle::at_of(first, middle, last, 0).at == first.at && particle::at_of(first, middle, last, 0.5f).at == middle.at && particle::at_of(first, middle, last, 1).at == last.at);
        const particle::Particle stood{.at = {0, 0, -3}}, gone{.at = {0.4f, 0, -3}};
        for (int step = 0; step <= 40; ++step) {
            const float at = static_cast<float>(step) / 40, x = particle::at_of(stood, stood, gone, at).at.x;
            expect(ge(x, -1e-6f) && lt(std::abs(x - std::max(0.0f, at * 2 - 1) * 0.4f), 1e-6f)) << at << ": " << x;
        }
        // Put elsewhere at once in either half, it is at the one and then at the other, never between; what goes as far in both
        // halves goes.
        const particle::Particle twice{.at = {0.8f, 0, -3}};
        for (int step = 0; step <= 40; ++step) {
            const float at = static_cast<float>(step) / 40;
            expect(eq(particle::at_of(stood, gone, gone, at, 0.3f).at.x, at < 0.25f ? 0.0f : 0.4f) && eq(particle::at_of(stood, stood, gone, at, 0.3f).at.x, at < 0.75f ? 0.0f : 0.4f)) << at;
            expect(lt(std::abs(particle::at_of(stood, gone, twice, at, 0.3f).at.x - 0.8f * at), 1e-6f)) << at;
        }
    };

    "in a shutter's instant a particle is laid along its way: a line as bright all along, as much light as it has standing, whoever goes — it or the eye"_test = [] {
        const Room room(false);
        const float a_pixel = 2 * 3 * std::tan(0.5f) / height;  // the world a pixel is, 3 ahead
        const float way = 16 * a_pixel;
        const particle::Particle grain{.at = {0, 0, -3}, .size = 0.75f * a_pixel, .colour = {1, 1, 1, 1}};
        const auto aside = [&](float by) { particle::Particle out = grain; out.at.x += by; return out; };
        const auto drawn = [&](const particle::Batch& batch, const std::optional<particle::Moment>& moment, const scene::View& view, particle::Drawn* told = nullptr) {
            mesh::Targets frame = room.frame();
            const particle::Drawn done = particle::draw(std::array<particle::Batch, 1>{{batch}}, view, frame, moment);
            if (told) *told = done;
            return frame.light;
        };
        const auto light = [](const std::vector<math::Vec3>& of) { return std::accumulate(of.begin(), of.end(), 0.0, [](double sum, const math::Vec3& one) { return sum + one.x; }); };
        const std::array<particle::Particle, 1> first{aside(-way)}, middle{grain}, last{aside(way)}, there{aside(way * 0.5f)};
        const particle::Batch goes{.particles = middle, .first = first, .last = last};
        // From the middle of the stretch to its end: from 0 to 16 pixels right, laid about where it is at the end.
        particle::Drawn told;
        const std::vector<math::Vec3> line = drawn(goes, particle::Moment{.at = 1, .before = 0.5f}, room.view, &told), still = drawn({.particles = middle}, {}, room.view);
        expect(eq(told.particles, 1u) && eq(told.outside, 0u)) << "one particle, however many it is laid as";
        std::println("a grain that goes 16 pixels: its light {:.4f}, standing {:.4f}", light(line), light(still));
        expect(lt(std::abs(light(line) - light(still)) / light(still), 0.02));
        std::vector<double> columns(width);
        for (std::size_t pixel = 0; pixel < line.size(); ++pixel) columns[pixel % width] += line[pixel].x;
        const int begin = width / 2 + 8, end = width / 2 + 24;
        for (int x = 0; x < width; ++x) {
            if (x < begin - 1 || x > end) expect(eq(columns[static_cast<std::size_t>(x)], 0.0)) << x << ": nothing past its way";
            if (x > begin && x < end - 1) expect(lt(std::abs(columns[static_cast<std::size_t>(x)] - light(still) / 16), light(still) / 16 * 0.05)) << x << ": as bright all along";
        }
        // It stands, and the eye goes the other way: the same line.
        scene::View before = room.view;
        before.view = math::translation({-way, 0, 0}) * room.view.view;
        const std::vector<math::Vec3> of_the_eye = drawn({.particles = last}, particle::Moment{.seen_before = before}, room.view);
        float apart = 0;
        for (std::size_t pixel = 0; pixel < line.size(); ++pixel) apart = std::max(apart, std::abs(line[pixel].x - of_the_eye[pixel].x));
        expect(lt(apart, 1e-4f)) << apart;
        // An eighth of the picture in one instant: it was put there.
        const std::array<particle::Particle, 1> away{aside(21 * a_pixel)}, back{aside(-21 * a_pixel)};
        expect(drawn({.particles = middle, .first = back, .last = away}, particle::Moment{.at = 1, .before = 0}, room.view) == drawn({.particles = away}, {}, room.view));
        // Where nothing says how it goes, and at one moment of its way, it stands.
        expect(drawn(goes, {}, room.view) == still);
        expect(drawn(goes, particle::Moment{.at = 0.75f, .before = 0.75f}, room.view) == drawn({.particles = there}, {}, room.view));
    };

    "a picture's shape and light: a ring lets the middle through, turned a quarter its stripe stands up"_test = [] {
        const Room room(false);
        // A ring: there between 0.5 and 0.9 of its half-width; and a stripe: the left half, red.
        std::vector<std::uint8_t> ring(64 * 64 * 4, 0), stripe(64 * 64 * 4, 0);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const float radius = std::hypot(x + 0.5f - 32, y + 0.5f - 32) / 32;
                const std::size_t at = static_cast<std::size_t>(y * 64 + x) * 4;
                if (radius > 0.5f && radius < 0.9f) ring[at] = ring[at + 1] = ring[at + 2] = ring[at + 3] = 255;
                if (x < 32) stripe[at] = stripe[at + 3] = 255;
            }
        const mesh::Texture ringed = *mesh::Texture::made(ring, 64, 64), striped = *mesh::Texture::made(stripe, 64, 64);
        const std::array<particle::Particle, 1> one{{{.at = {0, 0, -3}, .size = 1}}};
        mesh::Targets frame = room.frame();
        particle::draw(std::array<particle::Batch, 1>{{{.particles = one, .sprite = &ringed}}}, room.view, frame);
        const float across = 1 / (2 * 3 * std::tan(0.5f)) * height;  // pixels the particle is across
        expect(eq(brightness(frame, width / 2, height / 2), 0.0f)) << "the ring's middle is clear";
        expect(gt(brightness(frame, width / 2 + static_cast<int>(across * 0.35f), height / 2), 2.5f)) << "its band is there";
        // The stripe: to the left at no turn; a quarter turn (counter-clockwise as seen) puts it below.
        const auto stripe_at = [&](float turn, int dx, int dy) {
            mesh::Targets drawn = room.frame();
            const std::array<particle::Particle, 1> turned{{{.at = {0, 0, -3}, .size = 1, .turn = turn}}};
            particle::draw(std::array<particle::Batch, 1>{{{.particles = turned, .sprite = &striped}}}, room.view, drawn);
            return drawn.light[static_cast<std::size_t>(height / 2 + dy) * width + static_cast<std::size_t>(width / 2 + dx)].x;
        };
        const int quarter = static_cast<int>(across * 0.25f);
        expect(gt(stripe_at(0, -quarter, 0), 0.9f) && eq(stripe_at(0, quarter, 0), 0.0f)) << "left, not right";
        expect(gt(stripe_at(1.5707964f, 0, quarter), 0.9f) && eq(stripe_at(1.5707964f, 0, -quarter), 0.0f)) << "turned a quarter: below, not above";

        // Half clear: a white picture whose every texel hides half. Added, it gives half its light; laid over a
        // light of 1, it hides half of it and gives half of its own — the same as a spot's middle at half its alpha.
        std::vector<std::uint8_t> half(16 * 16 * 4, 255);
        for (std::size_t texel = 0; texel < 16 * 16; ++texel) half[texel * 4 + 3] = 128;
        const mesh::Texture misty = *mesh::Texture::made(half, 16, 16);
        const auto middle_of = [&](particle::Blend blend, const mesh::Texture* sprite, float alpha) {
            mesh::Targets drawn = room.frame();
            for (math::Vec3& light : drawn.light) light = {1, 1, 1};
            const std::array<particle::Particle, 1> lone{{{.at = {0, 0, -3}, .size = 1, .colour = {0.5f, 0.5f, 0.5f, alpha}}}};
            particle::draw(std::array<particle::Batch, 1>{{{.particles = lone, .blend = blend, .sprite = sprite}}}, room.view, drawn);
            return drawn.light[static_cast<std::size_t>(height / 2) * width + static_cast<std::size_t>(width / 2)].x;
        };
        const float share = 128.0f / 255;
        expect(lt(std::abs(middle_of(particle::Blend::add, &misty, 1) - (1 + 0.5f * share)), 1e-4f)) << "added: half its light";
        expect(lt(std::abs(middle_of(particle::Blend::over, &misty, 1) - (1 - share + 0.5f * share)), 1e-4f)) << "laid over: half hidden, half given";
        expect(lt(std::abs(middle_of(particle::Blend::over, &misty, 1) - middle_of(particle::Blend::over, nullptr, share)), 1e-4f)) << "as a spot at that alpha";
    };
}};
