// omui.ui.base:acts_shown — what is seen of one participant's acts at a moment (D-434 … D-437): their pointer on its way
// from one act to the next, what it does there, and the pieces drawn at the place. A function of the acts told, the
// theme's table and the time, every way and recipe hanim's: nothing here animates by itself, and what draws it (the
// presence, a film of the work) asks for the moment it wants.
//
//   told      as an act begins, where its places are; as it has ended, what it was (meng.agent:acts)
//   planned   one after another: the pointer sets out when the act is known, or so that it is there as the act is due;
//             the more wait, the faster, so that what is seen is never more than a second behind what was done; the same
//             thing changed again meanwhile is one act, its first value to its last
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

// A piece of an act's motion at a moment: what to draw, where, and how it is on its course.
struct PieceSeen {
    const ActPiece*      piece = nullptr;
    meng::agent::ActKind kind = meng::agent::ActKind::look;
    std::uint64_t        act = 0;   // the act it is of, and which of its motion's pieces: what tells it from the others
    std::size_t          index = 0;
    Rect                 box;       // where it is drawn (a ring's and the words': the pointer's place, no size)
    hanim::RecipePose    look;      // … as its recipe has it, about the box's middle
    std::string_view     words;     // of `words`: filled in
};

struct ActsSeen {
    std::optional<Point>               pointer;          // where their pointer points now
    hanim::PresencePose                hand;             // … and how it is held: pressed in, shaking
    float                              there = 1;        // how much it is there: it comes and goes
    bool                               under_way = false;  // it is on its way
    double                             since = 0;        // when it came to where it is (on its way: when it will)
    std::span<const hanim::TrailPoint> trail;            // where it was, now first (none at rest)
    std::span<const PieceSeen>         pieces;
    const meng::agent::Act*            act = nullptr;    // the one shown now
    double                             behind = 0;       // seconds between that act and its being seen
    bool                               moving = false;   // something of it goes on after this moment
    bool                               goes_on = false;  // … until something else ends it (an operation running)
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

    // An act as its book tells it (`undone`: of an `undo`, the act it took back, where that is known). An act told before
    // it is due — `at` later than `known` — is seen as it is due: a film's, whose next act is on record.
    void tell(const meng::agent::Act& act, const meng::agent::Act* undone, double known, const MarkPlace& place);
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
        std::vector<Rect>    before, boxes;     // where its places were, and are; empty where not shown
        double               known = 0, due = 0;
        // Planned:
        double               sets_out = 0, there = 0, done_with_hand = 0, leaves = 0, over = 0;
        double               pace = 1;
        ActMotion            motion;
        std::optional<hanim::Recipe> hand;
        std::vector<Playing> pieces;
        std::string          words;
        bool                 seen = false;      // its place is shown here
    };
    struct Way {
        hanim::Travel travel;
        std::uint64_t stop = 0;         // whose
        std::size_t   box = 0;          // which of its places it ends at …
        bool          was = false;      // … as that was before the act
        hanim::Vec2   grip;             // where in it, 0 … 1 of its size
    };

    void plan(double time, const Manner& manner, const MarkPlace& place);
    void set_out(Stop& stop, double when, double pace, bool more, const Manner& manner);
    void play(Stop& stop);
    void go(Stop& stop, std::size_t box, bool was, hanim::Vec2 grip, double when, const Manner& manner, double least = 0);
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
    std::optional<double>           came_, went_;
    std::optional<meng::agent::Pointed> pointed_;  // as the book had it last
    std::vector<hanim::TrailPoint>  trail_;
    std::vector<PieceSeen>          seen_pieces_;
    ActsSeen                        seen_;
    double                          told_ = -std::numeric_limits<double>::infinity();
};

}  // namespace omui
