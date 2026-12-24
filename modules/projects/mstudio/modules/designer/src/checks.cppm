// mstudio.designer:checks — the least checks in the thinking time (LD9, D-486). After an agent's change, while nothing
// moves and no one asks, what it did is looked at in a twin: does it run, does something leave its box or lie over
// another, is a text cut, is an ink hard to read, is a press target too small — in the look it has, the other scheme
// and a narrow window (omui::Runtime::look_problems, layout and values, no pixels). What the change brought is told
// with its maker's next answer, at most three lines, each said once.
module mstudio.designer:checks;

import std;
import omui.core;
import omui.view;
import omui.player;

namespace mstudio::designer {

class Checks {
public:
    using Texts_ = std::map<std::string, std::string>;
    using Twins = std::function<std::expected<std::unique_ptr<omui::player::Twin>, std::string>()>;
    struct Found {
        std::string node, kind, fact;
        std::string where;  // "" as it looks now, "the other scheme", "360 wide"
    };

    Checks(omui::Runtime& runtime, Twins twins) : rt(runtime), twin(std::move(twins)) {}
    Checks(const Checks&) = delete;
    Checks& operator=(const Checks&) = delete;
    ~Checks();

    // An agent's change, `before` the texts it was made on and `now` those it left.
    void changed(const std::string& who, Texts_ before, Texts_ now);
    // Another's change (the person's, a file's): what is looked at is `now`.
    void moved(Texts_ now);
    // A request came: what is under way waits for it.
    void asked() noexcept { ++requests; }

private:
    // One look at some texts, a condition a step.
    struct Look {
        Texts_                                texts;
        std::unique_ptr<omui::player::Twin>   shown;
        std::vector<Found>                    found;
        int                                   next = 0;  // the condition: as it looks, the other scheme, narrow
    };
    struct Seen {
        Texts_             texts;
        std::vector<Found> found;
    };

    void schedule(double delay);
    void step();
    [[nodiscard]] bool work();  // one step of it; false: nothing is left
    [[nodiscard]] bool look(Look& at);  // one condition; true: all are done
    void tell();

    omui::Runtime& rt;
    Twins          twin;

    std::optional<Seen>   base;   // what was wrong before the changes not yet looked at
    std::optional<Seen>   last;   // the last texts looked at
    std::optional<Texts_> before; // … and those the changes were made on
    std::optional<Texts_> after;  // … and what they left
    std::optional<Look>   doing;
    std::vector<std::string>           who;   // the agents whose changes await
    std::set<std::string, std::less<>> said;  // problems told and not mended
    std::uint64_t requests = 0, timer = 0;
};

}  // namespace mstudio::designer
