// What is seen of a participant's acts (omui.ui.base:acts_shown; D-434 … D-437), asked moment by moment: the pointer goes
// to where each act was done and is there exactly, a run of quick acts is gone through one after another without a jump
// and never more than a second behind, an act taken back is seen backwards, and what is known before it is due is seen as
// it is due. The same acts give the same moments however often they are asked for.
import std;
import omui.ui.base;
import meng.agent;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;
using meng::agent::Act;
using meng::agent::ActKind;
using meng::agent::Target;

namespace {

// A board of named places; one may be taken out, put in or moved.
struct Board {
    std::map<std::string, Rect, std::less<>> boxes{{"a", {40, 40, 90, 60}}, {"b", {840, 40, 90, 60}}, {"c", {440, 240, 90, 60}}, {"d", {40, 440, 90, 60}}, {"e", {840, 440, 90, 60}}};
    [[nodiscard]] MarkPlace place() {
        return [this](const Target& target, const meng::agent::Place*) -> std::optional<Rect> {
            const auto found = boxes.find(target.at);
            return found == boxes.end() ? std::nullopt : std::optional(found->second);
        };
    }
};

struct Desk {
    Board      board;
    Theme      theme = Theme::light();
    ActsShown  shown;
    std::uint64_t acts = 0, batches = 0;
    std::vector<Act> done;

    // An act as a session tells it: before it runs, what it does to the board, and as it has ended.
    void act(double at, ActKind kind, std::string where, const std::function<void(Board&)>& does = {}, std::string property = {}, std::string before = {}, std::string after = {}, std::uint64_t undoes = 0) {
        Act one{.number = ++acts, .actor = "agent:ada", .kind = kind, .operation = "board.do", .targets = {{"board", std::move(where)}}, .place = {}, .time = {},
                .property = std::move(property), .before = std::move(before), .after = std::move(after), .intent = {}, .code = {}, .text = {}, .at = at};
        shown.tell(one, nullptr, at, board.place());
        if (does) does(board);
        one.ended = at, one.batch = ++batches, one.undoes = undoes;
        const auto undone = std::ranges::find(done, undoes, &Act::batch);
        shown.tell(one, undoes && undone != done.end() ? &*undone : nullptr, at, board.place());
        done.push_back(one);
    }
    [[nodiscard]] const ActsSeen& at(double time, ActsLevel level = ActsLevel::full) { return shown.at(time, {.theme = &theme, .participant = "agent:ada", .role = {}, .level = level}, board.place()); }
};

bool within(Point at, const Rect& box) { return at.x >= box.x - 0.01f && at.x <= box.right() + 0.01f && at.y >= box.y - 0.01f && at.y <= box.bottom() + 0.01f; }
float apart(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }
constexpr double frame = 1.0 / 120;

const PieceSeen* piece(const ActsSeen& seen, std::string_view draw) {
    const auto found = std::ranges::find(seen.pieces, draw, [](const PieceSeen& one) { return std::string_view(one.piece->draw); });
    return found == seen.pieces.end() ? nullptr : &*found;
}

}  // namespace

static UTest cases{"ui.base.acts_shown", [] {

    "one act after another: from the first place to the second, exactly there, pressed in as it is done, then what it changed said beside it"_test = [] {
        Desk desk;
        desk.act(1, ActKind::point, "a");
        const ActsSeen first = desk.at(1.2);
        expect(fatal(first.pointer.has_value()));
        expect(within(*first.pointer, desk.board.boxes["a"])) << "seen for the first time it is there";
        (void)desk.at(1.99);
        desk.act(2, ActKind::set, "e", {}, "fill", R"("#cbd5e1")", R"("#ef4444")");
        Point last = *desk.at(2).pointer;
        expect(within(last, desk.board.boxes["a"])) << "it sets out from where it was";
        double arrived = 0;
        float farthest = 0;
        for (int step = 1; step <= 120; ++step) {
            const double time = 2 + step * frame;
            const ActsSeen& seen = desk.at(time);
            expect(fatal(seen.pointer.has_value()));
            farthest = std::max(farthest, apart(last, *seen.pointer));
            last = *seen.pointer;
            if (seen.under_way) {
                expect(!seen.trail.empty() || step < 2) << "a line behind it as it goes";
                expect(piece(seen, "words") == nullptr) << "nothing said before it is there";
            } else if (arrived == 0) {
                arrived = time;
                expect(within(last, desk.board.boxes["e"]));
            }
        }
        expect(arrived > 2.1 && arrived < 2.65) << std::format("there after {:.2f} s", arrived - 2);
        expect(farthest < 90) << std::format("never {} px in a frame", farthest);
        // Pressed in soon after it is there; the words are the two values as they are.
        expect(desk.at(arrived + 0.1).hand.scale.x < 0.95);
        const PieceSeen* words = piece(desk.at(arrived + 0.4), "words");
        expect(fatal(words != nullptr));
        expect(eq(std::string(words->words), std::string("fill #cbd5e1 → #ef4444"))) << words->words;
        const ActsSeen& rest = desk.at(arrived + 3);
        expect(rest.pieces.empty() && rest.trail.empty() && !rest.moving && rest.pointer.has_value() && rest.hand == hanim::PresencePose{}) << "then nothing goes on; the pointer stays";
    };

    "a value kept by a page beside the element it is changed with: the element is marked, not all of the page; alone, the page"_test = [] {
        Desk desk;
        desk.board.boxes = {{"page", {0, 0, 900, 400}}, {"page/signals", {0, 0, 900, 400}}, {"page/bar/end", {700, 40, 120, 30}}};
        const auto insert = [&](double at, std::vector<Target> targets) {
            Act one{.number = ++desk.acts, .actor = "agent:ada", .kind = ActKind::insert, .operation = "view.edit", .targets = std::move(targets), .place = {}, .time = {},
                    .property = {}, .before = {}, .after = {}, .intent = {}, .code = {}, .text = {}, .at = at};
            desk.shown.tell(one, nullptr, at, desk.board.place());
            one.ended = at, one.batch = ++desk.batches;
            desk.shown.tell(one, nullptr, at, desk.board.place());
        };
        // The boxes marked, and where the pointer is, once it is there.
        const auto marked = [&](double from) {
            std::set<float> widths;
            Point pointer{};
            for (double time = from; time < from + 1.5; time += frame) {
                const ActsSeen& seen = desk.at(time);
                for (const PieceSeen& one : seen.pieces) widths.insert(one.box.width);
                if (seen.pointer) pointer = *seen.pointer;
            }
            return std::pair(widths, pointer);
        };
        insert(1, {{"view", "page/signals"}, {"view", "page/bar/end"}});
        const auto [both, there] = marked(1);
        expect(both.contains(120.0f) && !both.contains(900.0f)) << both.size();
        expect(within(there, desk.board.boxes["page/bar/end"])) << there.x << there.y;
        // Told of before it is done, with the places a first run saw: the page is another size by then.
        Act ahead{.number = ++desk.acts, .actor = "agent:ada", .kind = ActKind::insert, .operation = "view.edit",
                  .targets = {{"view", "page/signals"}, {"view", "page/bar/end"}}, .place = {}, .time = {}, .property = {}, .before = {}, .after = {}, .intent = {},
                  .code = {}, .text = {}, .at = 4.5};
        desk.shown.tell(ahead, nullptr, 3.5, desk.board.place(), std::array{Rect{0, 0, 960, 420}, Rect{700, 40, 160, 30}});
        const auto [early, reached] = marked(3.5);
        expect(!early.contains(960.0f) && !early.contains(900.0f)) << early.size();
        ahead.ended = 4.5, ahead.batch = ++desk.batches;
        desk.shown.tell(ahead, nullptr, 4.5, desk.board.place());
        insert(8, {{"view", "page/signals"}});
        expect(marked(8).first.contains(900.0f)) << "alone it is all there is to show";
    };

    "five quick acts, the last taken back: each place is gone to in turn, without a jump, and it is soon where the work is"_test = [] {
        Desk desk;
        desk.act(0, ActKind::point, "e");
        (void)desk.at(1);
        // The acts are all done within a quarter of a second, each at its own moment.
        std::vector<std::pair<double, std::function<void()>>> script{
            {3.00, [&] { desk.act(3.00, ActKind::set, "a", {}, "fill", "1", "2"); }}, {3.06, [&] { desk.act(3.06, ActKind::set, "b", {}, "fill", "1", "2"); }},
            {3.12, [&] { desk.act(3.12, ActKind::set, "c", {}, "fill", "1", "2"); }}, {3.18, [&] { desk.act(3.18, ActKind::set, "d", {}, "fill", "1", "2"); }},
            {3.24, [&] { desk.act(3.24, ActKind::undo, "d", {}, "fill", "2", "1", desk.batches); }}};
        std::size_t next = 0;
        std::vector<std::string> visited;
        std::optional<Point> last;
        float farthest = 0;
        double behind = 0;
        for (int step = 0; step <= 360; ++step) {
            const double time = 2.9 + step * frame;
            while (next < script.size() && script[next].first <= time) script[next++].second();
            const ActsSeen& seen = desk.at(time);
            if (last) farthest = std::max(farthest, apart(*last, *seen.pointer));
            last = seen.pointer;
            behind = std::max(behind, seen.behind);
            for (const auto& [name, box] : desk.board.boxes)
                if (seen.hand.scale.x < 0.95 && within(*last, box) && (visited.empty() || visited.back() != name)) visited.push_back(name);
        }
        expect(eq(visited, (std::vector<std::string>{"a", "b", "c", "d"}))) << "each in turn";
        expect(farthest < 190) << std::format("{} px in a frame of 120", farthest);
        expect(behind < 1.4) << std::format("{:.2f} s behind", behind);
        expect(desk.shown.idle(5.2)) << "all of it seen two seconds after the last";
    };

    "a hundred acts a second: several seen together, each at its own place; little more than a second behind, and soon done"_test = [] {
        Desk desk;
        const std::array<std::string, 5> names{"a", "b", "c", "d", "e"};
        desk.act(0, ActKind::point, "c");
        (void)desk.at(0.5);
        int made = 0;
        double behind = 0, still = 0;
        std::size_t most = 0;
        std::set<std::string> answered;
        std::string said;
        for (int step = 0; step <= 720; ++step) {
            const double time = 1 + step * frame;
            for (; made < 300 && 1 + made * 0.01 <= time; ++made) desk.act(1 + made * 0.01, ActKind::set, names[made % 5], {}, std::format("p{}", made % 3), "1", "2");
            const ActsSeen& seen = desk.at(time);
            behind = std::max(behind, seen.behind), most = std::max(most, seen.pieces.size());
            if (seen.moving) still = time;
            for (const PieceSeen& one : seen.pieces) {
                if (one.piece->draw == "words" && time > 2.5 && said.empty()) said = std::string(one.words);
                for (const auto& [name, box] : desk.board.boxes)
                    if (one.piece->draw == "frame" && one.box == box) answered.insert(name);
            }
        }
        expect(behind < 1.4) << std::format("{:.2f} s behind", behind);
        expect(still < 4 + 1.8) << std::format("the last seen {:.2f} s after it was done", still - 4);
        expect(eq(answered.size(), std::size_t{5})) << "every place has answered";
        expect(said.contains("  +")) << "how many more were seen with it: " << said;
        expect(most < 120) << std::format("{} pieces at once", most);
    };

    "put in: drawn out from a corner of it to the other; taken back, the same backwards; taken out: where it was, gone"_test = [] {
        Desk desk;
        desk.act(0, ActKind::point, "a");
        (void)desk.at(0.9);
        desk.act(1, ActKind::insert, "new", [](Board& board) { board.boxes["new"] = {500, 100, 200, 120}; });
        const Rect whole{500, 100, 200, 120};
        float widest = 0;
        bool grown = true;
        for (int step = 0; step <= 200; ++step) {
            const ActsSeen& seen = desk.at(1 + step * frame);
            const PieceSeen* drawn = piece(seen, "frame");
            if (!drawn) continue;
            grown = grown && drawn->box.width >= widest - 0.01f && drawn->box.x == whole.x && drawn->box.y == whole.y;
            widest = std::max(widest, drawn->box.width);
            if (seen.under_way) expect(std::abs(drawn->box.right() - std::clamp(seen.pointer->x, whole.x, whole.right())) < 0.01f) << "it is drawn as far as the hand is";
        }
        expect(grown && widest == whole.width) << std::format("grown to {}", widest);

        desk.act(4, ActKind::undo, "new", [](Board& board) { board.boxes.erase("new"); }, {}, {}, {}, desk.batches);
        float narrowest = 1e9f;
        bool shrunk = true;
        for (int step = 0; step <= 200; ++step) {
            const PieceSeen* drawn = piece(desk.at(4 + step * frame), "frame");
            if (!drawn) continue;
            shrunk = shrunk && drawn->box.width <= narrowest + 0.01f;
            narrowest = std::min(narrowest, drawn->box.width);
        }
        expect(shrunk && narrowest < 1) << std::format("shrunk to {}", narrowest);

        desk.act(8, ActKind::remove, "b", [](Board& board) { board.boxes.erase("b"); });
        bool seen_there = false;
        for (int step = 0; step <= 200; ++step)
            if (const PieceSeen* drawn = piece(desk.at(8 + step * frame), "frame")) seen_there = drawn->box == Rect{840, 40, 90, 60};
        expect(seen_there) << "what is gone is seen going where it was";
        expect(within(*desk.at(9.9).pointer, {840, 40, 90, 60}));
    };

    "moved: its old place is gone to, and it is carried from there to the new"_test = [] {
        Desk desk;
        desk.act(0, ActKind::point, "c");
        (void)desk.at(0.9);
        desk.act(1, ActKind::move, "a", [](Board& board) { board.boxes["a"] = {600, 400, 90, 60}; });
        bool old_place = false, new_place = false;
        std::optional<Rect> last;
        for (int step = 0; step <= 200; ++step) {
            const ActsSeen& seen = desk.at(1 + step * frame);
            if (const PieceSeen* carried = piece(seen, "ghost")) {
                old_place = old_place || apart(carried->box.center(), {85, 70}) < 12;
                if (last) expect(apart(last->center(), carried->box.center()) < 80);
                last = carried->box;
            }
            new_place = seen.pointer && within(*seen.pointer, {600, 400, 90, 60});
        }
        expect(old_place && new_place && last && apart(last->center(), {645, 430}) < 1) << "from the old to the new";
    };

    "the same thing changed again before it was seen is one act, its first value to its last"_test = [] {
        Desk desk;
        desk.act(0, ActKind::set, "e", {}, "x", "0", "1");
        (void)desk.at(0.01);
        desk.act(0.02, ActKind::set, "a", {}, "x", "0", "10");
        for (int value = 1; value < 6; ++value) desk.act(0.02 + value * 0.01, ActKind::set, "a", {}, "x", std::format("{}", value * 10), std::format("{}", (value + 1) * 10));
        std::set<std::string> said;
        for (int step = 0; step <= 360; ++step)
            for (const PieceSeen& one : desk.at(0.1 + step * frame).pieces)
                if (one.piece->draw == "words") said.emplace(one.words);
        expect(eq(said, (std::set<std::string>{"x 0 → 1", "x 0 → 60"})));
    };

    "known before it is due, as in a film: there as it is done, not after"_test = [] {
        Desk desk;
        desk.act(0, ActKind::point, "a");
        (void)desk.at(1);
        Act due{.number = 90, .actor = "agent:ada", .kind = ActKind::set, .operation = "board.do", .targets = {{"board", "e"}}, .place = {}, .time = {}, .property = "x", .before = "1", .after = "2",
                .intent = {}, .code = {}, .text = {}, .at = 3, .ended = 3};
        desk.shown.tell(due, nullptr, 1.5, desk.board.place());
        expect(within(*desk.at(2).pointer, desk.board.boxes["a"])) << "a second before, it has not set out";
        expect(desk.at(2.8).under_way);
        expect(piece(desk.at(2.99), "words") == nullptr) << "nothing is said of it before it is done";
        const ActsSeen& now = desk.at(3.0);
        expect(!now.under_way && within(*now.pointer, desk.board.boxes["e"])) << "there as it is done";
        expect(now.hand.scale.x < 0.85) << std::format("… pressed in to {:.2f}", now.hand.scale.x);
        expect(now.behind == 0.0);
        expect(piece(desk.at(3.1), "words") != nullptr);
    };

    "put in or moved, known before: drawn out before the thing is there, which then is in its frame; carried, and let go as it is there"_test = [] {
        Desk desk;
        desk.act(0, ActKind::point, "a");
        (void)desk.at(1);
        const Rect whole{500, 100, 200, 120};
        Act put{.number = 90, .actor = "agent:ada", .kind = ActKind::insert, .operation = "board.do", .targets = {{"board", "new"}}, .place = {}, .time = {}, .property = {}, .before = {}, .after = {},
                .intent = {}, .code = {}, .text = {}, .at = 3, .ended = 3};
        desk.shown.tell(put, nullptr, 1.5, desk.board.place(), std::array{whole});
        float before = 0, just_before = 0;
        for (double time = 1.6; time < 3; time += frame)
            if (const PieceSeen* drawn = piece(desk.at(time), "frame")) before = before == 0 ? drawn->box.width : before, just_before = drawn->box.width;
        expect(before < 60 && just_before > 180) << std::format("from {} to {} px wide as it is due", before, just_before);
        desk.board.boxes["new"] = whole;
        const PieceSeen* framed = piece(desk.at(3.0), "frame");
        expect(fatal(framed != nullptr));
        expect(std::abs(framed->box.width - whole.width) < 1) << "as it comes to be there its frame is whole";

        const Rect old_place = desk.board.boxes["a"], new_place{600, 400, 90, 60};
        Act moved{.number = 91, .actor = "agent:ada", .kind = ActKind::move, .operation = "board.do", .targets = {{"board", "a"}}, .place = {}, .time = {}, .property = {}, .before = {}, .after = {},
                  .intent = {}, .code = {}, .text = {}, .at = 6, .ended = 6};
        desk.shown.tell(moved, nullptr, 4.5, desk.board.place(), std::array{new_place});
        std::optional<Rect> first, last;
        for (double time = 4.6; time < 6; time += frame)
            if (const PieceSeen* carried = piece(desk.at(time), "ghost")) first = first ? first : std::optional(carried->box), last = carried->box;
        expect(fatal(first && last));
        expect(apart(first->center(), old_place.center()) < 20) << "taken hold of where it is";
        desk.board.boxes["a"] = new_place;
        expect(apart(*desk.at(6.0).pointer, new_place.center()) < 1 && apart(last->center(), new_place.center()) < 20) << "let go where it then is";
    };

    "less of it: the pointer alone, still marks, nothing; and a kind the theme does not show"_test = [] {
        Desk desk;
        desk.act(0, ActKind::point, "a");
        (void)desk.at(0.9, ActsLevel::pointer);
        desk.act(1, ActKind::set, "e", {}, "x", "1", "2");
        bool went = false, pieces = false;
        for (int step = 0; step <= 200; ++step) {
            const ActsSeen& seen = desk.at(1 + step * frame, ActsLevel::pointer);
            went = went || seen.under_way, pieces = pieces || !seen.pieces.empty();
        }
        expect(went && !pieces);
        desk.act(4, ActKind::set, "a", {}, "x", "1", "2");
        const ActsSeen& still = desk.at(4, ActsLevel::marks);
        expect(within(*still.pointer, desk.board.boxes["a"]) && !still.under_way && !still.moving && still.trail.empty()) << "there at once, nothing moving";
        expect(!desk.at(4.1, ActsLevel::off).pointer.has_value());

        Desk quiet;
        quiet.theme.acts["look"] = {.hidden = true};
        quiet.act(0, ActKind::point, "a");
        (void)quiet.at(0.9);
        quiet.act(1, ActKind::look, "e");
        expect(within(*quiet.at(2).pointer, quiet.board.boxes["a"])) << "a look is not followed where the theme says so";
    };

    "the same acts give the same moments, asked for sixty times a second or two hundred and forty"_test = [] {
        const auto course = [](int rate) {
            Desk desk;
            std::vector<std::optional<Point>> out;  // none: before it has come
            const std::array<std::pair<double, std::string>, 5> script{{{0.0, "a"}, {0.5, "e"}, {0.6, "b"}, {0.65, "c"}, {1.4, "d"}}};
            std::size_t next = 0;
            for (int step = 0; step <= 3 * rate; ++step) {
                const double time = static_cast<double>(step) / rate;
                while (next < script.size() && script[next].first <= time) desk.act(script[next].first, ActKind::set, script[next].second, {}, "x", "1", "2"), ++next;
                const ActsSeen& seen = desk.at(time);
                if (step % (rate / 20) == 0) out.push_back(seen.pointer);
            }
            return out;
        };
        const std::vector<std::optional<Point>> slow = course(60), fast = course(240);
        expect(fatal(eq(slow.size(), fast.size())));
        expect(std::ranges::count_if(slow, [](const auto& at) { return at.has_value(); }) > 50);
        float most = 0;
        for (std::size_t index = 0; index < slow.size(); ++index) {
            expect(slow[index].has_value() == fast[index].has_value()) << index;
            if (slow[index] && fast[index]) most = std::max(most, apart(*slow[index], *fast[index]));
        }
        expect(most == 0) << std::format("{} px apart", most);
    };

    "one act of a record has a motion of its own; how long each takes to be seen is what it plays"_test = [] {
        Desk desk;
        expect(fatal(put_acts(desk.theme, *parse_json(R"({"#2": {"hand": "none", "pieces": [{"draw": "underline", "play": "write_in", "lasts": 0.3}]}})")).has_value()));
        desk.act(0, ActKind::set, "a", {}, "x", "1", "2");
        (void)desk.at(0);
        desk.act(3, ActKind::set, "e", {}, "x", "1", "2");
        desk.act(6, ActKind::set, "a", {}, "x", "1", "2");
        const auto drawn = [&](double from) {
            std::set<std::string> out;
            for (double time = from; time < from + 2; time += 1.0 / 60)
                for (const PieceSeen& one : desk.at(time).pieces) out.insert(one.piece->draw);
            return out;
        };
        expect(eq(drawn(3), (std::set<std::string>{"underline"})));
        expect(eq(drawn(6), (std::set<std::string>{"frame", "words"}))) << "the next as any of its kind";
        const Theme theme = Theme::light();
        expect(seen_for(theme.act("set")) > 1.2 && seen_for(theme.act("set")) < 1.5) << seen_for(theme.act("set"));
        expect(seen_for(theme.act("run")) < 0.5) << "what goes round takes what the act takes";
        expect(eq(seen_for(ActMotion{.hidden = true}), 0.0));
    };

    "words name what an act has: of several names the first that says something, a value as it is, a word unknown as it stands"_test = [] {
        Desk desk;
        expect(fatal(put_acts(desk.theme, *parse_json(R"({"set": {"pieces": [{"draw": "words", "text": "{intent|property}: {before} → {after}? {other}", "stays": 1}]}})")).has_value()));
        const auto said = [&](double from) {
            for (double time = from; time < from + 2; time += 1.0 / 60)
                if (const PieceSeen* words = piece(desk.at(time), "words")) return std::string(words->words);
            return std::string();
        };
        desk.act(0, ActKind::set, "a", {}, "note", {}, R"("{after}")");
        expect(eq(said(0), std::string("note: {after}? {other}"))) << "nothing before: no arrow";
        desk.act(4, ActKind::set, "a", {}, "note", R"("one")", R"("two")");
        expect(eq(said(4), std::string("note: one → two? {other}")));
    };

    "what it points at moves while it is there: it goes with it"_test = [] {
        Desk desk;
        desk.act(0, ActKind::set, "a", {}, "x", "1", "2");
        const Point before = *desk.at(1.5).pointer;
        desk.board.boxes["a"].y += 200;
        const Point after = *desk.at(1.5 + frame).pointer;
        expect(std::abs(after.y - before.y - 200) < 0.01f && after.x == before.x);
    };
}};
