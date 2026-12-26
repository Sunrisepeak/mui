module mstudio.project;

import std;
import mcpplibs.os;
import :notice;

namespace mstudio {

namespace {

using namespace std::chrono_literals;
namespace fs = std::filesystem;

constexpr std::size_t most = 1024;  // the names watched at most: a project's, not a whole disk's
constexpr auto        whole = 3ms;  // nothing written for so long: the save is whole (a program writes a file in several steps)

// What a project's domains and plugins are read from: its declared data and its scripts, and the directories they are
// made in. Hidden directories are the workbench's own; those of tools and packages hold no source of a project.
std::set<fs::path> names_in(const fs::path& directory) {
    std::set<fs::path> out{directory};
    std::error_code error;
    const fs::path root = mcpplibs::os::fs::extended(directory);
    for (auto entry = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, error); !error && entry != fs::recursive_directory_iterator() && out.size() < most;
         entry.increment(error)) {
        const std::string name = mcpplibs::os::fs::utf8(entry->path().filename());
        std::error_code unread;
        if (entry->is_directory(unread)) {
            if (name.starts_with('.') || name == "node_modules" || name == "target") entry.disable_recursion_pending();
            else out.insert(directory / entry->path().lexically_relative(root));
        } else if (name.contains(".xdef.") || name.ends_with(".ts")) {
            out.insert(directory / entry->path().lexically_relative(root));
        }
    }
    return out;
}

}  // namespace

struct Notice::State {
    std::mutex            mutex;
    std::function<void()> told;  // none: the notice has gone
    [[nodiscard]] bool gone() {
        const std::scoped_lock lock(mutex);
        return !told;
    }
};

Notice::Notice(fs::path directory, std::function<void()> told) : state_(std::make_shared<State>()) {
    state_->told = std::move(told);
    auto watcher = mcpplibs::os::fs::watcher::open();
    if (!watcher || !watcher->notified()) return;
    // The thread keeps what it uses and ends by itself, a quarter of a second after the notice has gone at most: closing
    // a window does not wait for it.
    std::thread([state = state_, directory = std::move(directory), watcher = std::move(*watcher)] mutable {
        std::set<fs::path> held;
        const auto hold = [&] {
            std::set<fs::path> now = names_in(directory);
            for (const fs::path& name : now)
                if (!held.contains(name)) (void)watcher.add(name);
            for (const fs::path& name : held)
                if (!now.contains(name)) watcher.remove(name);
            held = std::move(now);
        };
        hold();
        while (!state->gone()) {
            if (watcher.changed(250ms).empty()) continue;
            for (const auto until = std::chrono::steady_clock::now() + 50ms; std::chrono::steady_clock::now() < until && !watcher.changed(whole).empty();) {}
            hold();
            const std::scoped_lock lock(state->mutex);
            if (state->told) state->told();
        }
    }).detach();
}

Notice::~Notice() {
    const std::scoped_lock lock(state_->mutex);
    state_->told = nullptr;
}

}  // namespace mstudio
