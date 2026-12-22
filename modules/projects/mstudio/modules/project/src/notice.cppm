// mstudio.project:notice — a project's files as the system tells of them. What another program saves in the project (an
// editor, a coding agent working on its files) is read as soon as it is whole, not at the window's next look a quarter of
// a second later. A thread of its own waits for the system's notice (mcpplibs.os's watcher); where the system gives none
// (a page) there is no thread, and the window's look is all there is.
module mstudio.project:notice;

import std;

namespace mstudio {

class Notice {
public:
    // `told` is called on the notice's thread, once a save is whole; never again once this has gone.
    Notice(std::filesystem::path directory, std::function<void()> told);
    ~Notice();
    Notice(const Notice&) = delete;
    Notice& operator=(const Notice&) = delete;

private:
    struct State;
    std::shared_ptr<State> state_;
};

}  // namespace mstudio
