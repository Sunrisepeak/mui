// omui.film (feature `film`) — a film drawn by a cut (hanim.timeline): the one way a design's film, a film of a replay
// and a film of recorded work are drawn, and the one caption over them. A window without a screen is brought to each
// moment of the cut in turn; its frame is what the cut's camera has of that window then. It takes a window as a
// template, so it names no host: a library draws a film with it and a program brings the window.
export module omui.film;

import std;
import omui.core;
import omui.view;
import hanim.timeline;
import mrender.raster;

export namespace omui {

// What a film's words look like, the whole window's size: at the foot of the picture, kept clear of its edges, two lines
// at most (a step's raw words, a property's JSON, are longer than the window is wide), on a dark glass over anything.
// `level` is how much they are there (a Moment's words_level), the box's opacity; no words: no box.
[[nodiscard]] Element film_caption(Size window, std::string words, double level = 1);

// A cut drawn frame by frame, each asked for in order: `step` brings the window to the frame's moment, and the picture
// is what the cut's camera has of it, what the slot `fixed` holds (a caption) drawn over as it is.
//
// `window` is a window without a screen: Headless, a twin (omui.player's), or what forwards to one — its runtime's
// size, its pixels() and its framed(rect, fixed). The cut's `width` and `height` are the units its camera is in: the
// window's. Frames at `fps` a second, every one that begins before the cut ends; frame k is at k / fps, and
// `step(moment, k / fps)` answers std::expected<void, std::string>.
template <class Window, class Step>
class CutFrames {
public:
    CutFrames(Window& window, hanim::timeline::Timeline cut, int fps, std::string fixed, Step step)
        : window_(&window), cut_(std::move(cut)), fps_(std::max(1, fps)), fixed_(std::move(fixed)), step_(std::move(step)) {}

    [[nodiscard]] std::size_t count() const {
        const auto length = cut_.duration();
        return length <= 0 ? 0 : static_cast<std::size_t>((length * fps_ + mlibs::time::flicks_per_second - 1) / mlibs::time::flicks_per_second);
    }

    // Frame `index`: the next one, or the last again (its picture as it was; nothing is stepped). Good until the next
    // frame is asked for. Out of order, past the end, or what the step or the window said: why not.
    [[nodiscard]] std::expected<const mrender::raster::Surface*, std::string> frame(std::size_t index) {
        if (picture_ && index + 1 == next_) return picture_;
        if (index != next_ || index >= count())
            return std::unexpected(std::format("a film's frames are drawn in order: frame {} of {} asked, {} next", index, count(), next_));
        const mlibs::time::Flicks film = static_cast<mlibs::time::Flicks>(index) * mlibs::time::flicks_per_second / fps_;
        const hanim::timeline::Moment moment = hanim::timeline::moment_at(cut_, film);
        picture_ = nullptr;
        if (auto stepped = step_(moment, static_cast<double>(index) / fps_); !stepped) return std::unexpected(std::move(stepped.error()));
        const Size size = window_->runtime().size();
        const auto part = hanim::timeline::framed(moment, cut_.width, cut_.height);
        const float across = size.width / static_cast<float>(cut_.width), down = size.height / static_cast<float>(cut_.height);
        const Rect camera{static_cast<float>(part.x) * across, static_cast<float>(part.y) * down, static_cast<float>(part.width) * across,
                          static_cast<float>(part.height) * down};
        // The whole window (within a quarter of a pixel) is its picture as it stands.
        if (std::abs(camera.x) < 0.25f && std::abs(camera.y) < 0.25f && std::abs(camera.width - size.width) < 0.25f && std::abs(camera.height - size.height) < 0.25f) {
            picture_ = &window_->pixels();
        } else {
            auto close = window_->framed(camera, fixed_);
            if (!close) return std::unexpected(close.error().text());
            picture_ = *close;
        }
        ++next_;
        return picture_;
    }

private:
    Window*                         window_;
    hanim::timeline::Timeline       cut_;
    int                             fps_;
    std::string                     fixed_;
    Step                            step_;
    std::size_t                     next_ = 0;
    const mrender::raster::Surface* picture_ = nullptr;  // the last frame's
};

}  // namespace omui
