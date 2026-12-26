// Performance tiers in the runtime (D-94): the device's tier as its host says
// it; effects below their tiers stood in for (a backdrop's then drawn solid);
// morphs bounded by the tier; the frame-budget governor lowering motion, then
// effects, when frames keep missing the budget, and raising them with room —
// off unless a host turns it on, set aside when an adaptation is applied.
import std;
import mlibs.text.harfbuzz;
import omui.view;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        if (auto r = c.add_defaults(); !r) std::println("fonts: {}", r.error());
        return c;
    }();
    return f;
}

RuntimeOptions options() {
    RuntimeOptions o;
    o.fonts = &fonts();
    o.size = {200, 100};
    return o;
}

// Whether the frame's list draws a layer with the named effect.
bool draws(Runtime& rt, std::string_view effect) {
    const auto ref = mrender::effects().find(effect);
    for (const auto& c : rt.display_list().commands())
        if (const auto* l = std::get_if<mrender::PushLayer>(&c); l && ref && l->effect.id == ref->id) return true;
    return false;
}

}  // namespace

static UTest cases{"view.adapt", [] {

    "an effect below its tiers is stood in for: neon from the Web up, none on embedded Linux; noise from T1"_test = [] {
        Runtime rt(options());
        Element glow = box({.id = "glow", .width = 60, .height = 30, .background = "#334155"});
        glow.prop("pixel_effect", Source(Value{}.set("name", "neon")));
        Element grain = box({.id = "grain", .width = 60, .height = 30, .background = "#334155"});
        grain.prop("pixel_effect", Source(Value{}.set("name", "noise")));
        rt.mount("main", column({}, {std::move(glow), std::move(grain)}));
        rt.frame({seconds(0), {}});
        expect(draws(rt, "neon") && draws(rt, "noise")) << "on T3, both";
        rt.set_device_tier(mlibs::pipeline::Tier::t1, "an embedded board");
        rt.frame({seconds(0.016), {}});
        expect(!draws(rt, "neon")) << "on T1, no neon";
        expect(draws(rt, "noise")) << "noise still";
        rt.set_device_tier(mlibs::pipeline::Tier::t0, "an MCU");
        rt.frame({seconds(0.033), {}});
        expect(!draws(rt, "noise")) << "on T0, no effect at all";
        expect(eq(rt.adaptation().reason, std::string("an MCU")));
    };

    "effects composed: a list, each over the one before; below its tiers one is left out, the others kept"_test = [] {
        Runtime rt(options());
        Element card = box({.id = "card", .width = 60, .height = 30, .background = "#334155"});
        card.prop("pixel_effect", Source(Value(Value::List{Value{}.set("name", "noise"), Value{}.set("name", "neon")})));
        rt.mount("main", column({}, {std::move(card)}));
        rt.frame({seconds(0), {}});
        expect(draws(rt, "noise") && draws(rt, "neon")) << "both";
        // Nested: neon's layer outside noise's.
        int neon_at = -1, noise_at = -1, i = 0;
        for (const auto& c : rt.display_list().commands()) {
            if (const auto* l = std::get_if<mrender::PushLayer>(&c)) {
                if (l->effect.id == mrender::effects().find("neon")->id) neon_at = i;
                if (l->effect.id == mrender::effects().find("noise")->id) noise_at = i;
            }
            ++i;
        }
        expect(neon_at >= 0 && neon_at < noise_at) << "the list's last outermost";
        rt.set_device_tier(mlibs::pipeline::Tier::t1, "an embedded board");
        rt.frame({seconds(0.016), {}});
        expect(draws(rt, "noise") && !draws(rt, "neon")) << "on T1: the grain, no light";
    };

    "the governor: off unless turned on; frames over their budget lower motion, then effects; room raises them again"_test = [] {
        Runtime rt(options());
        for (int i = 0; i < 60; ++i) rt.frame_shown({seconds(i / 60.0), 40});
        expect(rt.adaptation().motion == MotionLevel::full) << "off: nothing changes";
        rt.set_governor(true);
        for (int i = 0; i < 30; ++i) rt.frame_shown({seconds(i / 60.0), 40});
        expect(rt.adaptation().motion == MotionLevel::reduced) << "two in three over 16.7 ms: motion reduced";
        expect(rt.adaptation().reason.contains("motion reduced")) << rt.adaptation().reason;
        for (int i = 0; i < 30; ++i) rt.frame_shown({seconds(i / 60.0), 40});
        expect(rt.adaptation().motion == MotionLevel::off) << "then off";
        for (int i = 0; i < 30; ++i) rt.frame_shown({seconds(i / 60.0), 40});
        expect(rt.adaptation().effects == mlibs::pipeline::Tier::t3) << "then effects a tier lower";
        for (int i = 0; i < 300; ++i) rt.frame_shown({seconds(i / 60.0), 4});
        expect(rt.adaptation().effects == mlibs::pipeline::Tier::t4) << "room: effects back";
        for (int i = 0; i < 300; ++i) rt.frame_shown({seconds(i / 60.0), 4});
        expect(rt.adaptation().motion == MotionLevel::reduced) << "then motion, a step at a time";
        // Applied (a replay): as given, the governor set aside.
        rt.set_adaptation({.tier = mlibs::pipeline::Tier::t2, .motion = MotionLevel::full, .effects = mlibs::pipeline::Tier::t2, .reason = "recorded"});
        for (int i = 0; i < 90; ++i) rt.frame_shown({seconds(i / 60.0), 40});
        expect(rt.adaptation().motion == MotionLevel::full && rt.adaptation().reason == "recorded") << "a replay's adaptation holds";
    };

    "the frames shown, watched: a stretch where the display's rate is asked for, its first half second apart, a late frame among the slowest with what it came of"_test = [] {
        Runtime rt(options());
        double at = 0;
        const auto show = [&](double interval_ms, double cost_ms = 2) {
            at += interval_ms / 1000;
            rt.frame({.time = seconds(at), .display_hz = 120});
            rt.frame_shown({seconds(at), cost_ms});
        };
        for (int frame = 0; frame < 20; ++frame) show(50);  // nothing asks for frames: gaps are no lows
        expect(rt.frame_pacing().stretches == 0u && rt.frame_pacing().steady.intervals == 0u);
        {
            const FrameDemandLease asked = rt.demand_frames(FrameDemand::fastest("camera"));
            show(1000.0 / 120);
            show(3 * 1000.0 / 120);  // the first half second's: a pipeline made
            for (int frame = 0; frame < 1500; ++frame) show(frame == 1000 ? 4 * 1000.0 / 120 : 1000.0 / 120, frame == 1000 ? 31 : 2);
        }
        const FramePacing pacing = rt.frame_pacing();
        expect(pacing.stretches == 1u && pacing.missed_at_start == 2u && std::abs(pacing.longest_at_start_ms - 25) < 0.01) << pacing.missed_at_start;
        expect(pacing.steady.missed == 3u && pacing.steady.missed_in_a_row == 3u && pacing.steady.low1.has_value()) << pacing.steady.text();
        show(1000.0 / 120), show(400);  // let go: the gap after it is no frame's
        expect(rt.frame_pacing().steady.missed == 3u);
        // Two motions, the last frame of each asking for one more, which shows nothing: the rest between them is no
        // interval, and the second is a stretch of its own.
        for (int motion = 0; motion < 2; ++motion) {
            {
                const FrameDemandLease asked = rt.demand_frames(FrameDemand::fastest("camera"));
                for (int frame = 0; frame < 100; ++frame) show(1000.0 / 120);
            }
            at += 1.0 / 120;
            rt.frame({.time = seconds(at), .display_hz = 120});
            at += 1.4;
        }
        expect(rt.frame_pacing().steady.missed == 3u && rt.frame_pacing().missed_at_start == 2u && rt.frame_pacing().stretches == 3u) << rt.frame_pacing().steady.text() << rt.frame_pacing().stretches;
        const std::vector<SlowFrame> slow = rt.slow_frames();
        expect(fatal(slow.size() == 16u));
        expect(slow[0].missed == 3u && slow[0].cost_ms == 31 && slow[0].reason == "camera" && std::abs(slow[0].interval_ms - 4 * 1000.0 / 120) < 0.01) << slow[0].reason << " " << slow[0].interval_ms;
        expect(slow[1].missed == 2u);
    };

    "the governor's motion level is a ceiling over the person's own: reduced by either is reduced"_test = [] {
        Runtime rt(options());
        rt.set_adaptation({.motion = MotionLevel::reduced});
        auto x = signal(0.0f);
        Element track = box({.id = "track", .width = 100, .height = 20}, {box({.id = "thumb", .width = 20, .height = 20, .background = "#e11d48"})});
        track.children[0].prop("translate_x", Source(derive([x] { return Value(static_cast<double>(x())); })));
        track.prop("motion", Source(Value("morph motion.spring.gentle")));
        rt.mount("main", column({}, {std::move(track)}));
        rt.frame({seconds(0), {}});
        rt.frame({seconds(0.016), {}});
        x.set(60);
        rt.frame({seconds(0.1), {}});
        expect(!rt.motions().empty() && rt.motions()[0].end - rt.motions()[0].start < 0.13) << "reduced: a short tween, not the gentle spring";
    };
}};
