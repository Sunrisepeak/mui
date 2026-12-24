module omui.ui.canvas;

import std;
import omui.core;
import hanim.core;

namespace omui::world {

Point Camera::to_screen(double wx, double wy, Size viewport) const noexcept {
    return {static_cast<float>((wx - x) * zoom + viewport.width * 0.5), static_cast<float>((wy - y) * zoom + viewport.height * 0.5)};
}

Rect Camera::to_screen(const WorldRect& r, Size viewport) const noexcept {
    // Camera-relative in double, then rounded to float once.
    const double l = (r.x - x) * zoom + viewport.width * 0.5, t = (r.y - y) * zoom + viewport.height * 0.5;
    return {static_cast<float>(l), static_cast<float>(t), static_cast<float>(r.width * zoom), static_cast<float>(r.height * zoom)};
}

std::array<double, 2> Camera::to_world(Point s, Size viewport) const noexcept {
    return {x + (s.x - viewport.width * 0.5) / zoom, y + (s.y - viewport.height * 0.5) / zoom};
}

WorldRect Camera::visible(Size viewport) const noexcept {
    const double w = viewport.width / zoom, h = viewport.height / zoom;
    return {x - w / 2, y - h / 2, w, h};
}

void Camera::zoom_at(Point screen, double factor, Size viewport, double min, double max) noexcept {
    const auto before = to_world(screen, viewport);
    zoom = std::clamp(zoom * factor, min, max);
    const auto after = to_world(screen, viewport);
    x += before[0] - after[0];
    y += before[1] - after[1];
}

void Camera::pan(Point delta) noexcept {
    x -= delta.x / zoom;
    y -= delta.y / zoom;
}

void Camera::wheel(const WheelEvent& turned, Point at, Size viewport, double min, double max) noexcept {
    if (turned.precise && !turned.mods.has(Modifier::ctrl) && !turned.mods.has(Modifier::meta)) return pan({-turned.delta.x, -turned.delta.y});
    zoom_at(at, std::exp(-static_cast<double>(turned.delta.y) * (turned.precise ? 0.01 : 0.0025)), viewport, min, max);
}

Camera Camera::fit(const WorldRect& r, Size viewport, const Insets& margin, double min, double max) noexcept {
    Camera c;
    if (r.empty()) return c;
    const double w = std::max(1.0, static_cast<double>(viewport.width) - margin.horizontal()), h = std::max(1.0, static_cast<double>(viewport.height) - margin.vertical());
    c.zoom = std::clamp(std::min(w / r.width, h / r.height), min, max);
    c.x = r.x + r.width / 2 + (margin.right - margin.left) / 2 / c.zoom;
    c.y = r.y + r.height / 2 + (margin.bottom - margin.top) / 2 / c.zoom;
    return c;
}

// ── a spring between views ───────────────────────────────────────────────

CameraMotion::CameraMotion(Camera from, Camera to, hanim::seconds start, hanim::SpringParams params, std::array<double, 3> velocity)
    : to_(to), start_(start) {
    const std::array<double, 3> a{from.x, from.y, std::log(std::max(from.zoom, 1e-12))};
    const std::array<double, 3> b{to.x, to.y, std::log(std::max(to.zoom, 1e-12))};
    // At rest when within a hundredth of a screen pixel: world units scale with the zoom.
    const double world = 0.01 / std::max(std::min(from.zoom, to.zoom), 1e-12);
    double settle = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const hanim::Rest rest = i < 2 ? hanim::Rest{world, world} : hanim::Rest{1e-4, 1e-4};
        lanes_[i] = hanim::Oscillator(a[i], velocity[i], b[i], params, rest);  // MOTION-OK: a camera's flight is navigation (the viewpoint through the world, seekable on the runtime's clock), not a change of what is drawn
        settle = std::max(settle, lanes_[i].settle_time());
    }
    end_ = start + hanim::seconds(settle);
}

Camera CameraMotion::at(hanim::seconds t) const {
    if (t >= end_) return to_;
    const double local = std::max(0.0, (t - start_).count());
    return {lanes_[0].position(local), lanes_[1].position(local), std::exp(lanes_[2].position(local))};
}

std::array<double, 3> CameraMotion::velocity(hanim::seconds t) const {
    if (t >= end_) return {};
    const double local = std::max(0.0, (t - start_).count());
    return {lanes_[0].velocity(local), lanes_[1].velocity(local), lanes_[2].velocity(local)};
}

// ── inertia ──────────────────────────────────────────────────────────────

Inertia::Inertia(Camera from, Point velocity, hanim::seconds start, double decay, double rest)
    : from_(from), velocity_(velocity), start_(start), decay_(decay) {
    const double speed = std::sqrt(static_cast<double>(velocity.x) * velocity.x + static_cast<double>(velocity.y) * velocity.y);
    // speed · e^(−decay · t) = rest
    end_ = start + hanim::seconds(speed > rest ? std::log(speed / rest) / decay : 0.0);
}

Camera Inertia::at(hanim::seconds t) const {
    const double local = std::clamp((t - start_).count(), 0.0, (end_ - start_).count());
    // ∫ v·e^(−kt) dt = v/k · (1 − e^(−kt)): screen pixels travelled.
    const double travelled = (1 - std::exp(-decay_ * local)) / decay_;
    Camera c = from_;
    c.pan({static_cast<float>(velocity_.x * travelled), static_cast<float>(velocity_.y * travelled)});
    return c;
}

}  // namespace omui::world
