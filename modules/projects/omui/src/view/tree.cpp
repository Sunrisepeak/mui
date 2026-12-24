// The node tree: creating nodes from elements, reconciling regions by key,
// structural ids (S-8) and paths, removal with exit transitions (S-4).
module omui.view;

import std;
import omui.core;
import mlibs.layout;
import :impl;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::error;
using mlibs::log::warn;
}

namespace omui {

namespace {

Size measure_trampoline(void* context, mlibs::layout::NodeId lnode, std::optional<float> width, std::optional<float> height,
                        mlibs::layout::Available aw, mlibs::layout::Available ah) {
    auto* impl = static_cast<Runtime::Impl*>(context);
    NodeId id = impl->by_layout[lnode];
    Node& n = impl->at(id);
    MeasureContext m{impl->self, id};
    auto use = impl->use_theme(id);
    return n.type->measure(n.instance, m, width, height, aw, ah);
}

float baseline_trampoline(void* context, mlibs::layout::NodeId lnode, Size content) {
    auto* impl = static_cast<Runtime::Impl*>(context);
    NodeId id = impl->by_layout[lnode];
    Node& n = impl->at(id);
    MeasureContext m{impl->self, id};
    auto use = impl->use_theme(id);
    return n.type->baseline(n.instance, m, content);
}

const ComponentType& type_of(const Element& e) { return e.type ? *e.type : box_type(); }

std::string key_of(const Element& e) { return e.key.empty() ? e.id : e.key; }

}  // namespace

NodeId Runtime::Impl::create(Element& e, NodeId parent) {
    const ComponentType& type = type_of(e);
    Node n;
    n.type = &type;
    n.instance = type.create_in ? type.create_in(type.context) : type.create();
    n.parent = parent;
    n.scope = alive(parent) ? at(parent).scope : 0;  // its parent's theme scope, until its own theme_scope says otherwise
    n.where = e.where;
    n.built_at = intern_built_at(e.built_at);
    if (!e.id.empty()) {
        if (e.generated_id ? !spec::valid_segment(e.id) : !spec::valid_explicit_segment(e.id))
            warn("invalid explicit id '{}' (spec S-8: 1-128 of [A-Za-z0-9_.-]); at {}:{}", e.id, e.where.file_name(),
                    e.where.line());
        n.segment = e.id;
        n.explicit_id = true;
    }
    n.key = key_of(e);
    n.layout = layout.create();
    if (free_indices.empty()) {
        n.index = static_cast<std::uint32_t>(by_index.size());
        by_index.emplace_back();
    } else {
        n.index = free_indices.back();
        free_indices.pop_back();
    }
    n.handlers = std::move(e.handlers);
    n.shows = std::move(e.shows);
    n.places = std::move(e.places);
    n.written = std::move(e.written);
    note_gamepads(type, n.handlers);
    for (auto& [k, t] : e.transitions) n.transitions[k] = t;
    if (e.configure) e.configure(n.instance);

    const std::uint32_t index = n.index;
    const mlibs::layout::NodeId lnode = n.layout;
    NodeId id = nodes.insert(std::move(n));
    by_index[index] = id;
    if (by_layout.size() <= lnode) by_layout.resize(lnode + 1);
    by_layout[lnode] = id;

    if (type.measure) layout.set_measure(lnode, &measure_trampoline, this, type.baseline ? &baseline_trampoline : nullptr);
    // Overlays in the order they opened, the window's own above all of them.
    if (type.overlay)
        overlays.insert(windows_own(id) ? overlays.end() : std::ranges::find_if(overlays, [this](NodeId other) { return windows_own(other); }), id);
    if (type.laid_out) watchers.push_back(id);
    if (type.mount) {
        auto use = use_theme(id);
        type.mount(at(id).instance, self, id);
    }

    for (auto& [name, source] : e.props) {
        at(id).element_props.push_back(name);
        set_source(id, name, source);
    }
    sync_style(id);
    apply_rules(id);

    std::vector<ChildSlot> slots = reconcile(id, {}, e.children);
    at(id).slots = std::move(slots);
    if (type.compose) {
        // The component's own children: a region whose builder asks the component.
        auto rs = std::make_shared<RegionState>();
        rs->parent = id;
        rs->region = std::make_shared<Region>(Region{[this, id] {
            Node& n = at(id);
            auto use = use_theme(id);
            return n.type->compose(n.instance);
        }});
        run_region(rs);
        at(id).composed = rs;
        at(id).slots.push_back({{}, rs});
    }
    flatten(id);
    if (at(id).transitions.contains("enter")) enter(id);
    else fresh.push_back(id);
    touch(dirty_tree | dirty_layout | dirty_paint);
    return id;
}

void Runtime::Impl::destroy_slot(ChildSlot& slot) {
    if (slot.region) {
        slot.region->watch.dispose();
        for (ChildSlot& s : slot.region->slots) destroy_slot(s);
        slot.region->slots.clear();
        slot.region->dirty = false;
    } else {
        destroy(slot.node);
    }
}

void Runtime::Impl::destroy(NodeId id) {
    if (!alive(id)) return;
    Node& n = at(id);
    n.bindings.clear();  // no binding fires for a node being destroyed
    std::vector<ChildSlot> slots = std::move(n.slots);
    for (ChildSlot& s : slots) destroy_slot(s);
    // Children still playing their exit transition go with their parent.
    std::vector<NodeId> exiting;
    for (NodeId r : removing)
        if (alive(r) && at(r).parent == id) exiting.push_back(r);
    for (NodeId r : exiting) destroy(r);

    Node& m = at(id);
    if (m.type->destroy) m.type->destroy(m.instance);
    if (pointed_by == id) pointed_out.clear(), pointed_by = {};  // what it pointed out goes with it
    std::erase(action_followers, id);
    std::erase(presence_followers, id);
    for (auto& c : m.channels)
        if (anims.valid(c)) anims.remove(c);
    for (Node::PropAnimation& a : m.prop_animations)
        for (std::uint8_t i = 0; i < a.lanes; ++i)
            if (anims.valid(a.channels[i])) anims.remove(a.channels[i]);
    layout.destroy(m.layout);
    by_layout[m.layout] = {};
    by_index[m.index] = {};
    free_indices.push_back(m.index);
    forget(id);
    std::erase(animating, id);
    std::erase(removing, id);
    std::erase(fresh, id);
    std::erase(overlays, id);
    std::erase(watchers, id);
    std::erase_if(runtime_handlers, [&](const RuntimeHandler& h) { return h.node == id; });
    nodes.erase(id);
    paths_dirty = true;
    touch(dirty_tree | dirty_layout | dirty_paint);
}

void Runtime::Impl::forget(NodeId id) {
    const auto forgotten = [&](ParticipantInput& in) {
        if (in.focus == id) in.focus = {};
        if (in.capture == id) in.capture = {};
        if (in.pressed == id) in.pressed = {};
        for (ParticipantInput::Finger& other : in.fingers) {
            if (other.capture == id) other.capture = {};
            if (other.pressed == id) other.pressed = {};
        }
        if (in.text_input_node == id) {
            in.text_input_node = {};
            in.text_input.reset();
        }
        std::erase(in.hover_chain, id);
    };
    forgotten(system_input);
    for (const auto& one : others) forgotten(*one);
}

// Nobody's keys are in what leaves: it, or anything in it (a dialog's button).
void Runtime::Impl::unfocus(NodeId id) {
    const auto leaves = [&](ParticipantInput& in) {
        if (alive(in.focus) && contains(id, in.focus)) in.focus = {};
    };
    leaves(system_input);
    for (const auto& one : others) leaves(*one);
}

bool Runtime::Impl::leaving(NodeId id) const {
    for (; alive(id); id = at(id).parent)
        if (at(id).state.removing) return true;
    return false;
}

std::vector<ChildSlot> Runtime::Impl::reconcile(NodeId parent, std::vector<ChildSlot> old, std::vector<Element>& elements) {
    std::vector<ChildSlot> out;
    out.reserve(elements.size());
    std::vector<bool> used(old.size(), false);
    // Keys are copied: creating nodes below may move the node storage.
    std::unordered_map<std::string, std::size_t> keyed;
    for (std::size_t i = 0; i < old.size(); ++i)
        if (old[i].node && alive(old[i].node) && !at(old[i].node).key.empty()) keyed.emplace(at(old[i].node).key, i);

    for (Element& e : elements) {
        if (e.region) {
            std::size_t j = 0;
            while (j < old.size() && (used[j] || !old[j].region)) ++j;
            std::shared_ptr<RegionState> rs;
            if (j < old.size()) {
                used[j] = true;
                rs = old[j].region;
                rs->region = e.region;
            } else {
                rs = std::make_shared<RegionState>();
                rs->parent = parent;
                rs->region = e.region;
            }
            run_region(rs);
            out.push_back({{}, std::move(rs)});
            continue;
        }
        if (e.kept) {
            // A row that did not change: its node as it is; or, where this region has none of that key
            // (the same view mounted a second time), the element made after all.
            if (auto it = keyed.find(e.key); it != keyed.end() && !used[it->second]) {
                used[it->second] = true;
                out.push_back({old[it->second].node, {}});
                continue;
            }
            Element whole = e.kept();
            e = std::move(whole);
        }
        const ComponentType& type = type_of(e);
        const std::string key = key_of(e);
        std::optional<std::size_t> match;
        if (!key.empty()) {
            if (auto it = keyed.find(key); it != keyed.end() && !used[it->second] && at(old[it->second].node).type == &type)
                match = it->second;
        } else {
            for (std::size_t j = 0; j < old.size(); ++j)
                if (!used[j] && old[j].node && alive(old[j].node) && at(old[j].node).key.empty() &&
                    at(old[j].node).type == &type) {
                    match = j;
                    break;
                }
        }
        if (match) {
            used[*match] = true;
            update_from(old[*match].node, e);
            out.push_back({old[*match].node, {}});
        } else {
            out.push_back({create(e, parent), {}});
        }
    }
    for (std::size_t j = 0; j < old.size(); ++j) {
        if (used[j]) continue;
        if (old[j].node) start_removal(old[j].node);
        else destroy_slot(old[j]);
    }
    return out;
}

// A region made again before what it was made of last is in the tree: the later replaces the earlier, which nobody saw. An
// element the later says is as it was (`kept`) and the earlier had made anew is not in the tree as it says: made.
void Runtime::Impl::replace_pending(RegionState& rs, std::vector<Element> made) {
    if (rs.dirty && !rs.pending.empty()) {
        std::unordered_set<std::string> anew;
        for (const Element& earlier : rs.pending)
            if (!earlier.kept && !earlier.region) anew.insert(key_of(earlier));
        for (Element& later : made)
            if (later.kept && anew.contains(later.key)) {
                Element whole = later.kept();
                later = std::move(whole);
            }
    }
    rs.pending = std::move(made);
}

void Runtime::Impl::run_region(const std::shared_ptr<RegionState>& rs) {
    RegionState* raw = rs.get();
    std::weak_ptr<RegionState> weak = rs;
    raw->building = true;
    raw->watch = Watch([this, raw, weak] {
        replace_pending(*raw, raw->region->made());
        if (raw->building) return;
        if (!raw->dirty) {
            raw->dirty = true;
            dirty_regions.push_back(weak);
        }
    });
    raw->building = false;
    raw->dirty = false;
    std::vector<Element> pending = std::move(raw->pending);
    raw->pending.clear();
    raw->slots = reconcile(raw->parent, std::move(raw->slots), pending);
}

void Runtime::Impl::reconcile_region(RegionState& rs) {
    std::vector<Element> pending = std::move(rs.pending);
    rs.pending.clear();
    rs.dirty = false;
    rs.slots = reconcile(rs.parent, std::move(rs.slots), pending);
    flatten(rs.parent);
}

void Runtime::Impl::reconcile_regions() {
    for (int round = 0; round < 64 && !dirty_regions.empty(); ++round) {
        std::vector<std::weak_ptr<RegionState>> work;
        work.swap(dirty_regions);
        for (auto& w : work)
            if (auto rs = w.lock(); rs && rs->dirty && alive(rs->parent)) reconcile_region(*rs);
    }
    if (!dirty_regions.empty()) {
        error("regions kept rebuilding for 64 rounds: a region's builder writes what it reads");
        dirty_regions.clear();
    }
}

void Runtime::Impl::update_from(NodeId id, Element& e) {
    Node& n = at(id);
    if (n.explicit_id != !e.id.empty() || (n.explicit_id && n.segment != e.id)) {
        n.explicit_id = !e.id.empty();
        if (n.explicit_id) n.segment = e.id;
        paths_dirty = true;
    }
    n.where = e.where;
    n.built_at = intern_built_at(e.built_at);  // an edit moves it
    n.handlers = std::move(e.handlers);
    n.shows = std::move(e.shows);
    n.places = std::move(e.places);
    n.written = std::move(e.written);
    note_gamepads(*n.type, n.handlers);
    n.transitions.clear();
    for (auto& [k, t] : e.transitions) n.transitions[k] = t;
    if (e.configure) {
        e.configure(n.instance);
        touch(dirty_paint | dirty_layout);
        layout.mark_dirty(n.layout);
    }

    std::vector<std::string> previous = std::move(n.element_props);
    n.element_props.clear();
    for (auto& [name, source] : e.props) {
        at(id).element_props.push_back(name);
        Node& cur = at(id);
        if (!source.reactive() && !cur.bindings.contains(name) && source.constant) {
            auto it = cur.props.find(name);
            if (it != cur.props.end() && it->second == *source.constant) continue;
        }
        set_source(id, name, source);
    }
    for (const std::string& name : previous)
        if (std::ranges::find(at(id).element_props, name) == at(id).element_props.end()) clear_prop(id, name);

    std::vector<ChildSlot> old = std::move(at(id).slots);
    std::shared_ptr<RegionState> composed = at(id).composed;
    if (composed) std::erase_if(old, [&](const ChildSlot& s) { return s.region == composed; });
    std::vector<ChildSlot> slots = reconcile(id, std::move(old), e.children);
    if (composed) slots.push_back({{}, composed});
    at(id).slots = std::move(slots);
    flatten(id);
}

void Runtime::Impl::flatten(NodeId id) {
    std::vector<NodeId> out;
    auto walk = [&](auto& self, const std::vector<ChildSlot>& slots) -> void {
        for (const ChildSlot& s : slots) {
            if (s.region) self(self, s.region->slots);
            else if (alive(s.node)) out.push_back(s.node);
        }
    };
    walk(walk, at(id).slots);
    for (NodeId r : removing)
        if (alive(r) && at(r).parent == id) out.push_back(r);
    Node& n = at(id);
    if (out != n.children) {
        // The same children in another order (rows swapped, a list sorted): their paths are what they were — unless
        // a structural segment counts its place (assign_segments sees that).
        const auto members = [](const std::vector<NodeId>& children) {
            std::vector<std::uint64_t> bits;
            bits.reserve(children.size());
            for (const NodeId c : children) bits.push_back(c.bits());
            std::ranges::sort(bits);
            return bits;
        };
        const bool joined_or_left = out.size() != n.children.size() || members(out) != members(n.children);
        n.children = std::move(out);
        layout.clear_children(n.layout);
        // Overlays are laid out from the root, wherever they are in the tree.
        const mlibs::layout::NodeId top = at(root).layout;
        for (NodeId c : n.children) layout.append(at(c).type->overlay ? top : n.layout, at(c).layout);
        if (id == root)
            for (NodeId o : overlays)
                if (alive(o) && o != id) layout.append(top, at(o).layout);
        assign_segments(id, joined_or_left);
        touch(dirty_tree | dirty_layout | dirty_paint);
    }
}

void Runtime::Impl::assign_segments(NodeId parent, bool joined_or_left) {
    std::unordered_map<std::string_view, std::size_t> count;
    std::unordered_set<std::string_view> explicit_ids;
    for (NodeId c : at(parent).children) {
        Node& child = at(c);
        if (child.state.removing) continue;
        std::size_t i = count[child.type->name]++;
        if (child.explicit_id) {
            if (!explicit_ids.insert(child.segment).second)
                warn("two siblings have the id '{}' (spec S-8: ids are unique among siblings); at {}:{}", child.segment,
                        child.where.file_name(), child.where.line());
            continue;
        }
        std::string s = spec::structural_segment(child.type->name, i);
        if (s != child.segment) {
            child.segment = std::move(s);
            paths_dirty = true;
        }
    }
    if (joined_or_left) paths_dirty = true;
}

void Runtime::Impl::rebuild_paths() {
    if (!paths_dirty) return;
    path_index.clear();
    auto walk = [&](auto& self, NodeId id, const std::string& prefix) -> void {
        for (NodeId c : at(id).children) {
            const Node& child = at(c);
            if (child.state.removing) continue;
            std::string p = prefix.empty() ? child.segment : std::format("{}/{}", prefix, child.segment);
            path_index.try_emplace(p, c);
            self(self, c, p);
        }
    };
    walk(walk, root, std::string{});
    paths_dirty = false;
}

void Runtime::Impl::enter(NodeId id) {
    Node& n = at(id);
    const float target = n.visual[Field::opacity];
    n.visual[Field::opacity] = 0;
    n.shown = true;  // the entrance itself animates
    animate_field(id, "enter", Field::opacity, target);
}

void Runtime::Impl::start_removal(NodeId id) {
    if (!alive(id)) return;
    Node& n = at(id);
    auto exit = n.transitions.find("exit");
    // Its exit slot's motion (universal motion, D-93): it leaves as the motion draws it, then goes.
    // A design step being shown (present_design) takes what it removes out by its motion too, though nothing moved it
    // before: the last frame's drawing of it is what leaves.
    const bool presenting = clock.now().count() < design_until;
    const bool by_motion = n.shown && (n.drawn || presenting) && !reduce_motion && motion_now() != MotionLevel::off && slot_motion(id, 2);
    if ((exit == n.transitions.end() && !by_motion) || !n.shown || reduce_motion) {
        destroy(id);
        return;
    }
    // Out of the flow at its last place, fading out; queries see it as
    // removing (S-4) and actions on it are refused.
    n.state.removing = true;
    n.bindings.clear();
    mlibs::layout::Style s = layout.style(n.layout);
    s.position = mlibs::layout::Position::absolute;
    s.left = mlibs::layout::pt(n.frame.x);
    s.top = mlibs::layout::pt(n.frame.y);
    s.width = mlibs::layout::pt(n.frame.width);
    s.height = mlibs::layout::pt(n.frame.height);
    s.right = s.bottom = mlibs::layout::Length::automatic();
    s.margin = {};
    layout.set_style(n.layout, s);
    removing.push_back(id);
    if (by_motion) at(id).exiting = true;
    else animate_field(id, "exit", Field::opacity, 0);
    unfocus(id);
    paths_dirty = true;
    touch(dirty_tree | dirty_layout | dirty_paint);
}

// One that was removed has done its leaving, or is gone already: the next frame takes it out of the tree.
bool Runtime::Impl::has_left(NodeId id) const {
    if (!alive(id)) return true;
    const Node& n = at(id);
    return n.exiting ? n.exit_begun && !n.morph : (n.moving & (1u << static_cast<unsigned>(Field::opacity))) == 0;
}

void Runtime::Impl::finish_removals() {
    std::vector<NodeId> done;
    for (NodeId r : removing)
        if (has_left(r)) done.push_back(r);
    for (NodeId r : done) {
        if (!alive(r)) {
            std::erase(removing, r);
            continue;
        }
        NodeId parent = at(r).parent;
        destroy(r);
        if (alive(parent)) flatten(parent);
    }
}

}  // namespace omui
