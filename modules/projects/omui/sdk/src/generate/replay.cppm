// omui.generate:replay — the design shown in place (G8, D-253): how an
// application was designed — a replay (mlibs.agent's replay@1, which
// design.history.export writes from the design's history) — played in the
// running application, not as a film: each step's script texts run in place
// of its scripts' (as an edit runs, its changes presented as an edit's are),
// under the step's caption and a timeline of how far it has come, its maker shown at
// what the step built (a note at the step's node: the agent's presence, D-160);
// played as a show when it has one (FE4, AG3; a hanim.timeline the director made of the replay: design.show) — each
// step on screen for its beat, and what the step changes presented as a design edit is (written in, springing)
// slowed so that what is seen to move (design.show measured it: the clip's `moving`) fills most of its beat, so that
// the time read is time something is seen to change;
// at the end the application's own scripts again. A person (its play button,
// the timeline they scrub, Close) or an agent (generate.replay) plays, pauses,
// goes to a step and stops; every step shown is a real interface. Played, it holds
// while none of its window can be seen (a hidden tab) and goes on when it is. Its course
// can lie on a node of the application's own (`course`: a path's id, the
// site's O): where the step's interface has it, the steps are on that shape
// where it is drawn, and the card has no line of its own. Its show's sound (AG8; `sound`, where the page serves what
// the show's timeline states, rendered when it was built) plays only when the person turns it on — by the host's own
// player (Runtime::NativeSurfaces::play_recording), on the show's clock: paused, sent on or back, faster or slower
// with it; the program mixes nothing.
//
//     omui::generate::Replayer replayer(runtime, *mlibs::agent::read_replay(text),
//         [&](const auto& texts) { return player.show(texts); }, [&] { player.discard_edits(); });
//     replayer.play(1);
export module omui.generate:replay;

import std;
import omui.core;
import omui.view;
import mlibs.agent;
import hanim.timeline;

export namespace omui::generate {

// A step's texts run in place of the scripts' (the player's show), or why not.
using ShowTextsFn = std::function<std::expected<void, std::string>(const std::map<std::string, std::string>& texts)>;

class Replayer {
public:
    // `restore`: the application's own scripts again (the player's edits dropped). `course`: the id of a path its
    // course lies on where a step's interface has one (omui.config.ts's generation.replay.course), else the card's.
    // `show`: the replay's show (its `states` track a clip a step, in order), else each step's own seconds.
    // `sound`: where its show's sound is (omui.config.ts's generation.replay.sound; empty: none), off until turned on.
    Replayer(Runtime& runtime, mlibs::agent::Replay replay, ShowTextsFn show, std::function<void()> restore, std::string course = {},
             std::optional<hanim::timeline::Timeline> show_timeline = std::nullopt, std::string sound = {});
    ~Replayer();
    Replayer(const Replayer&) = delete;
    Replayer& operator=(const Replayer&) = delete;

    // Plays from step `from` (1: the first), each step its seconds divided by `speed` (¼ to 4).
    std::expected<void, std::string> play(std::size_t from = 1, double speed = 1);
    void pause();
    // Shows step `step` (1 …) and stays there.
    std::expected<void, std::string> at(std::size_t step);
    // The application as it ships again, the caption gone.
    void stop();
    // Its show's sound on or off (off until the person or an agent turns it on); false where there is none to hear —
    // no sound named, or a host without a player of its own.
    bool hear(bool on);
    [[nodiscard]] bool hearing() const noexcept { return hearing_.peek(); }
    // Where in its show it is, in seconds at speed 1 (0: as it ships).
    [[nodiscard]] double time() const;

    // The steps (caption, who, seconds) and where it is: `at` 0 is the application as it ships.
    [[nodiscard]] Value state() const;
    [[nodiscard]] std::size_t step() const noexcept { return at_; }
    // Playing: its next step due, or held while the window is unseen (it goes on when seen again).
    [[nodiscard]] bool playing() const noexcept { return timer_ != 0 || held_ >= 0; }
    [[nodiscard]] const mlibs::agent::Replay& replay() const noexcept { return replay_; }

    // A step's time on screen at speed 1: its beat in the show, else its own seconds.
    [[nodiscard]] double seconds_of(std::size_t step) const noexcept;
    // The slot its caption is mounted at, over the application.
    static constexpr std::string_view slot = "generate.replay";
    // How much of a step's time on screen what it changes is seen to move while playing (the rest it rests).
    static constexpr double presented = 0.85;

private:
    std::expected<void, std::string> show(std::size_t step, bool playing = false);
    // `next`: the beat after the last one, on from when that was due.
    void schedule(std::optional<double> left = std::nullopt, bool next = false);
    void present();
    void place_course();  // on the course's node where the step's interface has it

    Runtime&                 runtime_;
    mlibs::agent::Replay     replay_;
    ShowTextsFn              show_;
    std::function<void()>    restore_;
    std::vector<double>      beats_;        // a step's beat in the show, in seconds (empty: the steps' own)
    std::vector<double>      moving_;       // how long a step's change is seen to move at pace 1 (the show's; 0: unmeasured)
    std::size_t              at_ = 0;       // the step shown (0: none)
    double                   speed_ = 1;
    std::uint64_t            timer_ = 0;    // the next step's (0: paused, or held)
    double                   due_ = 0;      // when it is due, on the runtime's clock
    double                   held_ = -1;    // what was left of the step's time when the window went unseen (-1: not held)
    Watch                    seen_;         // the window seen or not (omui::window().is_shown)
    bool                     ended_ = false;
    std::string              problem_;      // why the last step could not be shown
    Signal<std::string>      caption_{std::string()}, who_{std::string()};
    Signal<double>           shown_{0.0};   // the step shown, on the person's timeline (they scrub it)
    Signal<std::string>      toggle_{std::string("Pause")};  // its play button's word
    std::string              course_;       // the id of the path its course lies on (empty: the card's line)
    Signal<std::string>      over_{std::string()}, course_shape_{std::string()}, course_box_{std::string()};
    Signal<bool>             on_node_{false};  // the step's interface has that path
    std::uint64_t            looking_ = 0;     // a look for it again (a page shown when its evaluation settles)
    int                      looks_ = 0;
    std::set<std::string>    noted_;        // the makers whose notes it put up (withdrawn at the end)
    bool                     mounted_ = false;
    void                     said_playing();
    // Its sound where the show is now (the host's player: playing, held, or stopped).
    void                     heard();
    [[nodiscard]] bool       audible() const;  // a sound named and a host that plays one
    std::string              sound_;            // where its show's sound is (empty: none)
    Signal<bool>             hearing_{false};   // the person turned it on
    Signal<std::string>      sound_word_{std::string("Sound")};  // its button's word
    bool                     sounded_ = false;  // the host was told to play it (and not yet to stop)
    double                   paused_into_ = 0;  // how far into the step's beat it was paused (at speed 1)
};

}  // namespace omui::generate
