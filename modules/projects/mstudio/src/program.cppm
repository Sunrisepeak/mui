// mstudio:program (the package's own) — a program this system runs for a service (mstudio:service): started within its
// bounds, its streams read and written without waiting, its end and what brought it about known. src/native/system runs
// one; src/native/web says that a page runs none.
module mstudio:program;

import std;
import :service;

namespace mstudio {

class Program {
public:
    [[nodiscard]] static std::expected<Program, std::string> start(const ServiceLaunch& launch, const ServiceLimits& limits);
    Program(Program&&) noexcept;
    Program& operator=(Program&&) noexcept;
    ~Program();

    // To its input; a program that reads no more has ended, or is ending: `ended` says why.
    void write(std::string_view bytes);
    // What it wrote since it was last asked, on its output and its error stream ("" nothing).
    [[nodiscard]] std::string output();
    [[nodiscard]] std::string errors();
    struct End {
        enum class Bound : std::uint8_t { none, memory, processor };
        Bound past = Bound::none;     // the bound it went past
        bool by_environment = false;  // the system ended it, `code` its condition; else it did, `code` its own
        int code = 0;
    };
    [[nodiscard]] std::optional<End> ended();
    void kill();
    // Asked to end, by the end of its input; what does not within a moment, is ended.
    void stop();
    [[nodiscard]] std::uint64_t id() const noexcept;

    [[nodiscard]] static ServiceBounds bounds() noexcept;

private:
    struct State;
    explicit Program(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

}  // namespace mstudio
