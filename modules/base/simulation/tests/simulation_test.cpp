import std;
import mlibs.simulation;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace sim=mlibs::simulation;
namespace {
struct Owned {
    struct State { std::vector<std::int64_t> values; };
    struct Input { std::int64_t add=0; };
    static void step(State& s,const Input& in) {for(auto& x:s.values)x=x*3+in.add;}
};
struct Counter {
    using State = std::int64_t;
    struct Input {std::int64_t add=0;};
    static void step(State& state,const Input& input) {state+=input.add;}
};
}
UTest cases{"simulation", [] {
    "owned snapshots do not alias mutable field buffers and replay a branch exactly"_test = [] {
        Owned::State initial{{1,2,3,4}};
        sim::Timeline<Owned> t(initial,30,3);std::vector<Owned::State> expected{initial};
        for(int i=0;i<15;++i){t.step({i});expected.push_back(t.state());}
        initial.values[0]=999;
        for(const auto f:{0,7,14,15,3}) {expect(t.seek(f));expect(t.state().values==expected[static_cast<std::size_t>(f)].values);}
        expect(t.seek(7));t.step({99});expect(t.latest()==8 && !t.seek(9));
        expect(t.seek(7));t.step({7});expect(t.state().values==expected[8].values);
    };
    "a clock handles signed origins, non-finite inputs and huge stalls without invalid integer conversion"_test = [] {
        sim::Clock c(120,8);expect(c.advance(-5)==0);expect(c.advance(-4.5)==8);
        expect(c.advance(std::numeric_limits<double>::infinity())==0);
        expect(c.advance(-4.5)==0);
        expect(c.advance(std::numeric_limits<double>::max())==8 && c.alpha()==0);
        c.reset(0);c.scale=-1;expect(c.advance(1)==0);c.scale=1;expect(c.advance(1)==0);
        c.scale=std::numeric_limits<double>::quiet_NaN();expect(c.advance(2)==0);
        c.scale=1;expect(c.advance(2)==0);
        sim::Clock bad(std::numeric_limits<double>::infinity());expect(bad.step()==1);
    };
    "branching after ring eviction never makes overwritten past frames reachable again"_test = [] {
        for(bool explicit_branch:{false,true}) {
            sim::Timeline<Counter> history(0,12,3);
            for(int i=0;i<50;++i)history.step({i});
            const auto oldest=history.earliest(),cut=oldest+2;
            expect(oldest>0 && history.seek(cut));
            if(explicit_branch) {
                history.branch();expect(eq(history.earliest(),oldest));
                const auto kept=history.state();expect(!history.seek(oldest-1));expect(eq(history.state(),kept));
            }
            history.step({1000});const auto changed=cut*(cut-1)/2+1000;
            expect(eq(history.earliest(),oldest));expect(eq(history.state(),changed));
            expect(!history.seek(oldest-1));expect(history.seek(oldest));expect(eq(history.state(),oldest*(oldest-1)/2));
            expect(history.seek(cut+1));expect(eq(history.state(),changed));expect(eq(history.input(cut).add,std::int64_t{1000}));
        }
    };
    "tiers: what a simulation promises; only a deterministic CPU reference is authoritative"_test = []{
        using namespace mlibs::simulation;
        expect(authoritative(Tier{})) << "the default: plausible, cross-platform, the CPU reference";
        expect(authoritative(Tier{.determinism=Determinism::fixed_point}));
        expect(!authoritative(Tier{.backend=Backend::gpu})) << "a GPU tier is an acceleration, never what a rollback relies on";
        expect(!authoritative(Tier{.determinism=Determinism::same_binary}));
        expect(name(Fidelity::cosmetic)=="cosmetic" && name(Determinism::cross_platform)=="cross_platform" && name(Backend::simd)=="simd");
    };

    "a world that is not a value is made one: a copy is its branch, and the copies go their own ways"_test = [] {
        struct Native {  // a native engine's world: moved, not copied; it branches
            std::vector<int> bodies;
            Native() = default;
            Native(Native&&) = default;
            Native(const Native&) = delete;
            [[nodiscard]] std::expected<Native, std::string> branch() const {
                Native made;
                made.bodies = bodies;
                return made;
            }
        };
        Native first;
        first.bodies = {1, 2, 3};
        mlibs::simulation::Branching<Native> world(std::move(first));
        mlibs::simulation::Branching<Native> copy = world;
        copy->bodies.push_back(4);
        expect(world->bodies.size() == 3u && copy->bodies.size() == 4u) << "no aliasing between copies";
        copy = world;
        expect(copy->bodies.size() == 3u && static_cast<bool>(copy));
        const mlibs::simulation::Branching<Native> empty, also = empty;
        expect(!static_cast<bool>(also));
    };
    "a saved world: any number of inputs a frame, a bounded history, seeks exact and a branch forgetting what came after"_test = [] {
        struct Ledger {  // a world kept as bytes: its frame and what it holds
            struct World { std::int64_t frame = 0; std::vector<std::int64_t> held; };
            using Input = std::int64_t;
            using Image = std::vector<std::int64_t>;
            std::int64_t frame(const World& world) const { return world.frame; }
            Image save(const World& world) const { Image image{world.frame}; image.append_range(world.held); return image; }
            bool restore(World& world, const Image& image) const { world = {image.front(), {image.begin() + 1, image.end()}}; return true; }
            std::expected<void, std::string> advance(World& world, std::span<const Input> inputs) {
                for (const Input input : inputs) { if (input < 0) return std::unexpected("refused"); world.held.push_back(input); }
                world.held.push_back(world.frame++);
                return {};
            }
        };
        sim::Rewind<Ledger> history({}, {}, 8, 4);
        std::vector<std::vector<std::int64_t>> seen{history.world().held};
        for (std::int64_t frame = 0; frame < 14; ++frame) {
            if (frame % 3 == 0) history.queue(100 + frame), history.queue(200 + frame);
            if (frame == 5) history.world().held.push_back(7), history.given(7);  // applied at once, given again in a replay
            expect(history.step().has_value());
            seen.push_back(history.world().held);
        }
        expect(eq(history.earliest(), std::int64_t{4}) && eq(history.frame(), std::int64_t{14})) << "the image a frame within the history is reached from stays";
        expect(!history.seek(3) && !history.seek(15));
        for (const std::int64_t frame : {13, 6, 5, 4}) {
            expect(history.seek(frame)) << frame;
            expect(history.world().held == seen[static_cast<std::size_t>(frame)]) << frame;
        }
        expect(eq(history.latest(), std::int64_t{4}) && !history.seek(5)) << "what came after is another branch's";
        // A step that is refused is as if it never was: what it had taken before the refused one is not in the world, and
        // nothing of it is recorded, so the frames after it are reached again.
        history.queue(5), history.queue(-1);
        expect(!history.step().has_value());
        expect(eq(history.frame(), std::int64_t{4}) && history.queued().empty());
        expect(history.world().held == seen[4]) << "the world as it was before the step";
        std::vector<std::vector<std::int64_t>> after{history.world().held};
        for (std::int64_t frame = 4; frame < 9; ++frame) {
            history.queue(300 + frame);
            expect(history.step().has_value());
            after.push_back(history.world().held);
        }
        for (const std::int64_t frame : {8, 5, 4}) {
            expect(history.seek(frame)) << frame;
            expect(history.world().held == after[static_cast<std::size_t>(frame - 4)]) << frame;
        }
    };
}};
