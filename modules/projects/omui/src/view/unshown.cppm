// omui.view:unshown — the places a design changed that the person has not been shown yet, and when
// each is shown (LD3, D-480, D-485). The application is at its newest version all along; what waits
// is the picture, place by place. It holds no runtime and reads no clock: the time is given, so the
// same changes give the same showing.
export module omui.view:unshown;

import std;

export namespace omui {

// What a place's change is, in the order a beat shows it: what holds places first, then looks.
enum class ChangeKind : std::uint8_t { added, removed, moved, words, looks };

struct PlaceChange {
    std::string place;         // the node's address ("main/bar/stop")
    std::string who;           // the participant
    std::string words;         // why, as they said it
    std::uint64_t change = 0;  // which of their changes it came with: a new number, their next one
    ChangeKind kind = ChangeKind::looks;
    double size = 0;         // of the window it takes, 0 … 1
    std::uint32_t step = 0;  // of a batch, which: its places are shown before the next step's
};

// How a place is needed: somebody points at it (or it has the keyboard's focus, is chosen, is being
// scrolled), or presses or types in it — another participant acting there counts as the second.
enum class Need : std::uint8_t { pointed, pressed };

// What starts now: these places together, over `length` seconds. `folded`: more than none, this
// many changes are one transition.
struct ShowNow {
    std::vector<std::string> places;
    double length = 0;
    std::size_t folded = 0;
};

struct ShowPolicy {
    double behind = 3;     // changes one after another: at most this late (1 … 5)
    double catch_up = 1;   // the one transition to the newest (0 … 3)
    double first_gap = 8;  // how far apart a participant's changes are expected at first
    double used = 0.8;     // of the expected gap, for showing
    double beat_least = 1.2, beat_most = 3.2;
    double pressed = 0.2;  // a place pressed is there in this
    double folded = 1;     // at most, the transition of what the next change finds unshown
};

class Unshown {
public:
    ShowPolicy policy;

    // One place of a participant's change. The same place changed again before it is shown stays
    // one entry, with the newest words. A new number for a participant is their next change: what
    // of the one before is still unshown is one transition, starting at once.
    void changed(PlaceChange change, double now);
    // The place is needed: it, what is in it, and the containers around it whose own placing waits
    // are shown now. Nothing where none of them waits.
    void needed(std::string_view place, Need how, double now);
    void newest(double now);            // all of them now, as one, over catch_up
    void drop(std::string_view place);  // its node is gone: nothing to show
    // These places are one layout, and are shown together: whichever is due or needed first takes the
    // others with it. A place keeps what it was already with.
    void together(std::span<const std::string> places);
    // What starts at `now`.
    [[nodiscard]] std::vector<ShowNow> tick(double now);

    [[nodiscard]] bool empty() const noexcept {
        return waiting_.empty() && starting_.empty();
    }
    [[nodiscard]] std::size_t waiting() const noexcept {
        return waiting_.size();
    }
    [[nodiscard]] bool waits(std::string_view place) const noexcept;
    // When the oldest of what waits was made; none where nothing waits.
    [[nodiscard]] std::optional<double> since() const noexcept;
private:
    struct Entry {
        PlaceChange change;
        double made = 0, start = 0;
        std::uint32_t group = 0;  // 0: alone
    };
    struct Participant {
        std::string name;
        std::uint64_t change = 0;
        double at = 0;               // when their last change came
        std::deque<double> gaps;     // the last five
        std::optional<double> fold;  // what their change before left unshown goes over this
    };
    std::vector<Entry> waiting_;
    std::vector<ShowNow> starting_;  // decided, to be handed out at the next tick
    std::vector<Participant> participants_;
    std::uint32_t groups_ = 0;  // the groups numbered (together)

    Participant& participant(const std::string& name);
    [[nodiscard]] double expected_gap(const std::string& name) const;
    // Which of what waits `which` takes, and what is with them.
    template <class Which>
    [[nodiscard]] std::vector<bool> taken(Which&& which) const;
    // The entries `which` takes, and what is with them, become one transition over `length`.
    template <class Which>
    void fold(Which&& which, double length, std::size_t folded);
    void plan(const std::string& who, double now);  // the beats of what of their change waits
    void settle();  // what each participant's change before left unshown, one transition
};

// The seconds a change of a place takes to be seen, by how much of the window it is: 0.5 … 1.2.
[[nodiscard]] double seen_length(double size) noexcept;

}  // namespace omui
