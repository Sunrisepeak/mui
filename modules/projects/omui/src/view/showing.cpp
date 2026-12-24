// omui.view's showing of a design's changes (LD3, D-480, D-485). The application is at its newest version at once; the
// picture follows place by place. A change followed (follow_design) is held by each node's own motion clock as it was
// on screen (motion.cpp), listed (omui.view:unshown) and released when its turn comes or it is needed.
module omui.view;

import std;
import omui.core;
import mrender.vector;
import hanim.visual;
import :impl;
import :unshown;

namespace omui {

void Runtime::follow_design(std::optional<Followed> by) {
    Impl& d = *impl_;
    // (What was named since the last frame is held at the next one, whoever's: two may change something between two.)
    if (by && !d.hold_armed && (!d.held_by || d.held_by->who != by->who || d.held_by->change != by->change)) d.named_places.clear();
    d.following = std::move(by);
}

void Runtime::name_unshown(std::span<const std::string> places, std::string_view words, std::uint32_t step) {
    if (!impl_->held_by) return;
    for (const std::string& place : places) impl_->named_places[place] = {*impl_->held_by, std::string(words), step};
}

void Runtime::changed_one(std::optional<OnePlace> place) {
    if (place) place->at = now().count();
    impl_->changed_one = std::move(place);
}

std::optional<Runtime::OnePlace> Runtime::take_changed_one() {
    auto last = std::exchange(impl_->changed_one, std::nullopt);
    return last && last->at == now().count() ? last : std::nullopt;
}

std::vector<Runtime::ShownPlace> Runtime::take_shown_places() {
    const auto all = std::exchange(impl_->shown_places, {});
    return {all.begin(), all.end()};
}

Runtime::Waiting Runtime::unshown() const { return {impl_->unshown.waiting(), impl_->unshown.since()}; }

void Runtime::show_newest() {
    Impl& d = *impl_;
    d.unshown.newest(d.now().count());
    d.touch(dirty_paint);
}

const mrender::DisplayList& Runtime::complete_list() const noexcept {
    return impl_->held_places.empty() || impl_->complete.size() == 0 ? impl_->live_list() : impl_->complete;
}

// Where the person sees each held place: its frame in the picture, held, moving or arrived. What is leaving may be
// drawn without one: it stays where it was.
void Runtime::Impl::find_drawn() {
    std::map<std::uint32_t, HeldPlace*> by_marker;
    for (auto& [path, held] : held_places) {
        if (!alive(held.node)) continue;
        if (!at(held.node).exiting) held.drawn = {};
        by_marker[static_cast<std::uint32_t>(at(held.node).index)] = &held;
    }
    std::vector<Affine> transforms{Affine{}};
    for (const mrender::Command& command : list.commands()) {
        if (const auto* push = std::get_if<mrender::PushTransform>(&command)) transforms.push_back(transforms.back() * push->transform);
        else if (std::holds_alternative<mrender::PopTransform>(command)) {
            if (transforms.size() > 1) transforms.pop_back();
        } else if (const auto* frame = std::get_if<mrender::NodeFrame>(&command); frame && frame->opacity > 0) {
            if (const auto held = by_marker.find(frame->node); held != by_marker.end()) held->second->drawn = transforms.back().map(frame->rect);
        }
    }
}

// Places of which one, shown alone, would lie over another are one layout: what is added, removed or moved and whose
// place then and now cross another's now and then, or is in it.
void Runtime::Impl::show_together() {
    struct Placed {
        std::string_view path;
        Rect was, now;
        std::size_t root;
    };
    std::vector<Placed> placed;
    for (const auto& [path, held] : held_places) {
        if (held.kind == ChangeKind::words || held.kind == ChangeKind::looks || !alive(held.node) || !unshown.waits(path)) continue;
        placed.push_back({path, held.kind == ChangeKind::added ? Rect{} : held.was,
                          held.kind == ChangeKind::removed ? Rect{} : at(held.node).screen, placed.size()});
    }
    const auto root = [&](std::size_t of) {
        while (placed[of].root != of) of = placed[of].root = placed[placed[of].root].root;
        return of;
    };
    const auto cross = [](Rect a, Rect b) {
        return std::min(a.x + a.width, b.x + b.width) - std::max(a.x, b.x) > 0.5f &&
               std::min(a.y + a.height, b.y + b.height) - std::max(a.y, b.y) > 0.5f;
    };
    const auto in = [](std::string_view inner, std::string_view outer) {
        return inner.size() > outer.size() && inner.starts_with(outer) && inner[outer.size()] == '/';
    };
    for (std::size_t i = 0; i < placed.size(); ++i)
        for (std::size_t j = i + 1; j < placed.size(); ++j)
            if (in(placed[i].path, placed[j].path) || in(placed[j].path, placed[i].path) || cross(placed[i].was, placed[j].now) ||
                cross(placed[i].now, placed[j].was))
                placed[root(i)].root = root(j);
    std::map<std::size_t, std::vector<std::string>> groups;
    for (std::size_t i = 0; i < placed.size(); ++i) groups[root(i)].emplace_back(placed[i].path);
    for (const auto& [at_root, places] : groups)
        if (places.size() > 1) unshown.together(places);
}

void Runtime::Impl::need_at(Point window, Need how) {
    std::string_view deepest;
    for (const auto& [path, held] : held_places)
        if (unshown.waits(path) && (held.drawn.contains(window) || (alive(held.node) && at(held.node).screen.contains(window))) &&
            std::ranges::count(path, '/') >= std::ranges::count(deepest, '/'))
            deepest = path;
    if (deepest.empty()) return;
    unshown.needed(std::string(deepest), how, now().count());
    // Pressed where something was that is gone: the act is not carried out (held_at), and its change says why.
    if (how == Need::pressed)
        if (const auto held = held_places.find(deepest); held != held_places.end() && held->second.kind == ChangeKind::removed)
            self.note({.actor = held->second.who, .text = held->second.words, .node = std::string(deepest)});
    if (how == Need::pressed) release_due(now().count());  // there within its 0.2 s of the press, not of the next frame
}

std::optional<NodeId> Runtime::Impl::held_at(Point window) const {
    std::optional<NodeId> found;
    std::ptrdiff_t depth = -1;
    for (const auto& [path, held] : held_places) {
        if (!alive(held.node)) continue;
        const Node& n = at(held.node);
        if (!n.morph || !held.drawn.contains(window) || held.drawn == n.screen) continue;
        if (const auto here = std::ranges::count(path, '/'); here > depth) depth = here, found = n.exiting ? NodeId{} : held.node;
    }
    return found;
}

void Runtime::Impl::advance_showing() {
    holding = std::exchange(hold_armed, false);
    if (held_places.empty() && unshown.empty()) return;
    const double t = now().count();
    std::erase_if(held_places, [&](const auto& entry) {
        const auto& [path, held] = entry;
        if (!alive(held.node)) {
            unshown.drop(path);
            return true;
        }
        return !at(held.node).morph && !unshown.waits(path);
    });
    // What the person needs: under their pointer, or with their keys' focus.
    if (!unshown.empty()) {
        if (system_input.pointer_inside) need_at(system_input.pointer, system_input.held ? Need::pressed : Need::pointed);
        if (alive(system_input.focus) && system_input.focus_visible) unshown.needed(self.path(system_input.focus), Need::pointed, t);
    }
    release_due(t);
}

std::optional<Point> Runtime::Impl::press_shift(Point window) const {
    const std::optional<NodeId> drawn = held_at(window);
    if (!drawn || !alive(*drawn)) return std::nullopt;
    for (const auto& [path, held] : held_places)
        if (held.node == *drawn) {
            const Rect there = at(held.node).screen;
            const Point to{std::clamp(window.x + there.x - held.drawn.x, there.x, std::max(there.x, there.x + there.width - 0.5f)),
                           std::clamp(window.y + there.y - held.drawn.y, there.y, std::max(there.y, there.y + there.height - 0.5f))};
            return Point{to.x - window.x, to.y - window.y};
        }
    return std::nullopt;
}

// What is shown together goes out from its first place, where its maker's hand is: each begins the later the farther it is
// (D-481). Places that move or make room are one movement, and what is needed at once waits for nothing.
std::vector<double> Runtime::Impl::one_after_another(const ShowNow& show) const {
    constexpr double most = 0.3, long_enough = 0.8;  // seconds
    std::vector<double> out(show.places.size());
    if (out.size() < 2 || show.length < long_enough) return out;
    std::vector<Point> middles;
    for (const std::string& place : show.places) {
        const auto found = held_places.find(place);
        if (found == held_places.end() || !alive(found->second.node)) return out;
        if (found->second.kind == ChangeKind::moved || found->second.kind == ChangeKind::removed) return out;
        middles.push_back(at(found->second.node).screen.center());
    }
    const auto away = [](Point one, Point other) {
        const double across = one.x - other.x, down = one.y - other.y;
        return std::sqrt(across * across + down * down);
    };
    double farthest = 0;
    for (std::size_t index = 0; index < out.size(); ++index)
        farthest = std::max(farthest, out[index] = away(middles[index], middles[0]));
    if (farthest > 0)
        for (double& each : out) each *= most / farthest;
    return out;
}

void Runtime::Impl::release_due(double t) {
    for (const ShowNow& show : unshown.tick(t)) {
        bool said = false;
        const std::vector<double> after = one_after_another(show);
        for (std::size_t index = 0; index < show.places.size(); ++index) {
            const std::string& place = show.places[index];
            const auto found = held_places.find(place);
            if (found == held_places.end() || !alive(found->second.node)) continue;
            Node& n = at(found->second.node);
            if (!n.morph || !n.clock.held || !n.clock.paused) continue;
            const double whole = n.morph->end() - n.morph->start();
            // Never slower than it is made to be seen; faster where its turn is shorter.
            n.clock = {.at = t + after[index], .at_local = n.morph->start(), .rate = show.length > 0 ? std::max(1.0, whole / (show.length - after[index])) : 1000.0,
                       .paused = false, .held = false};
            const HeldPlace& held = found->second;
            shown_places.push_back({.who = held.who, .place = place, .made = held.made, .began = n.clock.at, .ended = n.clock.at + whole / n.clock.rate});
            if (shown_places.size() > 1024) shown_places.pop_front();
            if (!said && !found->second.words.empty() && found->second.who.starts_with("agent"))
                self.note({.actor = found->second.who, .text = found->second.words, .node = place}), said = true;
        }
        touch(dirty_paint);
    }
}

}  // namespace omui
