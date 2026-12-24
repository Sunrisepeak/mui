// omui.ui.base:acts_shown — what is seen of one participant's acts at a moment (D-434 … D-437): their pointer on its way
// from one act to the next, what it does there, and the pieces drawn at the place. A function of the acts told, the
// theme's table and the time, every way and recipe hanim's: nothing here animates by itself, and what draws it (the
// presence, a film of the work) asks for the moment it wants.
//
//   told      as an act begins, where its places are; as it has ended, what it was (meng.agent:acts)
//   planned   one after another: the pointer sets out when the act is known, or — of work played again, whose next act is
//             on record — so that it has come and its hand has done what it does there as the act is done; the more wait,
//             the faster, so that each is seen within a second of its being done; the same thing changed again meanwhile is
//             one act, its first value to its last; where even that is too fast to follow, several are seen together, each
//             answering at its own place while the pointer goes to the last of them
//   seen      the pointer goes on from where it is with the speed it has; where a place moves (it scrolls), its end moves
//
// What was done is done: nothing waits for any of this.
export module omui.ui.base:acts_shown;

import std;
import omui.core;
import omui.view;
import meng.agent;

export namespace omui {

// How much of participants' acts is shown: all of it; the pointers going from place to place; where everyone is, nothing
// moving; nothing.
enum class ActsLevel : std::uint8_t { full, pointer, marks, off };
[[nodiscard]] std::optional<ActsLevel> parse_acts_level(std::string_view name) noexcept;

// Where a drawer shows a target, in its own coordinates; none: not shown there.
using MarkPlace = std::function<std::optional<Rect>(const meng::agent::Target& target, const meng::agent::Place* place)>;

// Seconds an act shown so takes to be seen at its own pace, from when the pointer is there: what a film gives it at the
// least (0: not shown).
[[nodiscard]] double seen_for(const ActMotion& motion);

// A piece of an act's motion at a moment: what to draw, where, and how it is on its course.
struct PieceSeen {
    const ActPiece*      piece = nullptr;
    meng::agent::ActKind kind = meng::agent::ActKind::look;
    std::uint64_t        act = 0;   // the act it is of, and which of its motion's pieces: what tells it from the others
    std::size_t          index = 0;
    Rect                 box;       // where it is drawn (a ring's and the words': where the pointer stood, no size)
    hanim::RecipePose    look;      // … as its recipe has it, about the box's middle
    std::string_view     words;     // of `words`: filled in
};

struct ActsSeen {
    std::optional<Point>               pointer;          // where their pointer points now
    hanim::PresencePose                hand;             // … and how it is held: pressed in, shaking
    float                              there = 1;        // how much it is there: it comes and goes
    bool                               under_way = false;  // it is on its way
    const meng::agent::Target*         at = nullptr;     // the thing it stands at (none on its way, or nowhere)
    double                             since = 0;        // when it came to where it is (on its way: when it will)
    std::span<const hanim::TrailPoint> trail;            // where it was, now first (none at rest)
    std::span<const PieceSeen>         pieces;
    const meng::agent::Act*            act = nullptr;    // the one shown now
    double                             behind = 0;       // seconds between that act and its being seen
    bool                               moving = false;   // something of it goes on after this moment
    bool                               goes_on = false;  // … until something else ends it (an operation running)
    double                             next = std::numeric_limits<double>::infinity();  // when something of it begins by itself
};

class ActsShown {
public:
    // How they are shown: by which theme, for whom, how much of it, how fast.
    struct Manner {
        const Theme*     theme = nullptr;
        std::string_view participant, role;
        ActsLevel        level = ActsLevel::full;
        double           pace = 1;
    };

    // An act as its book tells it (`undone`: of an `undo`, the act it took back, where that is known). One told before it
    // is done — `at` later than `known`: a film's, whose next act is on record — is seen as it is done; `foreseen`: where
    // its places will be then, as a first run of the same work saw them (what is not there yet has no place to go to).
    void tell(const meng::agent::Act& act, const meng::agent::Act* undone, double known, const MarkPlace& place, std::span<const Rect> foreseen = {});
    // Where the presence book has their pointer: what no act led to (their own device moved) it follows as it comes.
    void point(const std::optional<meng::agent::Pointed>& where, double since);

    // What is seen at `time`; asked in the order of time (what is over is let go). Valid until it is asked again.
    [[nodiscard]] const ActsSeen& at(double time, const Manner& manner, const MarkPlace& place);
    // How much of the frame round a place chosen or held is drawn, and how it is: none before their pointer has come to
    // draw it, whole once it has.
    [[nodiscard]] hanim::RecipePose frame(meng::agent::ActKind kind, const meng::agent::Target& target, double time) const noexcept;
    // When an act was last told; and whether nothing of any is left to be seen.
    [[nodiscard]] double told() const noexcept { return told_; }
    [[nodiscard]] bool idle(double time) const noexcept;

private:
    struct Playing {  // a piece on its recipe
        hanim::Recipe recipe;
        double        from = 0, until = 0;  // playing and staying; then it fades, where its recipe does not take it away
    };
    struct Stop {
        meng::agent::Act     act;
        meng::agent::ActKind kind = meng::agent::ActKind::look;  // shown as
        bool                 reversed = false;
        bool                 follows = false;   // no act's: the pointer's own way
        bool                 open = false;      // not answered yet: until it is
        std::vector<Rect>    before, boxes;     // where its places were, and are; `nowhere` where not shown
        std::vector<Rect>    foreseen;          // … and will be, of one not done yet
        double               known = 0, due = 0;
        // Planned:
        double               sets_out = 0, there = 0, done_with_hand = 0, done = 0, leaves = 0, over = 0;
        double               behind = 0;        // the most that it, or one seen with it, is seen after it was done
        double               pace = 1;
        bool                 drags = false, carries = false;  // its hand draws it out, or carries it from where it was
        hanim::Vec2          stands;            // where in its place the hand is once it is done
        bool                 aside = false;     // answers at its place while the pointer goes to another
        std::size_t          others = 0;        // so many are seen with it
        ActMotion            motion;
        std::optional<hanim::Recipe> hand;
        std::vector<Playing> pieces;
        std::string          words;
        bool                 seen = false;      // its place is shown here
    };
    struct Way {
        hanim::Travel travel;
        std::uint64_t stop = 0;         // whose: it ends at its first place …
        bool          was = false;      // … as that was before the act
        hanim::Vec2   grip;             // where in it, 0 … 1 of its size
    };

    void plan(double time, const Manner& manner, const MarkPlace& place);
    // Where a stop's places are at `time`; how it is shown; how long, at its own pace, from setting out until it is done.
    static void placed(Stop& stop, double time, const MarkPlace& place);
    static void closest(Stop& stop, const MarkPlace& place);
    static void decide(Stop& stop, const Manner& manner);
    [[nodiscard]] double takes(const Stop& stop, hanim::Vec2 from, const Manner& manner) const;
    void set_out(Stop& stop, double when, double pace, bool more, const Manner& manner);
    void answer(Stop& stop, double when, double pace, const Manner& manner);
    static void play(Stop& stop);
    [[nodiscard]] static bool goes(const Stop& stop, const ActPiece& piece, const Playing& playing) noexcept;
    void go(Stop& stop, bool was, hanim::Vec2 grip, double when, const Manner& manner, double least = 0);
    [[nodiscard]] const Stop* stop_of(std::uint64_t number) const noexcept;
    [[nodiscard]] hanim::Vec2 end_of(const Way& way) const noexcept;
    [[nodiscard]] hanim::Vec2 pointer_at(double time) const noexcept;

    struct Begun {
        meng::agent::Act  act;
        std::vector<Rect> boxes;
    };
    std::vector<Begun>              begun_;    // asked, not answered yet
    std::deque<Stop>                stops_;    // planned, then waiting
    std::size_t                     planned_ = 0;
    std::uint64_t                   next_way_ = 0;  // numbers for the pointer's own ways, from the top
    std::vector<Way>                ways_;     // the last few, as far back as the trail
    std::optional<double>           came_, went_;     // it comes to be seen, and is to go once what it does is done
    bool                            gone_ = false;    // it has gone
    std::optional<meng::agent::Pointed> pointed_;  // as the book had it last
    std::vector<hanim::TrailPoint>  trail_;
    std::vector<PieceSeen>          seen_pieces_;
    ActsSeen                        seen_;
    double                          told_ = -std::numeric_limits<double>::infinity();
};

}  // namespace omui
