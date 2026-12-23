// mrender.film — a picture made of light: what is there at each instant exposed onto one film, then developed (D-427).
//
//     film::Film film;                                      // the reference, on the CPU
//     film.begin(1920, 804);
//     for (const auto& [at, weight] : shutter) film.expose(stage.at(at), weight);
//     film.develop({.bloom = {.radius = 12}, .tone = {.neutral = true}});
//     film.copy(surface);                                   // rgba8, as a display shows it
//
// One chain, written once: the world with its backdrop and the air between (`mrender.mesh`), the points in it
// (`mrender.particle`), light in the air about a lamp, the planes laid over all in light and not in the display's
// numbers, the instants added by their weights, and the developing (`mrender.mesh`'s `Glow`). What does each step is a set
// of passes: the reference's or a device's. Who uses it says what is there and how it is looked at, and orders nothing.
export module mrender.film;

import std;
export import :picture;

namespace mrender::film {
class Passes;
}

export namespace mrender::film {

class Film {
public:
    // On the CPU: the reference, the same bytes on every machine.
    Film();
    // The same on a device, which outlives it: the reference's picture within the bounds the passes' suites hold them to.
    [[nodiscard]] static std::expected<Film, std::string> on(mlibs::rhi::Device& device, const Settings& settings = {});
    Film(Film&& other) noexcept;
    Film& operator=(Film&& other) noexcept;
    ~Film();

    // The formats its shaders are compiled to by this build: what a device for it is opened with.
    [[nodiscard]] static mlibs::rhi::ShaderFormats shader_formats() noexcept;

    // A picture of `width` × `height` begun, nothing exposed on it.
    [[nodiscard]] Done begin(int width, int height);
    // An instant's light added, `weight` of it (the instants' weights are 1 together). After `develop` it is the next
    // picture's, of the same size: nothing of the one developed is in it.
    [[nodiscard]] Done expose(const Instant& instant, float weight = 1);
    // What was exposed, as a display shows it. On a device: onto `onto` where one is given — an rgba8 colour target of the
    // picture's size —, else onto a texture of the film's own.
    [[nodiscard]] Done develop(const Develop& how = {}, mlibs::rhi::Texture onto = {});

    // The picture developed: copied out (rgba8), or where it is on the device it was made on (none: the reference's) until
    // the next `begin`.
    [[nodiscard]] Done                copy(raster::Surface& picture);
    [[nodiscard]] mlibs::rhi::Texture texture() const noexcept;
    // The last instant's world as the reference's pass left it: how deep a pixel is, who drew it (none: on a device).
    [[nodiscard]] const mesh::Targets* targets() const noexcept;
    [[nodiscard]] const Told& last() const noexcept;

private:
    explicit Film(std::unique_ptr<Passes> passes) noexcept;
    std::unique_ptr<Passes> passes_;
    std::uint32_t           exposed_ = 0;
    float                   weight_ = 1;  // the last instant's: it is kept once another follows
    bool                    begun_ = false;  // a picture to expose on
};

}  // namespace mrender::film
