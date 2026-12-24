// omui.hanim:machine — an animation state machine (hanim.machine, D-358) driven by signals (OM7): a signal bound to an
// input writes it whenever the signal changes; a binding's property signal takes the machine's value after each write
// and each advance; a two-way binding's signal written by someone else (a person's drag) writes its input back through
// the map's inverse. hanim knows no signal: the signals are omui's, the machine is hanim's, and this is the one place
// that knows both (a game's state reaches the same inputs through its own bridge).
//
//     auto hovered = omui::signal(false);
//     auto glow = omui::signal(0.0);
//     omui::animation::MachineSignals driven(machine);
//     driven.input(*chart.input("hovered"), hovered);  // hovered.set(true): the machine's `hovered` is 1 from now
//     driven.property(0, glow);                         // glow follows binding 0 after each write and advance
//     driven.advance(hanim::seconds{1.0 / 120});        // a frame
export module omui.hanim:machine;

import std;
export import hanim.machine;
export import omui.view;

export namespace omui::animation {

class MachineSignals {
public:
    // Drives `machine`, which outlives it.
    explicit MachineSignals(hanim::machine::Machine& machine) noexcept : machine_(&machine) {}
    ~MachineSignals() = default;
    MachineSignals(const MachineSignals&) = delete;
    MachineSignals& operator=(const MachineSignals&) = delete;

    // A boolean or number input written from the signal now and whenever it changes.
    void input(hanim::machine::sc::InputId input, Signal<bool> signal);
    void input(hanim::machine::sc::InputId input, Signal<double> signal);
    // A trigger fired each time the count rises (a press counted where it happens).
    void trigger(hanim::machine::sc::InputId trigger, Signal<std::uint64_t> count);
    // Binding `binding`'s property published into the signal now, after each write and each advance; a two-way
    // binding's signal set by someone else writes its input back (and the input's signal, when it has one).
    void property(std::size_t binding, Signal<double> signal);
    // Time on, then the properties published.
    void advance(hanim::seconds by);

    // The last write the machine refused (a value it cannot take, a one-way property set), with why; none since all held.
    [[nodiscard]] const std::optional<std::string>& refused() const noexcept { return refused_; }

private:
    struct Property {
        std::size_t    binding = 0;
        Signal<double> signal;
        double         published = 0;
    };
    void publish();
    void wrote(bool held, std::string why);

    hanim::machine::Machine* machine_;
    std::vector<Property>    properties_;
    // Each input's signal, set to what a two-way property wrote back.
    std::vector<std::pair<hanim::machine::sc::InputId, std::function<void(double)>>> inputs_;
    std::vector<Watch>       watches_;
    std::optional<std::string> refused_;
};

}  // namespace omui::animation
