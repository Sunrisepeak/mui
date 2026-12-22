// hanim.studio:cloud — points of light in a document's world: on a solid, on a function's surface, along words, on a
// character as it moves; flowing from one form to the next. Where every point is at a moment is found from that moment
// alone, so a scrub, a rewind and a frame drawn first cost the same and give the same bits.
module hanim.studio:cloud;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.document;
import mrender.particle;

namespace hanim::studio {

using namespace hanim::document;

// A character's corners where its pose has them at the moment drawn, in the world, and its triangles.
struct Body {
    std::vector<mlibs::math::Vec3> corners;
    std::vector<std::uint32_t>     indices;
};

class Cloud {
public:
    // A step that sends the points to a form.
    struct Flow {
        double   start = 0, duration = 1;
        Ease     ease;
        FormSpec form;
        double   swirl = 0, sweep = 0.4;
    };
    // Error: a surface or words that do not read; of a flow too, each sent in the order they begin.
    [[nodiscard]] static std::expected<Cloud, std::string> make(const CloudSpec& spec);
    [[nodiscard]] std::expected<void, std::string> send(Flow flow);

    // The points at `time`, the cloud's node standing at `world`, each character's body by its node's name.
    [[nodiscard]] std::span<const mrender::particle::Particle> points(double time, const mlibs::math::Mat4& world, mlibs::math::Vec3 tint,
                                                                      const std::function<const Body*(std::string_view node)>& body);
    // The characters its forms are of.
    [[nodiscard]] const std::set<std::string>& bodies() const noexcept { return bodies_; }

private:
    struct Form {
        FormSpec                                               spec;
        std::function<double(double, double)>                  height;  // a surface's
        std::vector<mlibs::math::Vec3>                         still;   // a form that does not move: each point's place
    };
    static std::expected<Form, std::string> form_of(const FormSpec& spec, std::uint32_t count, std::uint64_t seed);
    void place(const Form& form, double time, const mlibs::math::Mat4& world, const std::function<const Body*(std::string_view)>& body, std::vector<mlibs::math::Vec3>& out) const;

    CloudSpec                                 spec_;
    Form                                      first_;
    std::vector<std::pair<Flow, Form>>        flows_;
    std::set<std::string>                     bodies_;
    std::vector<mlibs::math::Vec3>            now_, next_;
    std::vector<mrender::particle::Particle>  out_;
};

}  // namespace hanim::studio
