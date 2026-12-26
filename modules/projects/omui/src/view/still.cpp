// omui.view's picture held still (RM2, D-482): what a person reviews does not move under their marks. The application and
// everybody at work in it go on; the window shows the drawing as it stood, and over it, live, the nodes named — the marks
// themselves, the window's bar. What reads the application (a capture, a position, the semantic tree) reads it as it is.
module omui.view;

import std;
import omui.core;
import mrender.vector;
import :impl;
import :unshown;

namespace omui {

namespace {

constexpr seconds settles_in{0.5};  // what is moving when the picture is to stand still arrives first, at most this long
constexpr seconds lets_go_in{0.3};  // from the picture to the application as it is by then

bool pushes(const mrender::Command& command) {
    return std::holds_alternative<mrender::PushTransform>(command) || std::holds_alternative<mrender::PushClipRect>(command) || std::holds_alternative<mrender::PushClipPath>(command) ||
           std::holds_alternative<mrender::PushLayer>(command);
}
bool pops(const mrender::Command& command) {
    return std::holds_alternative<mrender::PopTransform>(command) || std::holds_alternative<mrender::PopClip>(command) || std::holds_alternative<mrender::PopLayer>(command);
}

}  // namespace

void Runtime::hold_still(NodeId owner, std::vector<std::string> live, std::vector<std::string> hidden) {
    Impl& d = *impl_;
    if (!valid(owner)) return;
    d.still = std::make_unique<Impl::Still>();
    d.still->owner = owner;
    d.still->live.push_back({path(owner), owner});
    for (std::string& name : live) d.still->live.push_back({std::move(name), {}});
    for (std::string& name : hidden) d.still->hidden.push_back({std::move(name), {}});
    d.find_named();
    d.still->asked = d.now();
    show_newest();  // what waited to be shown is of the picture
}

void Runtime::let_go() {
    Impl& d = *impl_;
    if (!d.still) return;
    d.leave_still();
    if (d.still->held && !less_motion()) {
        d.fading.emplace();
        d.fading->push_transform(d.still->view);
        d.fading->append(d.still->picture);
        d.fading->pop_transform();
        d.fade_clip.reset();
        d.fade_start = now();
        d.fade_length = lets_go_in;
    }
    d.still.reset();
    d.touch(dirty_paint | dirty_semantics);
}

void Runtime::view_still(const Affine& view) {
    if (!impl_->still) return;
    impl_->still->view = view;
    impl_->touch(dirty_paint);
}

std::span<const StillPlace> Runtime::still() const noexcept {
    const Impl& d = *impl_;
    return d.still && d.still->held ? std::span<const StillPlace>(d.still->places) : std::span<const StillPlace>();
}

std::vector<DomainPlace> Runtime::places(NodeId node) const {
    if (!valid(node)) return {};
    const auto& told = impl_->at(node).places;
    return told ? told({*this, node}) : std::vector<DomainPlace>{};
}

std::vector<Rect> Runtime::written(NodeId node) const {
    if (!valid(node)) return {};
    const auto& told = impl_->at(node).written;
    return told ? told({*this, node}) : std::vector<Rect>{};
}

const mrender::DisplayList& Runtime::Impl::live_list() const noexcept { return still && still->shown ? still->under : list; }

// The list as the application draws it, back in its place: what the next frame moves from, and is made over.
void Runtime::Impl::leave_still() {
    if (!still || !still->shown) return;
    std::swap(list, still->under);
    history_range = still->history;
    still->shown = false;
}

// Whether a node is one of those named, or inside one; an overlay is where the node that opened it is.
bool Runtime::Impl::named_in(NodeId id, const std::vector<Still::Named>& names) const {
    return std::ranges::any_of(names, [&](const Still::Named& named) {
        for (NodeId up = id; alive(named.node) && alive(up); up = at(up).parent)
            if (up == named.node) return true;
        return false;
    });
}

void Runtime::Impl::find_named() {
    for (std::vector<Still::Named>* names : {&still->live, &still->hidden})
        for (Still::Named& named : *names) {
            if (alive(named.node)) continue;
            named.node = self.find(named.name);
            if (alive(named.node)) continue;
            for (const auto& [path, node] : path_index)
                if (path.size() > named.name.size() && path.ends_with(named.name) && path[path.size() - named.name.size() - 1] == '/') named.node = node;
        }
}

void Runtime::Impl::show_still() {
    if (!still) return;
    find_named();
    if (!still->held) {
        // At rest, or as it is once it had its time.
        if ((motions_moving() || !animating.empty() || !unshown.empty() || fading) && now() - still->asked < settles_in) return touch(dirty_paint);
        still->held = true;
        still->places.clear();
        const auto place = [&](this const auto& place, NodeId id, NodeId parent) -> void {
            if (!alive(id) || !displayed(id) || named_in(id, still->live) || named_in(id, still->hidden)) return;
            const Rect box = self.drawn_bounds(id);
            still->places.push_back({.node = id, .parent = parent, .path = self.path(id), .box = box, .seen = box.intersection(at(id).presented_visible.empty() ? Rect{} : at(id).presented_visible), .places = self.places(id)});
            for (const NodeId child : at(id).children)
                if (!at(child).type->overlay) place(child, id);
        };
        place(root, {});
        for (const NodeId id : overlays) place(id, alive(id) ? at(id).parent : NodeId{});
        still->picture.clear();
        copy(list, still->picture, false);
        touch(dirty_paint | dirty_semantics);  // (what looks at the picture is told with the next)
    }
    still->history = history_range;
    history_range = {};
    std::swap(list, still->under);
    list.clear();
    list.push_transform(still->view);
    list.append(still->picture);
    list.pop_transform();
    copy(still->under, list, true);
    still->shown = true;
}

// A drawing without the nodes shown live (and those hidden), or those alone, each within the transforms, clips and
// layers it is drawn in.
void Runtime::Impl::copy(const mrender::DisplayList& from, mrender::DisplayList& into, bool live) const {
    const auto commands = from.commands();
    std::vector<bool> apart(by_index.size()), hidden(by_index.size());
    const auto mark = [&](const std::vector<Still::Named>& names, std::vector<bool>& into_marks) {
        for (const Still::Named& named : names)
            if (alive(named.node)) into_marks[at(named.node).index] = true;
        for (const NodeId id : overlays)
            if (alive(id) && named_in(id, names)) into_marks[at(id).index] = true;
    };
    mark(still->live, apart), mark(still->hidden, hidden);
    std::vector<std::size_t> open;
    for (std::size_t i = 0; i < commands.size(); ++i) {
        const auto* begin = std::get_if<mrender::BeginNode>(&commands[i]);
        const bool named = begin && begin->node < apart.size() && (apart[begin->node] || hidden[begin->node]);
        if (named) {
            const std::size_t first = i;
            for (int depth = 1; depth > 0 && i + 1 < commands.size();) {
                ++i;
                if (std::holds_alternative<mrender::BeginNode>(commands[i])) ++depth;
                else if (std::holds_alternative<mrender::EndNode>(commands[i])) --depth;
            }
            if (!live || hidden[begin->node]) continue;
            for (const std::size_t each : open) into.append_command(commands[each]);
            for (std::size_t each = first; each <= i; ++each) into.append_command(commands[each]);
            for (const std::size_t each : std::views::reverse(open)) {
                if (std::holds_alternative<mrender::PushTransform>(commands[each])) into.pop_transform();
                else if (std::holds_alternative<mrender::PushLayer>(commands[each])) into.pop_layer();
                else into.pop_clip();
            }
            continue;
        }
        if (!live) into.append_command(commands[i]);
        else if (pushes(commands[i])) open.push_back(i);
        else if (pops(commands[i]) && !open.empty()) open.pop_back();
    }
}

}  // namespace omui
