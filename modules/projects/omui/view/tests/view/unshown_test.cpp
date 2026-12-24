// omui.view:unshown — the places a design changed and when each is shown (LD3, D-480, D-485), by a
// clock the test gives: beats at leisure, a place needed first, the next change folding what is
// left, no later than three seconds where changes come one after another.
import std;
import omui.view;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using omui::ChangeKind;
using omui::Need;
using omui::PlaceChange;
using omui::ShowNow;
using omui::Unshown;

namespace {

constexpr double frame = 1.0 / 60;

struct Start {
    double at;
    ShowNow show;
};

// Ticks from `from` to `to`, each start with its time.
std::vector<Start> run(Unshown& list, double from, double to) {
    std::vector<Start> out;
    for (double now = from; now <= to + 1e-9; now += frame)
        for (ShowNow& show : list.tick(now))
            out.push_back({now, std::move(show)});
    return out;
}

PlaceChange at(std::string place, std::uint64_t change = 1, std::string who = "agent:ada",
               ChangeKind kind = ChangeKind::looks, double size = 0) {
    return {.place = std::move(place),
            .who = std::move(who),
            .words = "words",
            .change = change,
            .kind = kind,
            .size = size};
}

std::size_t places(const std::vector<Start>& starts) {
    std::size_t count = 0;
    for (const Start& start : starts)
        count += start.show.places.size();
    return count;
}

}  // namespace

static UTest cases{
    "view.unshown", [] {
        "at leisure: a beat at a time within what the next change leaves, containers first, never all at once (F5)"_test =
            [] {
                Unshown list;
                list.changed(at("main/bar/level"), 0);
                list.changed(at("main/bar/stop/text"), 0);
                list.changed(at("main/bar", 1, "agent:ada", ChangeKind::moved), 0);
                list.changed(at("main/bar/stop", 1, "agent:ada", ChangeKind::added), 0);
                const auto starts = run(list, 0, 10);
                expect(fatal(starts.size() == 4)) << starts.size();
                // Four places in 80 % of the eight seconds a change is expected in: 1.6 s a beat.
                const std::array<std::string_view, 4> order{"main/bar", "main/bar/stop",
                                                            "main/bar/level", "main/bar/stop/text"};
                for (std::size_t i = 0; i < 4; ++i) {
                    expect(eq(starts[i].show.places.size(), 1uz));
                    expect(eq(std::string_view(starts[i].show.places[0]), order[i]));
                    expect(std::abs(starts[i].at - 1.6 * static_cast<double>(i)) < 2 * frame)
                        << starts[i].at;
                }
                expect(list.empty());

                Unshown many;
                for (int i = 0; i < 20; ++i)
                    many.changed(at(std::format("main/list/{}", i)), 0);
                const auto coarse = run(many, 0, 10);
                expect(eq(coarse.size(), 5uz)) << "as many beats as fit at 1.2 s each";
                for (const Start& start : coarse)
                    expect(eq(start.show.places.size(), 4uz));
            };

        "the gap expected is the median of the last five: ten seconds apart, eight are used"_test =
            [] {
                Unshown list;
                std::uint64_t change = 0;
                double now = 0;
                for (int i = 0; i < 6; ++i, now += 10) {
                    list.changed(at("main/a", ++change), now);
                    (void)run(list, now, now + 9);
                }
                ++change;  // one change of three places
                for (const std::string place : {"main/a", "main/b", "main/c"})
                    list.changed(at(place, change), now);
                const auto starts = run(list, now, now + 10);
                expect(fatal(starts.size() == 3));
                expect(std::abs(starts[2].at - now - 2 * 8.0 / 3) < 3 * frame)
                    << starts[2].at - now;
            };

        "a place needed comes with what is in it and the containers whose placing waits; what is outside stays (F8)"_test =
            [] {
                Unshown list;
                list.changed(at("main/panel", 1, "agent:ada", ChangeKind::moved), 0);
                list.changed(at("main/panel/head", 1, "agent:ada", ChangeKind::looks), 0);
                list.changed(at("main/panel/body", 1, "agent:ada", ChangeKind::added), 0);
                list.changed(at("main/panel/body/save"), 0);
                list.changed(at("main/foot"), 0);
                list.changed(at("main/side"), 0);
                (void)list.tick(0);
                const auto waiting = list.waiting();
                list.needed("main/panel/body/save", Need::pointed, 0.1);
                const auto pointed = list.tick(0.1);
                expect(fatal(pointed.size() == 1));
                std::vector<std::string> brought = pointed[0].places;
                std::ranges::sort(brought);
                expect(brought.size() >= 2) << brought.size();
                expect(std::ranges::contains(brought, std::string("main/panel/body/save")));
                expect(std::ranges::contains(brought, std::string("main/panel/body")))
                    << "its container is still to be added";
                expect(!std::ranges::contains(brought, std::string("main/foot")));
                expect(!std::ranges::contains(brought, std::string("main/panel/head")));
                expect(pointed[0].length >= 0.5 && pointed[0].length <= 1.2) << pointed[0].length;
                expect(list.waiting() < waiting);

                list.needed("main/panel/head", Need::pressed, 0.2);
                const auto pressed = list.tick(0.2);
                expect(fatal(pressed.size() == 1));
                expect(eq(pressed[0].length, 0.2));
                expect(!list.waits("main/panel/head") && list.waits("main/side"));
                list.needed("main/nothing", Need::pressed, 0.3);
                expect(list.tick(0.3).empty());
            };

        "the next change: what is left of the one before is one transition of a second at most; the same place stays one"_test =
            [] {
                Unshown list;
                for (const std::string place : {"main/a", "main/b", "main/c", "main/d"})
                    list.changed(at(place), 0);
                (void)run(list, 0, 1);
                expect(eq(list.waiting(), 3uz));
                list.changed(at("main/c", 2), 1);  // c again, and e
                list.changed(at("main/e", 2), 1);
                const auto starts = run(list, 1, 10);
                expect(fatal(!starts.empty()));
                expect(eq(starts[0].show.folded, 2uz)) << starts[0].show.folded;
                expect(starts[0].show.length <= 1.0);
                std::vector<std::string> folded = starts[0].show.places;
                std::ranges::sort(folded);
                expect(folded == std::vector<std::string>{"main/b", "main/d"});
                expect(eq(places(starts), 4uz)) << "c and e once each";
            };

        "changes one after another: shown within three seconds of being made — 1, 5, 20, 60, one participant and three"_test =
            [] {
                for (const std::size_t participants : {1uz, 3uz})
                    for (const std::size_t count : {1uz, 5uz, 20uz, 60uz})
                        for (const double apart : {0.0, 0.1, 0.7, 2.9}) {
                            Unshown list;
                            std::map<std::string, double> made, over;
                            std::size_t next = 0;
                            for (double now = 0; next < count || !list.empty(); now += frame) {
                                for (; next < count && static_cast<double>(next) * apart <= now;
                                     ++next) {
                                    const std::string place = std::format("main/{}", next);
                                    list.changed(at(place, next + 1,
                                                    std::format("agent:{}", next % participants)),
                                                 now);
                                    made[place] = now;
                                }
                                for (const ShowNow& show : list.tick(now))
                                    for (const std::string& place : show.places)
                                        over[place] = now + show.length;
                                if (now > 400)
                                    break;
                            }
                            const auto of =
                                std::format("{} of {}, {} s apart", count, participants, apart);
                            expect(eq(over.size(), count)) << of;
                            double latest = 0;
                            std::string which;
                            for (const auto& [place, when] : over)
                                if (when - made[place] > latest)
                                    latest = when - made[place], which = place;
                            if (apart * static_cast<double>(participants) < 3)
                                expect(latest <= 3 + 3 * frame) << of << which << latest;
                        }
            };

        "places that are one layout are shown together: whichever is due or needed first takes the others"_test = [] {
            Unshown list;
            list.changed(at("main/news", 1, "agent:ada", ChangeKind::added), 0);
            list.changed(at("main/stop", 1, "agent:ada", ChangeKind::moved), 0);
            list.changed(at("main/level"), 0);
            const std::array<std::string, 2> one{"main/stop", "main/news"};
            list.together(one);
            const auto starts = run(list, 0, 10);
            expect(fatal(eq(starts.size(), 2uz)));
            expect(eq(starts[0].show.places.size(), 2uz)) << "the added and the moved, in one beat";
            expect(eq(std::string_view(starts[1].show.places[0]), std::string_view("main/level")));

            Unshown pressed;
            pressed.changed(at("main/level"), 0);
            pressed.changed(at("main/news", 1, "agent:ada", ChangeKind::added), 0);
            pressed.changed(at("main/stop", 1, "agent:ada", ChangeKind::moved), 0);
            pressed.together(one);
            pressed.needed("main/news", Need::pressed, 0);
            const auto now = pressed.tick(0);
            std::size_t brought = 0;
            for (const ShowNow& show : now)
                if (std::ranges::find(show.places, "main/stop") != show.places.end()) brought = show.places.size();
            expect(brought >= 2) << "what was pressed brings what it is one layout with";
        };
        "newest: all of it, one transition over catch_up"_test = [] {
            Unshown list;
            for (const std::string place : {"main/a", "main/b", "main/c"})
                list.changed(at(place), 0);
            (void)list.tick(0);
            list.newest(0.5);
            const auto rest = list.tick(0.5);
            expect(fatal(rest.size() == 1));
            expect(eq(rest[0].places.size(), 2uz));
            expect(eq(rest[0].length, list.policy.catch_up));
            expect(list.empty() && !list.since());
        };

        "a session: thirty changes five to thirty seconds apart — each shown before the next, how much of it is still"_test =
            [] {
                Unshown list;
                std::minstd_rand random(7);
                std::vector<double> at_times;
                double now = 0;
                for (int i = 0; i < 30; ++i)
                    at_times.push_back(now), now += 5 + static_cast<double>(random() % 2500) / 100;
                std::vector<std::pair<double, double>> shown;  // from, to
                std::map<std::string, double> over;            // each place: when it was seen
                std::size_t next = 0;
                for (double t = 0; t < now; t += frame) {
                    for (; next < at_times.size() && at_times[next] <= t; ++next)
                        for (std::size_t k = 0, n = 1 + random() % 6; k < n; ++k)
                            list.changed(at(std::format("main/{}/{}", next, k), next + 1), t);
                    for (const ShowNow& show : list.tick(t)) {
                        shown.push_back({t, t + show.length});
                        for (const std::string& place : show.places)
                            over[place] = t + show.length;
                    }
                }
                expect(eq(next, 30uz));
                expect(list.empty());
                for (const auto& [place, when] : over) {
                    const auto number = static_cast<std::size_t>(std::stoi(place.substr(5)));
                    if (number + 1 < at_times.size())
                        expect(when <= at_times[number + 1] + list.policy.folded + 2 * frame)
                            << place << when - at_times[number + 1];
                }
                double still = 0, end = 0;
                std::ranges::sort(shown);
                for (const auto& [from, to] : shown) {
                    if (from - end > 2)
                        still += from - end - 2;
                    end = std::max(end, to);
                }
                // Measured, not bounded here: the rest of the thinking time is the checks' (F10).
                std::println("a session of {:.0f} s: still longer than 2 s for {:.0f} % of it", now,
                             100 * still / now);
            };
    }};
