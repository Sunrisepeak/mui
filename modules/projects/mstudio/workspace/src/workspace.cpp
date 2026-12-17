module mstudio.workspace;

import std;
import mstudio.designer;
import hanim.studio;

namespace mstudio::workspace {

struct Design::Impl {
    std::filesystem::path          ui_dir, animation_dir;
    designer::ViewSources          ui;
    hanim::studio::DocumentSources animation;
    mlibs::agent::Workspace        workspace;
    explicit Impl(const std::filesystem::path& root) : ui_dir(root / "ui"), animation_dir(root / "animation"), ui(ui_dir), animation(animation_dir) {
        std::error_code error;
        std::filesystem::create_directories(ui_dir, error);
        std::filesystem::create_directories(animation_dir, error);
        (void)workspace.mount("ui", ui);
        (void)workspace.mount("animation", animation);
    }
};

Design::Design(const std::filesystem::path& root) : impl_(std::make_unique<Impl>(root)) {}
Design::~Design() = default;

std::map<std::string, std::string> Design::texts() { return impl_->workspace.texts(); }
std::expected<std::string, std::string> Design::apply(const std::map<std::string, std::string>& texts, Reason reason) { return impl_->workspace.apply(texts, reason); }
std::string Design::state() { return impl_->workspace.state(); }
const std::filesystem::path& Design::ui_directory() const noexcept { return impl_->ui_dir; }
const std::filesystem::path& Design::animation_directory() const noexcept { return impl_->animation_dir; }

}  // namespace mstudio::workspace
