// omui::install_drawing (runtime.cppm): a file of its own, so a program that draws no pixels links none of it.
module omui.view;

import std;
import mlibs.image;
import mrender.vector;

namespace omui {

using mlibs::log::warn;

void install_drawing() {
    if (!mrender::installed_effects())
        if (auto installed = mrender::install_effects(); !installed) warn("the pixel effects: {}", installed.error().message);
    if (!morphs_installed())
        if (auto installed = install_morphs(); !installed) warn("the morphs: {}", installed.error().message);
    if (!mlibs::image::decoder())
        if (auto installed = mlibs::image::install(); !installed) warn("the picture reader: {}", installed.error().message);
}

}  // namespace omui
