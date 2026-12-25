// mstudio:workbench (workbench.cppm): the workbench's layout, plugins and settings, changed by its catalog. Where each
// participant points and what they have selected are the kernel's (meng.agent:presence).
module mstudio;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.documents;
import mlibs.json;
import mlibs.hash;
import mlibs.log;
import mcpplibs.os;

namespace mstudio {

namespace {
// A plugin's usage as JSON: what `workbench.plugin.list` and `describe` give.
std::string usage_json(const PluginUsage& usage) {
    return std::format(R"({{"calls":{},"failures":{},"seconds":{:.6f},"longest":{:.6f},"memory":{}}})", usage.calls, usage.failures, usage.seconds, usage.longest, usage.memory);
}
}  // namespace

using meng::agent::json_text;

namespace {
// A service plugin's program as JSON (`null`: it has none).
std::string service_json(const std::optional<ServiceNow>& service) {
    if (!service) return "null";
    return std::format(R"({{"state":{},"process":{},"ends":{},"last":{},"bounds":{{"memory":{},"processor":{},"network":{}}}}})", json_text(service_state_name(service->state)), service->process,
                       service->ends, service->last.empty() ? std::string("null") : json_text(service->last), json_text(service->bounds.memory), json_text(service->bounds.processor),
                       json_text(service->bounds.network));
}
}  // namespace

// ── arrange: the layout's tree, changed ──

namespace arrange {

std::optional<Side> parse_side(std::string_view text) noexcept {
    if (text == "tab") return Side::tab;
    if (text == "left") return Side::left;
    if (text == "right") return Side::right;
    if (text == "top") return Side::top;
    if (text == "bottom") return Side::bottom;
    return std::nullopt;
}

namespace {

// Where an area is: the node that holds it (the area itself, or the tab group it is a tab of), its parent and place.
struct Found {
    LayoutNode* node = nullptr;
    LayoutNode* parent = nullptr;  // none: the window's root
    std::size_t index = 0;         // in the parent
    std::optional<std::size_t> tab;
    Window* window = nullptr;
};

bool search(LayoutNode& node, LayoutNode* parent, std::size_t index, std::string_view id, Found& found) {
    if (node.kind == LayoutNode::Kind::area && node.area.id == id) {
        found.node = &node, found.parent = parent, found.index = index;
        return true;
    }
    if (node.kind == LayoutNode::Kind::tabs) {
        for (std::size_t tab = 0; tab < node.children.size(); ++tab)
            if (node.children[tab].area.id == id) {
                found.node = &node, found.parent = parent, found.index = index, found.tab = tab;
                return true;
            }
        return false;
    }
    for (std::size_t child = 0; child < node.children.size(); ++child)
        if (search(node.children[child], &node, child, id, found)) return true;
    return false;
}

std::optional<Found> find(Layout& layout, std::string_view id) {
    for (Window& window : layout.windows) {
        Found found;
        found.window = &window;
        if (search(window.root, nullptr, 0, id, found)) return found;
    }
    return std::nullopt;
}

// The splits an area stands in, from the window's root, each with the child it is within.
using Standing = std::vector<std::pair<LayoutNode*, std::size_t>>;
bool standing(LayoutNode& node, std::string_view id, Standing& out) {
    if (node.kind == LayoutNode::Kind::area) return node.area.id == id;
    if (node.kind == LayoutNode::Kind::tabs) return std::ranges::any_of(node.children, [&](const LayoutNode& tab) { return tab.area.id == id; });
    for (std::size_t child = 0; child < node.children.size(); ++child) {
        out.emplace_back(&node, child);
        if (standing(node.children[child], id, out)) return true;
        out.pop_back();
    }
    return false;
}

LayoutNode area_node(Area area) {
    LayoutNode node;
    node.kind = LayoutNode::Kind::area;
    node.area = std::move(area);
    return node;
}

}  // namespace

std::expected<void, std::string> place(Layout& layout, std::string_view beside, Area area, Side side, double share) {
    auto found = find(layout, beside);
    if (!found) return std::unexpected(std::format("no area `{}` is here (ask workbench.layout.get)", beside));
    LayoutNode& target = *found->node;
    if (side == Side::tab) {
        if (target.kind == LayoutNode::Kind::tabs) {
            target.children.push_back(area_node(std::move(area)));
            target.active = target.children.size() - 1;
        } else {
            LayoutNode tabs;
            tabs.kind = LayoutNode::Kind::tabs;
            tabs.children = {area_node(target.area), area_node(std::move(area))};
            tabs.active = 1;
            target = std::move(tabs);
        }
        return {};
    }
    const bool row = side == Side::left || side == Side::right;
    const bool before = side == Side::left || side == Side::top;
    if (found->parent && found->parent->kind == LayoutNode::Kind::split && found->parent->row == row) {
        LayoutNode& split = *found->parent;
        const std::size_t at = found->index;
        const double whole = split.sizes[at];
        split.sizes[at] = whole * (1 - share);
        const std::size_t place_at = before ? at : at + 1;
        split.children.insert(split.children.begin() + static_cast<std::ptrdiff_t>(place_at), area_node(std::move(area)));
        split.sizes.insert(split.sizes.begin() + static_cast<std::ptrdiff_t>(place_at), whole * share);
        return {};
    }
    LayoutNode split;
    split.kind = LayoutNode::Kind::split;
    split.row = row;
    split.sizes = before ? std::vector{share, 1 - share} : std::vector{1 - share, share};
    LayoutNode moved = std::move(target);
    split.children = before ? std::vector{area_node(std::move(area)), std::move(moved)} : std::vector{std::move(moved), area_node(std::move(area))};
    target = std::move(split);
    return {};
}

std::expected<Area, std::string> take(Layout& layout, std::string_view id) {
    auto found = find(layout, id);
    if (!found) return std::unexpected(std::format("no area `{}` is here (ask workbench.layout.get)", id));
    LayoutNode& node = *found->node;
    if (found->tab) {
        Area area = std::move(node.children[*found->tab].area);
        node.children.erase(node.children.begin() + static_cast<std::ptrdiff_t>(*found->tab));
        if (node.children.size() == 1) {
            Area last = std::move(node.children.front().area);
            node = area_node(std::move(last));
        } else if (node.active >= node.children.size() || node.active > *found->tab || node.active == *found->tab) {
            node.active = node.active > 0 && node.active >= *found->tab ? node.active - 1 : 0;
        }
        return area;
    }
    if (!found->parent) return std::unexpected(std::format("`{}` is its window's last area: switch it to another editor instead", id));
    Area area = std::move(node.area);
    LayoutNode& split = *found->parent;
    // Its room goes to the larger of those beside it — what is worked on, which gave it —, every other as large as it was.
    const std::size_t at = found->index, last = split.sizes.size() - 1;
    const std::size_t beside = at == 0 ? 1 : at == last || split.sizes[at - 1] >= split.sizes[at + 1] ? at - 1 : at + 1;
    split.sizes[beside] += split.sizes[at];
    split.children.erase(split.children.begin() + static_cast<std::ptrdiff_t>(found->index));
    split.sizes.erase(split.sizes.begin() + static_cast<std::ptrdiff_t>(found->index));
    if (split.children.size() == 1) {
        LayoutNode only = std::move(split.children.front());
        split = std::move(only);
    }
    return area;
}

std::expected<double, std::string> resize(Layout& layout, std::string_view area, std::string_view beside, double share) {
    const auto found = find(layout, area);
    if (!found) return std::unexpected(std::format("no area `{}` is here (ask workbench.layout.get)", area));
    Standing own;
    (void)standing(found->window->root, area, own);
    if (own.empty()) return std::unexpected(std::format("`{}` has its window to itself: nothing stands beside it", area));
    LayoutNode* split = own.back().first;
    std::size_t one = own.back().second, other = one + 1 < split->children.size() ? one + 1 : one - 1;
    if (!beside.empty()) {
        Standing theirs;
        if (!standing(found->window->root, beside, theirs)) return std::unexpected(std::format("no area `{}` is in the window of `{}` (ask workbench.layout.get)", beside, area));
        // Where the two part: the first split that has them in different children.
        std::size_t at = 0;
        while (at < own.size() && at < theirs.size() && own[at] == theirs[at]) ++at;
        if (at == own.size() || at == theirs.size()) return std::unexpected(std::format("`{}` and `{}` are tabs of one group: they have the same room", area, beside));
        split = own[at].first, one = own[at].second, other = theirs[at].second;
        if (one + 1 != other && other + 1 != one) return std::unexpected(std::format("`{}` and `{}` are not beside each other: name the area next to `{}`", area, beside, area));
    }
    constexpr double least = 0.05;
    const double given = std::clamp(share, least, 1 - least), both = split->sizes[one] + split->sizes[other];
    const auto even = [](double size) { return std::round(size * 1e4) / 1e4; };  // a share is read by people too
    split->sizes[one] = even(both * given);
    split->sizes[other] = even(both - split->sizes[one]);
    return given;
}

}  // namespace arrange

// ── some areas put back: what takes a change of theirs back, the other areas as they are ──

namespace {

using Ids = std::set<std::string, std::less<>>;

void gather(const LayoutNode& node, Ids& out) {
    if (node.kind == LayoutNode::Kind::area) return void(out.insert(node.area.id));
    for (const LayoutNode& child : node.children) gather(child, out);
}
Ids ids_under(const LayoutNode& node) {
    Ids out;
    gather(node, out);
    return out;
}

// A node's shape without these areas, as `take` would leave it (a split or a group of one is that one): no sizes, nothing
// an area shows.
std::string shape(const LayoutNode& node, const Ids& without) {
    if (node.kind == LayoutNode::Kind::area) return without.contains(node.area.id) ? std::string() : node.area.id;
    std::string parts;
    std::size_t count = 0;
    for (const LayoutNode& child : node.children)
        if (const std::string part = shape(child, without); !part.empty()) parts += (count++ ? "," : "") + part;
    if (count < 2) return parts;
    return std::format("{}({})", node.kind == LayoutNode::Kind::tabs ? 't' : node.row ? 'r' : 'c', parts);
}
// Where everything stands without them: the windows' shapes and the cards.
std::string arrangement(const Layout& layout, const Ids& without) {
    std::string out;
    for (const Window& window : layout.windows)
        if (const std::string root = shape(window.root, without); !root.empty()) out += std::format("{}={};", window.id, root);
    for (const Card& card : layout.canvas.cards)
        if (!without.contains(card.id)) out += "+" + card.id;
    return out;
}

const LayoutNode* holding(const LayoutNode& node, const Ids& leaves) {
    if (node.kind == LayoutNode::Kind::area) return nullptr;
    if (ids_under(node) == leaves) return &node;
    for (const LayoutNode& child : node.children)
        if (const LayoutNode* found = holding(child, leaves)) return found;
    return nullptr;
}
const LayoutNode* holding(const Layout& layout, const Ids& leaves) {
    for (const Window& window : layout.windows)
        if (const LayoutNode* found = holding(window.root, leaves)) return found;
    return nullptr;
}

const Area* area_in(const Layout& layout, std::string_view id) {
    for (const Area* each : areas_of(layout))
        if (each->id == id) return each;
    return nullptr;
}
const Card* card_in(const Layout& layout, std::string_view id) {
    const auto found = std::ranges::find(layout.canvas.cards, id, &Card::id);
    return found == layout.canvas.cards.end() ? nullptr : &*found;
}

// An area put back: what it is, `then`'s; how it is looked at, as it is now where it still shows the same.
Area put_back(const Area& then, const Area* now) {
    Area out = then;
    if (now && now->editor == then.editor && now->of == then.of && now->subject == then.subject) out.state = now->state;
    return out;
}

// The shares of a split the change gave its children — `from`'s and `was`'s differ — put back; the others as `node` has them.
void shares_back(LayoutNode& node, const LayoutNode& from, const Layout& was) {
    const LayoutNode* const left = holding(was, ids_under(from));
    const bool alike = left && left->kind == from.kind && left->sizes.size() == from.sizes.size() && node.sizes.size() == from.sizes.size();
    for (std::size_t child = 0; child < from.sizes.size() && child < node.sizes.size(); ++child)
        if (!alike || left->sizes[child] != from.sizes[child]) node.sizes[child] = from.sizes[child];
}

// Nothing else moved meanwhile: the layout `from` has, with what the change did not do as it is now.
void as_now(LayoutNode& node, const Layout& now, const Layout& was, const Ids& areas) {
    if (node.kind == LayoutNode::Kind::area) {
        const Area* const there = area_in(now, node.area.id);
        if (areas.contains(node.area.id)) node.area = put_back(node.area, there);
        else if (there) node.area = *there;
        return;
    }
    const LayoutNode from = node;
    for (LayoutNode& child : node.children) as_now(child, now, was, areas);
    const LayoutNode* const same = holding(now, ids_under(node));
    if (!same || same->kind != node.kind) return;
    if (node.kind == LayoutNode::Kind::tabs) node.active = same->active;
    else if (same->row == node.row && same->sizes.size() == node.sizes.size()) node.sizes = same->sizes, shares_back(node, from, was);
}
Layout whole_as(const Layout& now, const Layout& from, const Layout& was, const Ids& areas) {
    Layout out = from;
    for (Window& window : out.windows) {
        as_now(window.root, now, was, areas);
        const auto there = std::ranges::find(now.windows, window.id, &Window::id);
        if (there == now.windows.end()) continue;
        window.title = there->title;
        if (!there->maximized.empty() && ids_under(window.root).contains(there->maximized)) window.maximized = there->maximized;
    }
    for (Card& card : out.canvas.cards) {
        const Card* const there = card_in(now, card.id);
        if (!there) continue;
        if (!areas.contains(card.id)) card = *there;
        else if (there->editor == card.editor && there->of == card.of && there->subject == card.subject) card.state = there->state;
    }
    out.canvas.x = now.canvas.x, out.canvas.y = now.canvas.y, out.canvas.zoom = now.canvas.zoom;
    if (now.home == "canvas" || area_in(out, now.home)) out.home = now.home;
    return out;
}

// The lowest node that holds all of these.
LayoutNode* lowest(LayoutNode& node, const Ids& leaves) {
    const Ids held = ids_under(node);
    if (!std::ranges::includes(held, leaves)) return nullptr;
    if (node.kind == LayoutNode::Kind::split)
        for (LayoutNode& child : node.children)
            if (LayoutNode* found = lowest(child, leaves)) return found;
    return &node;
}

// An area that is nowhere in `out` put where it stood in `from`: in its group of tabs, else on the side of the areas it
// stood with, with the share it had.
void stand(Layout& out, const Layout& from, Area area, const Ids& areas) {
    const std::string id = area.id;
    Layout then = from;
    for (Window& window : then.windows) {
        arrange::Standing chain;
        if (!arrange::standing(window.root, id, chain)) continue;
        LayoutNode* position = chain.empty() ? &window.root : &chain.back().first->children[chain.back().second];
        if (position->kind == LayoutNode::Kind::tabs)
            for (std::size_t tab = 0; tab < position->children.size(); ++tab) {
                const std::string& other = position->children[tab].area.id;
                if (other == id || !arrange::find(out, other)) continue;
                const std::size_t index = static_cast<std::size_t>(std::ranges::find(position->children, id, [](const LayoutNode& each) { return each.area.id; }) - position->children.begin());
                (void)arrange::place(out, other, std::move(area), arrange::Side::tab);
                LayoutNode& group = *arrange::find(out, id)->node;
                const auto at = static_cast<std::ptrdiff_t>(std::min(index, group.children.size() - 1));
                std::rotate(group.children.begin() + at, group.children.end() - 1, group.children.end());
                group.active = static_cast<std::size_t>(at);
                return;
            }
        // The first split around it that has other areas still here.
        for (std::size_t depth = chain.size(); depth-- > 0;) {
            const LayoutNode& split = *chain[depth].first;
            const std::size_t index = chain[depth].second;
            Ids before, after, all;
            for (std::size_t child = 0; child < split.children.size(); ++child)
                if (child != index)
                    for (const std::string& each : ids_under(split.children[child]))
                        if (!areas.contains(each) && arrange::find(out, each)) (child < index ? before : after).insert(each), all.insert(each);
            if (all.empty()) continue;
            LayoutNode* node = nullptr;
            for (Window& each : out.windows)
                if (!node) node = lowest(each.root, all);
            if (!node) return void(arrange::place(out, *all.begin(), std::move(area), arrange::Side::right));
            const double its = split.sizes[index], whole = std::accumulate(split.sizes.begin(), split.sizes.end(), 0.0);
            if (node->kind == LayoutNode::Kind::split && node->row == split.row) {
                std::size_t at = 0;
                for (std::size_t child = 0; child < node->children.size(); ++child)
                    if (std::ranges::any_of(ids_under(node->children[child]), [&](const std::string& each) { return before.contains(each); })) at = child + 1;
                const double there = std::accumulate(node->sizes.begin(), node->sizes.end(), 0.0);
                // From the neighbour its room went to when it left (arrange::take: the larger); from all where that has too little.
                const std::size_t gave = at == 0 ? 0 : at == node->sizes.size() || node->sizes[at - 1] >= node->sizes[at] ? at - 1 : at;
                const double part = there * its / whole;
                double share = there * its / (whole - its);
                if (node->sizes[gave] > part) node->sizes[gave] -= part, share = part;
                node->children.insert(node->children.begin() + static_cast<std::ptrdiff_t>(at), arrange::area_node(std::move(area)));
                node->sizes.insert(node->sizes.begin() + static_cast<std::ptrdiff_t>(at), share);
                return;
            }
            LayoutNode wrapped;
            wrapped.kind = LayoutNode::Kind::split;
            wrapped.row = split.row;
            LayoutNode rest = std::move(*node);
            if (before.empty()) wrapped.children = {arrange::area_node(std::move(area)), std::move(rest)}, wrapped.sizes = {its, whole - its};
            else wrapped.children = {std::move(rest), arrange::area_node(std::move(area))}, wrapped.sizes = {whole - its, its};
            *node = std::move(wrapped);
            return;
        }
        // It had its window to itself, or nothing it stood with is left.
        const auto there = std::ranges::find(out.windows, window.id, &Window::id);
        if (there == out.windows.end()) return out.windows.push_back({.id = window.id, .title = window.title, .root = arrange::area_node(std::move(area))});
        const std::string beside = *ids_under(there->root).begin();
        return void(arrange::place(out, beside, std::move(area), arrange::Side::right));
    }
}

// An area or a card taken out of wherever it is. Error: it is the main window's only area.
std::expected<void, std::string> taken_out(Layout& layout, const std::string& id) {
    std::erase_if(layout.canvas.cards, [&](const Card& card) { return card.id == id; });
    const auto found = arrange::find(layout, id);
    if (!found) return {};
    if (!found->parent && !found->tab && found->window != &layout.windows.front()) {
        layout.windows.erase(layout.windows.begin() + (found->window - layout.windows.data()));
        return {};
    }
    const auto taken = arrange::take(layout, id);
    if (!taken) return std::unexpected(taken.error());
    return {};
}

// The share an area leaves goes back to the neighbour it was taken from: the one beside it that has less of their split
// than `from` gave it.
void give_back(Layout& out, const Layout& from, const std::string& id) {
    for (Window& window : out.windows) {
        arrange::Standing chain;
        if (!arrange::standing(window.root, id, chain) || chain.empty()) continue;
        LayoutNode& split = *chain.back().first;
        const std::size_t index = chain.back().second;
        if (split.children[index].kind != LayoutNode::Kind::area) return;  // a tab leaves its group its room
        const auto part = [](const LayoutNode& of, std::size_t child) { return of.sizes[child] / std::accumulate(of.sizes.begin(), of.sizes.end(), 0.0); };
        for (const std::size_t beside : {index - 1, index + 1}) {
            if (beside >= split.children.size()) continue;
            const Ids leaves = ids_under(split.children[beside]);
            const std::function<std::optional<double>(const LayoutNode&)> had = [&](const LayoutNode& node) -> std::optional<double> {
                for (std::size_t child = 0; child < node.children.size(); ++child) {
                    if (node.kind == LayoutNode::Kind::split && ids_under(node.children[child]) == leaves) return part(node, child);
                    if (const auto found = had(node.children[child])) return found;
                }
                return std::nullopt;
            };
            for (const Window& then : from.windows)
                if (const auto share = had(then.root); share && *share > part(split, beside)) {
                    split.sizes[beside] += split.sizes[index];
                    split.sizes[index] = 0;
                    return;
                }
        }
        return;
    }
}

// The layout with these areas and cards as `from` has them — where it has none, closed —, every other as it is now.
// `was`: the layout as the change being taken back left it.
std::expected<Layout, std::string> restored(const Layout& now, const Layout& from, const Layout& was, const Ids& areas) {
    if (arrangement(now, areas) == arrangement(from, areas)) return whole_as(now, from, was, areas);
    Layout out = now;
    for (const std::string& id : areas) {
        const Card* const card = card_in(from, id);
        const Area* const then = area_in(from, id);
        const Area* const there = area_in(out, id);
        if (card) {
            Card made = *card;
            if (const Card* const held = card_in(out, id); held && held->editor == card->editor && held->of == card->of) made.state = held->state;
            if (const auto removed = taken_out(out, id); !removed) return std::unexpected(removed.error());
            const auto at = static_cast<std::ptrdiff_t>(std::min(static_cast<std::size_t>(card - from.canvas.cards.data()), out.canvas.cards.size()));
            out.canvas.cards.insert(out.canvas.cards.begin() + at, std::move(made));
            continue;
        }
        if (!then) {
            give_back(out, from, id);
            if (const auto removed = taken_out(out, id); !removed) return std::unexpected(removed.error());
            continue;
        }
        // Where it stands as it stood, it stays; else it is taken out and stood again.
        Layout here = out, before = from;
        const auto beside = [&](Layout& layout) {
            const auto found = arrange::find(layout, id);
            if (!found) return std::string("-");
            if (!found->parent) return std::format("{}:{}", found->window->id, shape(*found->node, areas));
            return std::format("{}{}:{}", found->parent->row ? 'r' : 'c', shape(*found->parent, areas), shape(*found->node, areas));
        };
        if (there && beside(here) == beside(before)) {
            *find_area(out, id) = put_back(*then, there);
            continue;
        }
        Area made = put_back(*then, there);
        give_back(out, from, id);
        if (const auto removed = taken_out(out, id); !removed) return std::unexpected(removed.error());
        stand(out, from, std::move(made), areas);
    }
    // The shares the change gave, where the split is still the one it was.
    const std::function<void(const LayoutNode&)> resize = [&](const LayoutNode& split) {
        if (split.kind != LayoutNode::Kind::split) return;
        const Ids leaves = ids_under(split);
        LayoutNode* same = nullptr;
        for (Window& window : out.windows)
            if (!same) same = lowest(window.root, leaves);
        if (same && same->kind == LayoutNode::Kind::split && same->row == split.row && std::ranges::equal(same->children, split.children, {}, ids_under, ids_under))
            shares_back(*same, split, was);
        for (const LayoutNode& child : split.children) resize(child);
    };
    for (const Window& window : from.windows) resize(window.root);
    if (out.home != "canvas" && !area_in(out, out.home)) out.home = from.home != "canvas" && area_in(out, from.home) ? from.home : "canvas";
    return out;
}

}  // namespace

// ── the workbench ──

namespace {

std::string strip(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    return text;
}

std::string strings_json(const std::vector<std::string>& texts) {
    std::string out = "[";
    for (const std::string& text : texts) out += std::format("{}{}", out.size() > 1 ? "," : "", json_text(text));
    return out + "]";
}

class LayoutSources final : public meng::agent::Sources {
public:
    explicit LayoutSources(std::function<Layout&()> layout, std::function<void()> changed) : layout_(std::move(layout)), changed_(std::move(changed)) {}
    std::map<std::string, std::string> texts() override { return {{"studio.workbench.xdef.json", write_layout(layout_())}}; }
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override {
        const auto text = texts.find("studio.workbench.xdef.json");
        if (text == texts.end()) return std::unexpected(std::string("a workbench's sources are studio.workbench.xdef.json"));
        auto read = read_layout(text->second, "studio.workbench.xdef.json");
        if (!read) return std::unexpected(to_text(read.error()));
        const bool same = write_layout(*read) == write_layout(layout_());
        layout_() = std::move(*read);
        if (!same) changed_();
        return std::format(R"({{"changed":{}}})", same ? "[]" : R"(["studio.workbench.xdef.json"])");
    }
    std::string state() override { return std::format("{:016x}", mlibs::hash::fnv1a(write_layout(layout_()))); }

private:
    std::function<Layout&()> layout_;
    std::function<void()> changed_;
};

}  // namespace

namespace {

// A setting as it stands: a plugin's (`<plugin>.<name>`), or the workbench's own.
struct Declared {
    std::string name, type;
    std::string value, initial;  // as JSON
    std::string_view doc;        // what the workbench's own is
    std::span<const std::string_view> values;  // … and a choice's words
    bool persons = false;                       // the person's own to set (D-455)
};

// The workbench's own settings, each person's: how the others' work is shown (D-436, D-437), how the window looks.
constexpr std::array<std::string_view, 4> shown_words{"full", "pointer", "marks", "off"};
constexpr std::array<std::string_view, 3> appearance_words{"system", "light", "dark"};
struct OwnSetting {
    std::string_view name, type, initial, doc;
    std::span<const std::string_view> values;
    bool persons = true;  // how this person sees the work and its window: theirs to set (D-455)
};
constexpr std::array<OwnSetting, 5> own_settings{{
    {"participants.shown", "choice", R"("full")",
     "How much of what others do is shown: every act with its motion; the pointers going from place to place; where everyone is, nothing moving; nothing", shown_words},
    {"participants.pace", "number", "1", "How fast it is shown: 2 twice as fast, 0.5 half; what is done is done at once whatever this says", {}},
    {"participants.acts", "json", "{}", "How each kind of act is shown, over the theme's, the plugins' and the project's: a table of acts (`acts`), its `travel` with the trail", {}},
    {"window.appearance", "choice", R"("system")", "How the window looks: light, dark, or as the system is", appearance_words},
    {"window.bar", "text", R"("")", "Which bar is over the window: the plugin whose it is (`contributes.bar`), by its name; none named, the program's own", {}},
}};

// What is a person's to decide (D-455): asked of them, taken from their own hand or from an approval.
struct Yes {
    std::string why;              // what is asked, and whose it is to decide
    std::string again;            // the request as a person sends it, agreeing
    std::string look;             // a way out: what to read first
    std::string about;            // what the approval is about
    bool asks_them = false;       // a person's own request is not yet their yes: they say "answer":"yes"
    std::string_view unbooked;    // how another is answered where no book of approvals is kept
};
// Whether it is agreed to: by a person's own request (and their "answer":"yes" where they are asked), by the approval
// that let the request run, or by one of its own. False: the answer has ended, asking. Never by "answer" of another's.
bool persons_yes(const meng::agent::Request& request, meng::agent::Answer& answer, const Governance& rule, const Yes& yes) {
    const std::string agreed = meng::agent::way_out("the same request, once a person agrees", yes.again);
    if (request.persons_own()) {
        if (!yes.asks_them || request.answer == "yes") return true;
        answer.fail(openas::error_code::needs_answer, std::format("{}; send it again with \"answer\":\"yes\"", yes.why), openas::exit_code::needs_answer,
                    std::format("[{},{}]", yes.look, agreed));
        return false;
    }
    if (request.approved) return true;
    if (!rule.approvals) {
        answer.fail(yes.unbooked, yes.why, yes.unbooked == openas::error_code::needs_answer ? openas::exit_code::needs_answer : openas::exit_code::failed,
                    std::format("[{},{}]", yes.look, agreed));
        return false;
    }
    const auto given = request["approval"].integer();
    const std::string who = openas::format(request.actor);
    if (rule.approvals->admits(given && *given > 0 ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(*given)) : std::nullopt, who, request.op, request.through, yes.about))
        return true;
    const std::uint64_t waits = rule.approvals->ask({.id = 0, .subject = "workbench", .operation = request.op, .request = request.document->root().dump(), .actor = request.actor,
                                                     .effect = openas::Effect::reversible, .basis = yes.why, .state = {}, .scope = {}, .by = {}, .through = {},
                                                     .via = request.through, .about = yes.about});
    answer.data(std::format(R"({{"pending":{}}})", waits));
    answer.fail(openas::error_code::needs_answer,
                std::format("{}: approval {} waits for a person. Go on with other work; send it again with \"approval\":{} once it is granted", yes.why, waits, waits),
                openas::exit_code::needs_answer,
                std::format("[{},{}]", yes.look, meng::agent::way_out("whether it is answered", std::format(R"({{"op":"approvals","approval":{}}})", waits))));
    return false;
}

}  // namespace

struct Workbench::Impl {
    Layout project, layout;
    std::optional<LayoutNode> come_back_to;                     // what the main window showed before a designer's own interface
    PluginHost* plugins = nullptr;
    std::vector<EditorType> builtin;
    std::map<std::string, View> views;                          // by participant: where each looks
    Governance governance;
    std::function<std::string()> sharing;                       // how the project is shared, once told
    std::function<WindowStatus()> window;                       // what the window that shows it knows, once told
    std::map<std::string, std::function<std::string()>, std::less<>> status_told;
    std::optional<Keeping> keeping;                              // how the files are kept, once told
    std::map<std::string, std::string> settings;                 // `<plugin>.<name>` → its value as JSON, once set
    std::vector<std::function<void(std::string_view)>> told;
    std::function<std::vector<ActsFault>(std::string_view)> reads_acts;
    std::unique_ptr<LayoutSources> sources;
    std::shared_ptr<int> alive = std::make_shared<int>(0);  // what the plugin host's listener checks: this workbench is still here

    void changed(std::string_view operation) {
        open_kinds();
        for (const auto& one : told) one(operation);
    }
    // What the areas' and the canvas's cards' editors open is opened: a plugin waiting for a kind of data (`timeline`)
    // activates once an area or a card shows an editor that opens it — the layout's at the start, each that a change
    // brings, and each an editor type added later opens.
    void open_kinds() {
        const std::vector<EditorType> types = editors();
        for (const Area* area : areas_of(layout)) open_kinds(area->editor, types);
        for (const Card& card : layout.canvas.cards) open_kinds(card.editor, types);
    }
    void open_kinds(std::string_view editor, const std::vector<EditorType>& types) {
        for (const EditorType& type : types)
            if (type.id == editor)
                for (const std::string& kind : type.opens) (void)plugins->opened(kind);
    }
    // How much of the area it opens beside an editor takes (EditorType::share).
    [[nodiscard]] double share_of(std::string_view editor) const {
        const std::vector<EditorType> types = editors();
        const auto found = std::ranges::find(types, editor, &EditorType::id);
        return found == types.end() ? 0.5 : std::clamp(found->share, 0.05, 0.95);
    }
    // What an area named no neighbour is opened beside: the first that is worked on (it takes half or more), not a panel
    // beside it; else the first.
    [[nodiscard]] std::string main_of(std::span<const Area* const> areas) const {
        const auto main = std::ranges::find_if(areas, [&](const Area* area) { return share_of(area->editor) >= 0.5; });
        return areas.empty() ? std::string() : (main == areas.end() ? areas.front() : *main)->id;
    }
    [[nodiscard]] std::vector<EditorType> editors() const {
        std::vector<EditorType> out = builtin;
        for (const PluginEntry* entry : plugins->plugins()) {
            if (entry->state != PluginState::enabled && entry->state != PluginState::active) continue;
            for (const EditorContribution& editor : entry->manifest.editors)
                if (std::ranges::none_of(out, [&](const EditorType& known) { return known.id == editor.id; }))
                    out.push_back({.id = editor.id, .opens = editor.opens, .plugin = entry->manifest.name, .layout = editor.layout});
        }
        return out;
    }
    [[nodiscard]] std::vector<std::string> editor_ids() const {
        std::vector<std::string> out;
        for (const EditorType& type : editors()) out.push_back(type.id);
        return out;
    }
    [[nodiscard]] bool taken(std::string_view id) const {
        return std::ranges::any_of(areas_of(layout), [&](const Area* area) { return area->id == id; }) ||
               std::ranges::any_of(layout.canvas.cards, [&](const Card& card) { return card.id == id; });
    }
    [[nodiscard]] std::string fresh_id(std::string_view wanted) const {
        std::string id(wanted);
        for (int counter = 2; taken(id); ++counter) id = std::format("{}-{}", wanted, counter);
        return id;
    }
    // The workbench's own settings and those the enabled plugins declare, with their values (set, or their defaults).
    [[nodiscard]] std::vector<Declared> declared_settings() const {
        std::vector<Declared> out;
        const auto add = [&](std::string name, std::string_view type, std::string_view initial, std::string_view doc, std::span<const std::string_view> values, bool persons) {
            const auto set = settings.find(name);
            std::string value = set == settings.end() ? std::string(initial) : set->second;
            out.push_back({std::move(name), std::string(type), std::move(value), std::string(initial), doc, values, persons});
        };
        for (const OwnSetting& own : own_settings) add(std::string(own.name), own.type, own.initial, own.doc, own.values, own.persons);
        for (const PluginEntry* entry : plugins->plugins()) {
            if (entry->state != PluginState::enabled && entry->state != PluginState::active) continue;
            for (const Setting& setting : entry->manifest.settings) add(std::format("{}.{}", entry->manifest.name, setting.name), setting.type, setting.value, {}, {}, false);
        }
        return out;
    }
};

Workbench::Workbench(Layout project, PluginHost& plugins) : impl_(std::make_unique<Impl>()) {
    impl_->project = project;
    impl_->layout = std::move(project);
    impl_->plugins = &plugins;
    impl_->governance.presence = std::make_shared<meng::agent::Presence>();
    impl_->governance.acts = std::make_shared<meng::agent::Acts>();
    impl_->sources = std::make_unique<LayoutSources>([this]() -> Layout& { return impl_->layout; }, [this] { impl_->changed("sources"); });
    impl_->open_kinds();
    // A plugin enabled while an area shows an editor that opens what it waits for: activated at once.
    plugins.on_change([impl = impl_.get(), alive = std::weak_ptr<int>(impl_->alive)](std::string_view what, const PluginEntry&) {
        if (what == "enabled" && alive.lock()) impl->open_kinds();
    });
}
Workbench::~Workbench() = default;

void Workbench::add_editor(EditorType type) {
    std::erase_if(impl_->builtin, [&](const EditorType& known) { return known.id == type.id; });
    const bool opens = !type.opens.empty();
    impl_->builtin.push_back(std::move(type));
    if (opens) impl_->open_kinds();  // an area or card already showing it opens its kinds now
}
std::vector<EditorType> Workbench::editors() const { return impl_->editors(); }
const Layout& Workbench::layout() const noexcept { return impl_->layout; }
std::expected<Workbench::Designer, std::string> Workbench::designer_of(std::string_view subject, std::string_view of) const {
    meng::agent::Design* design = nullptr;
    for (meng::agent::Subject* each : impl_->plugins->subjects())
        if (each->name() == subject) design = each->design();
    if (!design) return std::unexpected(std::format("no designed subject `{}` is here: name the one `of` is in", subject));
    const std::vector<EditorType> types = impl_->editors();
    Designer out;
    // The way to the node, from the top: the last on it that a designer opens is the nearest.
    std::string at;
    while (at != of) {
        const auto inside = design->children(at);
        if (!inside) return std::unexpected(inside.error());
        const auto next = std::ranges::find_if(*inside, [&](const meng::agent::DesignNode& node) {
            const std::string& here = node.address;
            return of == here || (here.size() > at.size() && of.starts_with(here) && (of[here.size()] == '/' || of[here.size()] == '#'));
        });
        if (next == inside->end()) return std::unexpected(std::format("`{}` has no node `{}`", subject, of));
        at = next->address;
        for (const EditorType& type : types)
            if (!type.layout.empty() && std::ranges::contains(type.opens, next->kind)) {
                out = {.editor = type.id, .of = at};
                break;
            }
    }
    return out;
}
void Workbench::shows_editor(std::string_view editor) { impl_->open_kinds(editor, impl_->editors()); }
bool Workbench::in_designer() const {
    if (impl_->layout.windows.empty()) return false;
    LayoutNode root = impl_->layout.windows.front().root;
    bool designer = false, canvas = false;
    const std::vector<EditorType> types = impl_->editors();
    each_area(root, [&](Area& area) {
        canvas = canvas || area.editor == "canvas";
        designer = designer || std::ranges::any_of(types, [&](const EditorType& type) { return type.id == area.editor && !type.layout.empty(); });
    });
    return designer && !canvas && impl_->layout.home == "canvas";
}
std::vector<std::string> Workbench::selection(std::string_view participant) const {
    std::vector<std::string> out;
    if (const meng::agent::Participant* one = impl_->governance.presence->of(participant))
        for (const meng::agent::Target& target : one->selection) out.push_back(target.at);
    return out;
}
std::string Workbench::selected_in(std::string_view participant) const {
    const meng::agent::Participant* one = impl_->governance.presence->of(participant);
    return one && !one->selection.empty() ? one->selection.back().subject : std::string();
}
std::map<std::string, std::vector<std::string>> Workbench::selections() const {
    std::map<std::string, std::vector<std::string>> out;
    for (const meng::agent::Participant& one : impl_->governance.presence->all())
        if (!one.selection.empty()) out.emplace(one.actor, selection(one.actor));
    return out;
}
void Workbench::govern(Governance governance) {
    if (!governance.presence) governance.presence = impl_->governance.presence;
    if (!governance.acts) governance.acts = impl_->governance.acts;
    impl_->governance = std::move(governance);
    // A plugin does no more than its author may: an agent's level bounds what the plugins it wrote run without asking
    // (observe: reading; propose and edit: reversible changes; open: everything declared); a person's, everything.
    impl_->plugins->bound_authors([levels = impl_->governance.levels](const openas::Actor& author) {
        if (author.kind == openas::Kind::person || !levels) return openas::Cap{openas::Effect::external};
        switch (levels->of(author)) {
            case meng::agent::control::Level::observe: return openas::Cap{openas::Effect::read};
            case meng::agent::control::Level::propose:
            case meng::agent::control::Level::edit: return openas::Cap{openas::Effect::reversible};
            case meng::agent::control::Level::open: return openas::Cap{openas::Effect::external};
        }
        return openas::Cap{openas::Effect::read};
    });
}
const Governance& Workbench::governance() const noexcept { return impl_->governance; }

void Workbench::keep(Keeping keeping) { impl_->keeping = std::move(keeping); }
void Workbench::reads_acts(std::function<std::vector<ActsFault>(std::string_view)> reads) { impl_->reads_acts = std::move(reads); }
void Workbench::sharing(std::function<std::string()> told) { impl_->sharing = std::move(told); }
void Workbench::window_tells(std::function<WindowStatus()> told) { impl_->window = std::move(told); }
void Workbench::status_tells(std::string member, std::function<std::string()> json) {
    if (json) impl_->status_told.insert_or_assign(std::move(member), std::move(json));
    else impl_->status_told.erase(member);
}
std::vector<std::pair<std::string, std::string>> Workbench::status_told() const {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& [member, json] : impl_->status_told) out.emplace_back(member, json());
    return out;
}
std::optional<WindowStatus> Workbench::window_status() const { return impl_->window ? std::optional(impl_->window()) : std::nullopt; }
std::optional<Unsaved> Workbench::unsaved() const {
    if (!impl_->keeping) return std::nullopt;
    return impl_->keeping->unsaved ? impl_->keeping->unsaved() : Unsaved{};
}

std::string Workbench::setting(std::string_view name) const {
    for (const Declared& one : impl_->declared_settings())
        if (one.name == name) return one.value;
    return {};
}

Personal Workbench::personal() const {
    Personal out = personal_of(impl_->project, impl_->layout);
    out.settings = impl_->settings;
    return out;
}
void Workbench::personalize(const Personal& personal) {
    impl_->layout = overlay(impl_->project, personal);
    impl_->settings = personal.settings;
    impl_->changed("workbench.layout.set");
}

PluginHost& Workbench::plugins() noexcept { return *impl_->plugins; }

void Workbench::on_change(std::function<void(std::string_view)> told) { impl_->told.push_back(std::move(told)); }
meng::agent::Sources& Workbench::sources() noexcept { return *impl_->sources; }

std::span<const meng::agent::control::CatalogEntry> Workbench::operations() const noexcept { return catalog::catalog; }
meng::agent::control::Guide Workbench::guide() const noexcept { return catalog::guide; }
std::string_view Workbench::listing() const noexcept { return catalog::listing; }

std::uint64_t Workbench::state_hash() const {
    mlibs::hash::Fnv1a hash;
    hash.str(write_layout(impl_->layout));
    for (const auto& [name, value] : impl_->settings) hash.str(name).str(value);
    return hash.value();
}

void Workbench::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    Impl& impl = *impl_;
    const std::string before = strip(write_layout(impl.layout));
    const auto lookup_ways = meng::agent::way_out("the layout, its areas and cards by id", R"({"op":"workbench.layout.get"})");
    // A request well formed that the layout as it stands does not allow (an area alone in its window detached again).
    const auto cannot = [&](std::string text) { answer.fail(openas::error_code::failed, text); };
    const auto missing = [&](std::string text) { answer.fail(openas::error_code::not_found, text, openas::exit_code::failed, std::format("[{}]", lookup_ways)); };
    const auto wrong = [&](std::string text) { answer.fail(openas::error_code::invalid_argument, text); };
    // An area over its whole window is one the window holds.
    const auto held = [&] {
        for (Window& window : impl.layout.windows) {
            arrange::Standing there;
            if (!window.maximized.empty() && !arrange::standing(window.root, window.maximized, there)) window.maximized.clear();
        }
    };
    // A change of the layout's structure — areas opened, closed, split, moved, docked, sized, what one is — is in the book
    // of changes by the areas it is of (none named: the whole), so that one's areas do not stand in the way of another's.
    // It is answered with what it made and the request that takes it back: those areas put as they were, the others left.
    const auto laid = [&](std::string members, std::vector<std::string> areas, std::string_view kind) {
        held();
        std::string named;
        for (const std::string& id : areas) {
            named += std::format("{}{}", named.empty() ? "" : ",", json_text(id));
            answer.changed(std::format("areas/{}", id), {}, kind);
        }
        if (areas.empty()) answer.changed("areas", {}, kind);
        const std::string some = areas.empty() ? std::string() : std::format(R"(,"was":{},"areas":[{}])", strip(write_layout(impl.layout)), named);
        const std::string undo = std::format(R"({{"op":"workbench.layout.set","layout":{}{}}})", before, some);
        answer.undo(undo);
        answer.data(std::format("{{{}{}\"undo\":{}}}", members, members.empty() ? "" : ",", undo));
        answer.result();
        impl.changed(operation);
    };
    // How an area is looked at — its state, its document, the tab in front, one over its window, where the canvas looks — is no change
    // of the design: in no book of changes and in nobody's undo (the record of work has the request). It is answered
    // with the request that takes it back all the same.
    const auto looked = [&](std::string members, const std::string& undo) {
        held();
        answer.data(std::format("{{{}{}\"undo\":{}}}", members, members.empty() ? "" : ",", undo));
        answer.result();
        impl.changed(operation);
    };
    // An area placed is seen: one that is over the whole of its window gives way.
    const auto seen = [&](const std::string& id) {
        if (const auto found = arrange::find(impl.layout, id); found && found->window->maximized != id) found->window->maximized.clear();
    };
    const auto placed_area = [&](const std::string& id, std::string_view kind) {
        seen(id);
        return laid(std::format("\"area\":{}", json_text(id)), {id}, kind);
    };
    const auto known_editor = [&](std::string_view editor) -> bool {
        if (std::ranges::contains(impl.editor_ids(), editor)) return true;
        wrong(std::format("`{}` is no editor type here: ask workbench.editors (a plugin that contributes it may be disabled)", editor));
        return false;
    };
    const std::string participant = openas::format(request.actor);

    if (operation == "workbench.layout.get") {
        answer.data(before);
        return answer.result();
    }
    if (operation == "workbench.layout.set") {
        const auto given = request["layout"];
        auto read = read_layout(given.dump(), "layout");
        if (!read) return wrong(to_text(read.error()));
        if (const auto problems = check_editors(*read, impl.editor_ids()); !problems.empty()) return wrong(to_text(problems));
        std::vector<std::string> areas;
        for (const auto& id : request["areas"].items()) areas.emplace_back(id.text().value_or(""));
        if (areas.empty()) {
            impl.layout = std::move(*read);
            return laid("", {}, "set");
        }
        Layout was = impl.layout;
        if (const auto left = request["was"]) {
            auto as_left = read_layout(left.dump(), "was");
            if (!as_left) return wrong(to_text(as_left.error()));
            was = std::move(*as_left);
        }
        auto made = restored(impl.layout, *read, was, {areas.begin(), areas.end()});
        if (!made) return cannot(made.error());
        impl.layout = std::move(*made);
        return laid("", std::move(areas), "set");
    }
    if (operation == "workbench.layout.reset") {
        impl.layout = impl.project;
        return laid("", {}, "set");
    }
    // Into a designer's own interface, in the canvas's place, and back: what the window shows, no change of the design.
    if (operation == "workbench.designer.enter") {
        if (impl.layout.windows.empty()) return wrong("the layout has no window to enter a designer in");
        const std::string subject = request["subject"].text().value_or(""), of = request["of"].text().value_or(""), asked = request["editor"].text().value_or("");
        const std::vector<EditorType> types = impl.editors();
        auto type = types.end();
        std::string entered = of;
        if (!asked.empty()) {
            if (!known_editor(asked)) return;
            type = std::ranges::find(types, asked, &EditorType::id);
            if (type->layout.empty()) return wrong(std::format("`{}` has no interface of its own: a tool of the canvas (workbench.area.open shows it)", asked));
        } else {
            const auto found = designer_of(subject, of);
            if (!found) return missing(found.error());
            if (found->editor.empty()) return cannot(std::format("no designer here opens `{}`: it is worked on where it lies, on the canvas (workbench.editors says what each opens, `designer` those with an interface of their own)", of));
            type = std::ranges::find(types, found->editor, &EditorType::id), entered = found->of;
        }
        auto root = designer_layout(type->layout);
        if (!root) return cannot(to_text(root.error()));
        Layout next = impl.layout;
        next.windows.front().root = {};
        next.windows.front().maximized.clear();
        std::swap(impl.layout, next);  // (its areas' ids are free again)
        std::vector<std::string> used;
        each_area(*root, [&](Area& area) {
            area.id = impl.fresh_id(area.id);
            if (area.of == "@") area.of = entered, area.subject = subject;
        });
        // What the window showed is come back to: the canvas and what the person had opened beside it (from one designer into
        // another, still that).
        const bool canvas = std::ranges::any_of(areas_of(next), [](const Area* area) { return area->editor == "canvas"; });
        impl.layout.windows.front().root = std::move(*root);
        if (const auto problems = check_editors(impl.layout, impl.editor_ids()); !problems.empty()) {
            impl.layout = std::move(next);
            return wrong(to_text(problems));
        }
        if (canvas || !impl.come_back_to) impl.come_back_to = std::move(next.windows.front().root);
        return looked(std::format("\"editor\":{},\"of\":{},\"subject\":{}", json_text(type->id), json_text(entered), json_text(subject)), std::format(R"({{"op":"workbench.layout.set","layout":{}}})", before));
    }
    if (operation == "workbench.designer.leave") {
        if (impl.layout.windows.empty() || impl.project.windows.empty()) return wrong("the layout has no window");
        LayoutNode root = impl.project.windows.front().root;
        if (impl.project.home == "canvas" && std::ranges::none_of(areas_of(impl.project), [](const Area* area) { return area->editor == "canvas"; }))
            root = {.kind = LayoutNode::Kind::area, .row = true, .sizes = {}, .children = {}, .active = 0, .area = {.id = "canvas", .editor = "canvas", .of = {}, .state = {}, .subject = {}}};
        std::swap(impl.layout.windows.front().root, root);
        impl.layout.windows.front().maximized.clear();
        // As it was before the designer, where every editor of that is still here.
        if (auto before_it = std::exchange(impl.come_back_to, std::nullopt)) {
            std::swap(impl.layout.windows.front().root, *before_it);
            if (!check_editors(impl.layout, impl.editor_ids()).empty()) std::swap(impl.layout.windows.front().root, *before_it);
        }
        return looked("", std::format(R"({{"op":"workbench.layout.set","layout":{}}})", before));
    }
    if (operation == "workbench.editors") {
        std::string out = "{\"editors\":[";
        bool comma = false;
        for (const EditorType& type : impl.editors()) {
            out += std::format("{}{{\"id\":{},\"opens\":{},\"plugin\":{},\"follows\":{},\"designer\":{}}}", comma ? "," : "", json_text(type.id), strings_json(type.opens), json_text(type.plugin), type.follows, !type.layout.empty());
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (operation == "workbench.area.open" || operation == "workbench.area.move") {
        const auto side = arrange::parse_side(request["side"].text().value_or("tab"));
        if (!side) return wrong("`side` is tab, left, right, top or bottom");
        std::string beside = request["beside"].text().value_or("");
        Area area;
        if (operation == "workbench.area.open") {
            const std::string editor = request["editor"].text().value_or("");
            if (!known_editor(editor)) return;
            area = {.id = impl.fresh_id(request["id"].text().value_or(editor)), .editor = editor, .of = request["of"].text().value_or(""), .state = {},
                    .subject = request["subject"].text().value_or("")};
        } else {
            const std::string moved = request["area"].text().value_or("");
            if (moved == beside) return wrong("an area is not moved beside itself");
            auto taken = arrange::take(impl.layout, moved);
            if (!taken) return missing(taken.error());
            area = std::move(*taken);
        }
        if (beside.empty()) {
            const auto areas = areas_of(impl.layout);
            if (areas.empty()) return wrong("the layout has no area to open beside: workbench.layout.set first");
            beside = impl.main_of(areas);
        }
        const std::string id = area.id;
        const double share = impl.share_of(area.editor);
        if (auto placed = arrange::place(impl.layout, beside, std::move(area), *side, share); !placed) {
            (void)read_layout(before, "before").transform([&](Layout restored) { impl.layout = std::move(restored); return 0; });
            return missing(placed.error());
        }
        return placed_area(id, operation == "workbench.area.open" ? "insert" : "move");
    }
    // A window of its own for an area (WB1), and back: the area keeps its id, editor, what it shows and its state, so
    // what names it — a selection, a claim, an agent's request — names it in either place.
    if (operation == "workbench.area.detach") {
        const std::string id = request["area"].text().value_or("");
        const auto holding = std::ranges::find_if(impl.layout.windows, [&](const Window& window) {
            return std::ranges::any_of(areas_of(Layout{.home = {}, .windows = {window}, .canvas = {}}), [&](const Area* each) { return each->id == id; });
        });
        if (holding == impl.layout.windows.end()) return missing(std::format("no area `{}` is here (ask workbench.layout.get)", id));
        if (holding != impl.layout.windows.begin() && holding->root.kind == LayoutNode::Kind::area)
            return cannot(std::format("`{}` is alone in its window already: workbench.area.dock puts it back", id));
        auto taken = arrange::take(impl.layout, id);
        if (!taken) return wrong(taken.error());
        std::string name = request["window"].text().value_or(std::format("window-{}", id));
        if (std::ranges::any_of(impl.layout.windows, [&](const Window& window) { return window.id == name; }))
            return cannot(std::format("a window `{}` is here already: name another (`window`)", name));
        const std::string title = request["title"].text().value_or(taken->of.empty() ? taken->editor : std::format("{} · {}", taken->editor, taken->of));
        impl.layout.windows.push_back({.id = name, .title = title, .root = arrange::area_node(std::move(*taken))});
        return laid(std::format("\"area\":{},\"window\":{}", json_text(id), json_text(name)), {id}, "move");
    }
    if (operation == "workbench.area.dock") {
        const std::string id = request["area"].text().value_or("");
        const auto holding = std::ranges::find_if(impl.layout.windows, [&](const Window& window) {
            return std::ranges::any_of(areas_of(Layout{.home = {}, .windows = {window}, .canvas = {}}), [&](const Area* each) { return each->id == id; });
        });
        if (holding == impl.layout.windows.end()) return missing(std::format("no area `{}` is here (ask workbench.layout.get)", id));
        if (holding == impl.layout.windows.begin()) return cannot(std::format("`{}` is in the main window: workbench.area.detach gives it a window of its own", id));
        const auto side = arrange::parse_side(request["side"].text().value_or("tab"));
        if (!side) return wrong("`side` is tab, left, right, top or bottom");
        Area area;
        if (holding->root.kind == LayoutNode::Kind::area) {
            area = std::move(holding->root.area);
            impl.layout.windows.erase(holding);
        } else {
            auto taken = arrange::take(impl.layout, id);
            if (!taken) return wrong(taken.error());
            area = std::move(*taken);
        }
        std::string beside = request["beside"].text().value_or("");
        if (beside.empty())
            if (const auto main_areas = areas_of(Layout{.home = {}, .windows = {impl.layout.windows.front()}, .canvas = {}}); !main_areas.empty()) beside = impl.main_of(main_areas);
        const double share = impl.share_of(area.editor);
        if (auto placed = arrange::place(impl.layout, beside, std::move(area), *side, share); !placed) {
            (void)read_layout(before, "before").transform([&](Layout restored) { impl.layout = std::move(restored); return 0; });
            return missing(placed.error());
        }
        return placed_area(id, "move");
    }
    if (operation == "workbench.area.resize") {
        const std::string id = request["area"].text().value_or("");
        const auto share = request["share"].number();
        if (!share || !(*share > 0 && *share < 1)) return wrong("`share` is more than 0 and less than 1: of the room the two sides have together");
        const std::string beside = request["beside"].text().value_or("");
        const auto given = arrange::resize(impl.layout, id, beside, *share);
        if (!given) return given.error().contains("no area") ? missing(given.error()) : cannot(given.error());
        std::vector<std::string> areas{id};
        if (!beside.empty()) areas.push_back(beside);
        return laid(std::format("\"area\":{},\"share\":{}", json_text(id), *given), std::move(areas), "set");
    }
    if (operation == "workbench.area.maximize") {
        const std::string id = request["area"].text().value_or("");
        const auto found = arrange::find(impl.layout, id);
        if (!found) return missing(std::format("no area `{}` is here (ask workbench.layout.get)", id));
        const std::string over = found->window->maximized;
        const bool on = request["on"].boolean().value_or(over != id);
        const std::string back = std::format(R"({{"op":"workbench.area.maximize","area":{},"on":{}}})", json_text(over.empty() ? id : over), !over.empty());
        if (on) found->window->maximized = id;
        else found->window->maximized.clear();
        if (on && found->tab) found->node->active = *found->tab;  // a tab of a group: the one in front
        return looked(std::format("\"area\":{},\"maximized\":{}", json_text(id), on), back);
    }
    if (operation == "workbench.area.close") {
        const std::string id = request["area"].text().value_or("");
        auto taken = arrange::take(impl.layout, id);
        if (!taken) return taken.error().contains("last area") ? wrong(taken.error()) : missing(taken.error());
        return laid(std::format("\"closed\":{}", json_text(id)), {id}, "remove");
    }
    if (operation == "workbench.area.show") {
        const std::string id = request["area"].text().value_or("");
        const auto found = arrange::find(impl.layout, id);
        if (!found) return missing(std::format("no area `{}` is here", id));
        // Taken back: what was over the window over it again, else the tab that was in front.
        std::string front = found->tab ? found->node->children[found->node->active].area.id : id;
        std::string back = std::format(R"({{"op":"workbench.area.show","area":{}}})", json_text(front));
        if (const std::string& over = found->window->maximized; !over.empty() && over != id)
            back = std::format(R"({{"op":"workbench.area.maximize","area":{},"on":true}})", json_text(over));
        if (found->tab) found->node->active = *found->tab;
        seen(id);
        return looked(std::format("\"area\":{}", json_text(id)), back);
    }
    if (operation == "workbench.area.switch" || operation == "workbench.area.state") {
        const std::string id = request["area"].text().value_or("");
        Area* area = find_area(impl.layout, id);
        if (!area) return missing(std::format("no area `{}` is here", id));
        if (operation == "workbench.area.state") {
            const std::string back = std::format(R"({{"op":"workbench.area.state","area":{},"state":{}}})", json_text(id), area->state.empty() ? std::string("{}") : area->state);
            const std::string state = request["state"].dump();
            area->state = state == "{}" ? std::string() : state;  // nothing kept
            return looked(std::format("\"area\":{}", json_text(id)), back);
        }
        const std::string editor = request["editor"].text().value_or("");
        if (!known_editor(editor)) return;
        // The same editor at another document is another look; another editor is another arrangement.
        const bool same_editor = area->editor == editor;
        const std::string back = std::format(R"({{"op":"workbench.area.switch","area":{},"editor":{},"of":{},"subject":{}}})", json_text(id), json_text(editor), json_text(area->of), json_text(area->subject));
        area->editor = editor;
        area->state.clear();
        // Another thing shown is in the subject said with it; none said, in the first that has it. An editor that
        // follows the choice takes over no place from the one before it.
        if (const auto of = request["of"].text()) area->of = *of, area->subject.clear();
        else if (std::ranges::any_of(impl.editors(), [&](const EditorType& type) { return type.id == editor && type.follows; })) area->of.clear(), area->subject.clear();
        if (const auto subject = request["subject"].text()) area->subject = *subject;
        if (same_editor) return looked(std::format("\"area\":{}", json_text(id)), back);
        return laid(std::format("\"area\":{}", json_text(id)), {id}, "set");
    }
    if (operation == "workbench.canvas.place") {
        const std::string editor = request["editor"].text().value_or("");
        if (!known_editor(editor)) return;
        Card card{.id = impl.fresh_id(request["id"].text().value_or(std::format("{}-card", editor))), .editor = editor, .of = request["of"].text().value_or(""), .state = {}};
        card.subject = request["subject"].text().value_or("");
        card.x = request["x"].number().value_or(0);
        card.y = request["y"].number().value_or(0);
        card.w = request["w"].number().value_or(card.w);
        card.h = request["h"].number().value_or(card.h);
        if (!(card.w > 0 && card.h > 0)) return wrong("a card's width and height are more than 0");
        const std::string id = card.id;
        impl.layout.canvas.cards.push_back(std::move(card));
        return laid(std::format("\"card\":{}", json_text(id)), {id}, "insert");
    }
    if (operation == "workbench.canvas.move" || operation == "workbench.canvas.remove" || operation == "workbench.canvas.expand") {
        const std::string id = request["card"].text().value_or("");
        auto& cards = impl.layout.canvas.cards;
        const auto card = std::ranges::find(cards, id, &Card::id);
        if (card == cards.end()) return missing(std::format("no card `{}` is on the canvas", id));
        if (operation == "workbench.canvas.move") {
            card->x = request["x"].number().value_or(card->x);
            card->y = request["y"].number().value_or(card->y);
            card->w = request["w"].number().value_or(card->w);
            card->h = request["h"].number().value_or(card->h);
            if (!(card->w > 0 && card->h > 0)) return wrong("a card's width and height are more than 0");
            return laid(std::format("\"card\":{}", json_text(id)), {id}, "move");
        }
        if (operation == "workbench.canvas.remove") {
            cards.erase(card);
            return laid(std::format("\"removed\":{}", json_text(id)), {id}, "remove");
        }
        // Expanded: the same editor and its state, placed in the window as an area.
        const auto side = arrange::parse_side(request["side"].text().value_or("right"));
        if (!side) return wrong("`side` is tab, left, right, top or bottom");
        std::string beside = request["beside"].text().value_or("");
        const auto areas = areas_of(impl.layout);
        if (beside.empty()) beside = impl.main_of(areas);
        Area area{.id = card->id, .editor = card->editor, .of = card->of, .state = card->state, .subject = card->subject};
        cards.erase(card);
        const double share = impl.share_of(area.editor);
        if (auto placed = arrange::place(impl.layout, beside, std::move(area), *side, share); !placed) {
            (void)read_layout(before, "before").transform([&](Layout restored) { impl.layout = std::move(restored); return 0; });
            return missing(placed.error());
        }
        return placed_area(id, "move");
    }
    if (operation == "workbench.canvas.arrange") {
        std::vector<std::string> back;
        for (const Card& card : impl.layout.canvas.cards)
            if (card.editor == "preview" && card.state.empty()) back.push_back(card.id);
        std::erase_if(impl.layout.canvas.cards, [&](const Card& card) { return std::ranges::contains(back, card.id); });
        return laid(std::format("\"arranged\":{}", strings_json(back)), back, "remove");
    }
    if (operation == "workbench.canvas.collapse") {
        const std::string id = request["area"].text().value_or("");
        auto taken = arrange::take(impl.layout, id);
        if (!taken) return taken.error().contains("last area") ? wrong(taken.error()) : missing(taken.error());
        Card card{.id = taken->id, .editor = taken->editor, .of = taken->of, .state = taken->state};
        card.subject = taken->subject;
        card.x = request["x"].number().value_or(0);
        card.y = request["y"].number().value_or(0);
        impl.layout.canvas.cards.push_back(std::move(card));
        return laid(std::format("\"card\":{}", json_text(id)), {id}, "move");
    }
    if (operation == "workbench.canvas.view") {
        Canvas& canvas = impl.layout.canvas;
        const std::string undo = std::format(R"({{"op":"workbench.canvas.view","x":{},"y":{},"zoom":{}}})", canvas.x, canvas.y, canvas.zoom);
        const double zoom = request["zoom"].number().value_or(canvas.zoom);
        if (!(zoom > 0)) return wrong("the zoom is more than 0");
        canvas.x = request["x"].number().value_or(canvas.x);
        canvas.y = request["y"].number().value_or(canvas.y);
        canvas.zoom = zoom;
        return looked(std::format(R"("x":{},"y":{},"zoom":{})", canvas.x, canvas.y, canvas.zoom), undo);
    }
    // The book of facts (the plan 2026-12-21's CO3): verified as its chain says, a copy checked against a head kept.
    if (operation == "workbench.facts.verify" || operation == "workbench.facts.export") {
        const auto& book = impl.governance.facts;
        const auto head_json = [](const mlibs::hash::Head& head) { return std::format(R"({{"count":{},"hash":"{}"}})", head.count, mlibs::hash::hex(head.hash)); };
        if (operation == "workbench.facts.export") {
            if (!book) return answer.fail(openas::error_code::not_found, "this workbench keeps no book of facts (its host gave it none)", openas::exit_code::failed);
            // A file of the project's out/, one not there yet (D-455); a person's own request may name a path instead.
            const std::string asked = request["file"].text().value_or("");
            const std::filesystem::path& project = impl.plugins->project();
            const bool name = meng::agent::documents::below(asked) && !asked.contains('/');
            if (!asked.empty() && !name && !request.persons_own())
                return wrong(std::format("`file` is a file's name, written in the project's out/: {} is none", json_text(asked)));
            std::filesystem::path file = mcpplibs::os::fs::from_utf8(asked);
            if (asked.empty() || name) {
                const std::string called = asked.empty() ? std::format("facts.{}.jsonl", book->head().count) : asked;
                if (!project.empty()) file = project / "out" / mcpplibs::os::fs::from_utf8(called);
                else if (!request.persons_own() || book->file().empty()) return wrong("no project's out/ is here: a person names the `file` it goes to");
                else if (asked.empty()) file = book->file().parent_path() / mcpplibs::os::fs::from_utf8(called);
            }
            std::error_code there;
            if (std::filesystem::exists(std::filesystem::symlink_status(file, there)))
                return answer.fail(openas::error_code::refused, std::format("{} is there already: an export replaces nothing; name another", mcpplibs::os::fs::utf8(file)), openas::exit_code::failed);
            const auto copied = book->copy_to(file);
            if (!copied) return answer.fail(openas::error_code::failed, copied.error(), openas::exit_code::failed);
            answer.data(std::format(R"({{"file":{},"head":{}}})", json_text(mcpplibs::os::fs::utf8(file)), head_json(*copied)));
            return answer.result();
        }
        std::optional<mlibs::hash::Head> kept;
        if (const auto head = request["head"]; head && !head.is_null()) {
            const auto count = head["count"].integer();
            const auto hash = mlibs::hash::digest_of_hex(head["hash"].text().value_or(""));
            if (!count || *count < 0 || !hash) return wrong(R"(`head` is a head as export answers it: {"count": 12, "hash": "<64 hex>"})");
            kept = mlibs::hash::Head{.count = static_cast<std::uint64_t>(*count), .hash = *hash};
        }
        const std::string named = request["file"].text().value_or("");
        std::expected<meng::agent::Facts::Verified, mlibs::hash::Break> verified;
        if (!named.empty()) {
            const std::filesystem::path file = mcpplibs::os::fs::from_utf8(named);
            if (!std::filesystem::is_regular_file(mcpplibs::os::fs::extended(file))) return answer.fail(openas::error_code::not_found, std::format("no book at {}", named), openas::exit_code::failed);
            verified = meng::agent::verify_book(file, kept);
        } else {
            if (!book) return answer.fail(openas::error_code::not_found, "this workbench keeps no book of facts (its host gave it none)", openas::exit_code::failed);
            if (kept && book->file().empty()) return wrong("a head is checked against a book in a file: export this one and name it");
            verified = kept ? meng::agent::verify_book(book->file(), kept) : book->verify();
        }
        if (!verified) {
            answer.data(std::format(R"({{"verified":false,"fault":"{}","index":{},"text":{}}})", mlibs::hash::fault_name(verified.error().fault), verified.error().index,
                                    json_text(verified.error().text())));
            return answer.result(openas::exit_code::failed);
        }
        answer.data(std::format(R"({{"verified":true,"head":{},"unlinked":{}}})", head_json(verified->head), verified->unlinked));
        return answer.result();
    }
    if (operation == "workbench.roles" || operation == "workbench.role.define" || operation == "workbench.role.remove" || operation == "workbench.role.set") {
        const Governance& rule = impl.governance;
        if (!rule.roles) return answer.fail(openas::error_code::not_found, "this workbench keeps no roles (its host gave it none)", openas::exit_code::failed);
        Roles& roles = *rule.roles;
        if (operation == "workbench.roles") {
            std::string out = "{\"roles\":[";
            for (const auto& [name, role] : roles.defined) {
                std::string who;
                for (const auto& [participant, held] : roles.held)
                    if (held == name) who += std::format("{}{}", who.empty() ? "" : ",", json_text(participant));
                out += std::format("{}{{\"role\":{},\"held_by\":[{}]}}", out.size() > 10 ? "," : "", meng::agent::json_of(*role), who);
            }
            answer.data(out + "]}");
            return answer.result();
        }
        if (!request.persons_own())
            return answer.fail(openas::error_code::refused, "roles are a person's to define and give: an agent asks its person", openas::exit_code::failed);
        if (operation == "workbench.role.define") {
            auto read = meng::agent::read_role(request["role"].dump());
            if (!read) return wrong(std::format("`role`: {}", read.error()));
            const auto before = roles.defined.find(read->name);
            const std::string undo = before == roles.defined.end() ? std::format(R"({{"op":"workbench.role.remove","name":{}}})", json_text(read->name))
                                                                   : std::format(R"({{"op":"workbench.role.define","role":{}}})", meng::agent::write_role(*before->second));
            const std::string name = read->name;
            roles.defined.insert_or_assign(name, std::make_shared<const meng::agent::Role>(std::move(*read)));
            answer.changed(std::format("roles/{}", name), "", before == roles.defined.end() ? "insert" : "set");
            answer.undo(undo);
            answer.data(std::format(R"({{"role":{},"undo":{}}})", meng::agent::json_of(*roles.defined.at(name)), undo));
            answer.result();
            return impl.changed(operation);
        }
        if (operation == "workbench.role.remove") {
            const std::string name = request["name"].text().value_or("");
            const auto found = roles.defined.find(name);
            if (found == roles.defined.end()) return answer.fail(openas::error_code::not_found, std::format("no role `{}` here", name), openas::exit_code::failed);
            if (std::ranges::any_of(roles.held, [&](const auto& held) { return held.second == name; }))
                return answer.fail(openas::error_code::refused, std::format("`{}` is held: take it from its participants first (workbench.role.set with \"\")", name),
                                   openas::exit_code::failed);
            const std::string undo = std::format(R"({{"op":"workbench.role.define","role":{}}})", meng::agent::write_role(*found->second));
            roles.defined.erase(found);
            answer.changed(std::format("roles/{}", name), "", "remove");
            answer.undo(undo);
            answer.data(std::format(R"({{"removed":{},"undo":{}}})", json_text(name), undo));
            answer.result();
            return impl.changed(operation);
        }
        const std::string given = request["participant"].text().value_or("");
        const auto named = openas::parse(given);
        if (!named) return wrong("`participant` is an actor as openas writes one (`agent:helper`)");
        const std::string role = request["role"].text().value_or("");
        if (!role.empty() && !roles.defined.contains(role)) {
            std::string listed;
            for (const auto& [name, kept] : roles.defined) listed += (listed.empty() ? "" : ", ") + name;
            return answer.fail(openas::error_code::not_found, std::format("no role `{}` here (defined: {})", role, listed.empty() ? std::string("none") : listed),
                               openas::exit_code::failed, std::format("[{}]", meng::agent::way_out("the roles here", R"({"op":"workbench.roles"})")));
        }
        const std::string who = openas::short_form(*named);
        const auto before = roles.held.find(who);
        const std::string was = before == roles.held.end() ? std::string() : before->second;
        if (role.empty()) roles.held.erase(who);
        else roles.held.insert_or_assign(who, role);
        const std::string undo = std::format(R"({{"op":"workbench.role.set","participant":{},"role":{}}})", json_text(who), json_text(was));
        answer.changed(std::format("participants/{}", who), "role", "set", json_text(role));
        answer.undo(undo);
        answer.data(std::format(R"({{"participant":{},"role":{},"undo":{}}})", json_text(who), json_text(role), undo));
        answer.result();
        return impl.changed(operation);
    }
    if (operation == "workbench.policy.get" || operation == "workbench.policy.set" || operation == "workbench.stop" || operation == "workbench.participants" ||
        operation == "workbench.grant" || operation == "workbench.grants" || operation == "workbench.revoke") {
        const Governance& rule = impl.governance;
        if (!rule.access || !rule.levels)
            return answer.fail(openas::error_code::not_found, "this workbench governs no agents (its host gave it no access)", openas::exit_code::failed);
        namespace control = meng::agent::control;
        if (operation == "workbench.policy.get") {
            const auto state = rule.access->effective();
            answer.data(std::format(R"({{"policy":{},"mode":{},"cap":{}}})", control::write_levels(*rule.levels), json_text(control::mode_name(state.mode)),
                                    json_text(control::cap_name(state.cap))));
            return answer.result();
        }
        if (operation == "workbench.policy.set") {
            const auto level = control::parse_level(request["level"].text().value_or(""));
            const std::string agent = request["agent"].text().value_or("");
            if (!level) return wrong("`level` is one of observe, propose, edit, open");
            const auto named = agent.empty() ? std::optional<openas::Actor>() : openas::parse(agent);
            if (!agent.empty() && !named) return wrong("`agent` is an actor as openas writes one (`agent:helper`)");
            const control::Level before = named ? rule.levels->of(*named) : rule.levels->level;
            // Raised by a person alone (or the project's file): an agent lowers, never raises.
            if (static_cast<int>(*level) > static_cast<int>(before) && !request.persons_own())
                return answer.fail(openas::error_code::refused, std::format("only a person raises a level ({} to {}): an agent may lower its own", control::level_name(before),
                                                                            control::level_name(*level)),
                                   openas::exit_code::failed);
            const std::string undo = std::format(R"({{"op":"workbench.policy.set","level":"{}"{}}})", control::level_name(before),
                                                 agent.empty() ? std::string() : std::format(",\"agent\":{}", json_text(agent)));
            mlibs::log::log(mlibs::log::Level::info, "studio.policy",
                            std::format("{} set {} to {} (was {})", openas::format(request.actor), agent.empty() ? std::string("every agent") : agent, control::level_name(*level),
                                        control::level_name(before)),
                            std::source_location::current());
            if (agent.empty()) {
                rule.levels->level = *level;
                rule.access->set_policy(control::policy_of(*level, rule.levels->merges));
            } else {
                rule.levels->agents[openas::short_form(*named)] = *level;
            }
            answer.changed(agent.empty() ? std::string("policy") : std::format("policy/{}", agent), "level", "set", json_text(control::level_name(*level)));
            answer.undo(undo);
            answer.data(std::format(R"({{"level":"{}","agent":{},"undo":{}}})", control::level_name(*level), json_text(agent), undo));
            answer.result();
            return impl.changed(operation);
        }
        // Grants (openas §5): given by a person alone (§5.4), listed with their use, taken back by their number.
        if (operation == "workbench.grants") {
            std::string out = "{\"grants\":[";
            for (const control::Given& given : rule.access->given())
                out += std::format(R"({}{{"grant":{},"text":{},"actor":{},"ran":{},"approval":{}}})", out.size() > 11 ? "," : "", given.number,
                                   json_text(openas::format(given.grant)), json_text(openas::short_form(given.grant.actor)), given.ran, given.grant.answers ? "true" : "false");
            answer.data(out + "]}");
            return answer.result();
        }
        if (operation == "workbench.grant") {
            if (!request.persons_own())
                return answer.fail(openas::error_code::refused, "a grant is given by a person (openas §5.4): an agent asks its person, or works within what it has",
                                   openas::exit_code::failed);
            const std::string text = request["grant"].text().value_or("");
            const auto grant = openas::parse_grant(text);
            if (!grant)
                return wrong(std::format("`{}` is no grant: actor=effect[@operations][#places][|until=YYYY-MM-DDThh:mm:ssZ][|runs=N][|answers=actor] (openas §5.5)", text));
            if (!rule.access->effective().cap.allows(grant->effect))
                return answer.fail(openas::error_code::refused,
                                   std::format("{} reaches above the cap {}: a grant reaches no higher (openas §5.4)", openas::name(grant->effect), control::cap_name(rule.access->effective().cap)),
                                   openas::exit_code::failed);
            const std::uint64_t number = rule.access->give(*grant);
            const std::string undo = std::format(R"({{"op":"workbench.revoke","grant":{}}})", number);
            mlibs::log::log(mlibs::log::Level::info, "studio.policy", std::format("{} gave grant {}: {}", openas::format(request.actor), number, openas::format(*grant)),
                            std::source_location::current());
            answer.changed(std::format("grants/{}", number), "grant", "insert", json_text(openas::format(*grant)));
            answer.undo(undo);
            answer.data(std::format(R"({{"grant":{},"text":{},"undo":{}}})", number, json_text(openas::format(*grant)), undo));
            answer.result();
            return impl.changed(operation);
        }
        if (operation == "workbench.revoke") {
            const auto number = request["grant"].integer();
            if (!number || *number < 1) return wrong("`grant` is a grant's number, as workbench.grants lists it");
            const auto given = rule.access->given();
            const auto found = std::ranges::find(given, static_cast<std::uint64_t>(*number), &control::Given::number);
            if (found == given.end()) return missing(std::format("no grant {} here (ask workbench.grants)", *number));
            if (!request.persons_own() && !openas::acts_for(request.actor, found->grant.actor))
                return answer.fail(openas::error_code::refused, std::format("grant {} is {}'s: a person takes it back, or the agent it was given to", *number,
                                                                            openas::short_form(found->grant.actor)),
                                   openas::exit_code::failed);
            (void)rule.access->revoke(static_cast<std::uint64_t>(*number));
            const std::string undo = std::format(R"({{"op":"workbench.grant","grant":{}}})", json_text(openas::format(found->grant)));
            mlibs::log::log(mlibs::log::Level::info, "studio.policy", std::format("{} took back grant {}", openas::format(request.actor), *number), std::source_location::current());
            answer.changed(std::format("grants/{}", *number), "grant", "remove");
            answer.undo(undo);
            answer.data(std::format(R"({{"revoked":{},"undo":{}}})", *number, undo));
            answer.result();
            return impl.changed(operation);
        }
        if (operation == "workbench.stop") {
            // Everything given to agents taken back at once: every agent at observe (its own level too), grants, standing
            // approvals, claims, transactions under way. A person raises the level again; the stop has no undo.
            const std::string by = openas::format(request.actor);
            mlibs::log::log(mlibs::log::Level::warning, "studio.policy", std::format("{} stopped every agent", by), std::source_location::current());
            rule.levels->level = control::Level::observe;
            rule.levels->agents.clear();
            rule.access->set_policy(control::policy_of(control::Level::observe, rule.levels->merges));
            rule.access->revoke_all();
            if (rule.approvals) rule.approvals->stop(by);
            if (rule.claims) rule.claims->clear();
            if (rule.changes) rule.changes->take_over_all(by);
            // (No change of the design: in nobody's undo. The facts have it.)
            answer.data(std::format(R"({{"stopped":true,"by":{},"level":"observe"}})", json_text(by)));
            answer.result();
            return impl.changed(operation);
        }
        // workbench.participants: who has been here, each with their level, selection, pointer, focus, claims and what waits.
        std::set<std::string> seen;
        if (rule.facts)
            for (const meng::agent::Fact& fact : rule.facts->read({.limit = 256})) seen.insert(openas::short_form(fact.actor));
        for (const meng::agent::Participant& one : rule.presence->all()) seen.insert(one.actor);
        for (const auto& [participant, view] : impl.views) seen.insert(openas::parse(participant) ? openas::short_form(*openas::parse(participant)) : participant);
        const double now = rule.clock ? rule.clock() : 0;
        std::string out = "{\"participants\":[";
        bool comma = false;
        for (const std::string& who : seen) {
            const auto actor = openas::parse(who);
            if (!actor) continue;
            std::string held = "[";
            if (rule.claims)
                for (const meng::agent::Claim& claim : rule.claims->held(now))
                    if (openas::parse(claim.actor) && openas::short_form(*openas::parse(claim.actor)) == who)
                        held += std::format("{}{{\"part\":{},\"property\":{},\"subtree\":{},\"intent\":{}}}", held.size() > 1 ? "," : "", json_text(claim.part), json_text(claim.property),
                                            claim.subtree, json_text(claim.intent));
            held += "]";
            const std::size_t waiting = rule.approvals ? rule.approvals->list(who, true).size() : 0;
            const bool person = actor->kind == openas::Kind::person;
            const auto role = rule.roles ? rule.roles->of(*actor) : nullptr;
            // Where they point and what they have selected (D-419): a person's is theirs (D-148), read by a person, in
            // development, or once they agree (`presence`).
            const bool theirs = person && who != openas::short_form(request.actor) && request.actor.kind != openas::Kind::person &&
                                !(rule.access && rule.access->effective().development_grant);
            std::string pointer = "null";
            if (const meng::agent::Participant* one = rule.presence->of(who); one && one->pointer && !theirs)
                pointer = std::format(R"({{"subject":{},"at":{},"doing":{},"age":{:.3f}}})", json_text(one->pointer->target.subject), json_text(one->pointer->target.at),
                                      json_text(one->pointer->doing), std::max(0.0, now - one->pointed));
            std::string focus = "null";
            if (const meng::agent::Participant* one = rule.presence->of(who); one && one->focus && !theirs)
                focus = std::format(R"({{"subject":{},"at":{}}})", json_text(one->focus->subject), json_text(one->focus->at));
            out += std::format(R"({}{{"actor":{},"kind":{},"role":{},"level":{},"selection":{},"selected_in":{},"pointer":{},"focus":{},"claims":{},"waiting":{}}})", comma ? "," : "", json_text(who),
                               json_text(openas::name(actor->kind)), role ? json_text(role->name) : std::string("null"),
                               person ? std::string("null") : json_text(control::level_name(rule.levels->of(*actor))), theirs ? std::string("[]") : strings_json(selection(who)),
                               theirs ? std::string("\"\"") : json_text(selected_in(who)), pointer,
                               focus, held, waiting);
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (operation == "workbench.view.get") {
        const std::string whose = request["participant"].text().value_or(participant);
        const auto found = impl.views.find(whose);
        const View view = found == impl.views.end() ? View{} : found->second;
        answer.data(std::format(R"({{"participant":{},"area":{},"x":{},"y":{},"zoom":{}}})", json_text(whose), json_text(view.area), view.x, view.y, view.zoom));
        return answer.result();
    }
    if (operation == "workbench.view.set") {
        View& view = impl.views[participant];
        const View was = view;
        if (const auto area = request["area"].text()) {
            Layout copy = impl.layout;
            if (!area->empty() && !find_area(copy, *area)) return missing(std::format("no area `{}` here", *area));
            view.area = *area;
        }
        view.x = request["x"].number().value_or(view.x);
        view.y = request["y"].number().value_or(view.y);
        view.zoom = request["zoom"].number().value_or(view.zoom);
        if (!(view.zoom > 0)) {
            view = was;
            return wrong("`zoom` is above 0");
        }
        const std::string undo = std::format(R"({{"op":"workbench.view.set","area":{},"x":{},"y":{},"zoom":{}}})", json_text(was.area), was.x, was.y, was.zoom);
        return looked(std::format(R"("participant":{},"area":{},"x":{},"y":{},"zoom":{})", json_text(participant), json_text(view.area), view.x, view.y, view.zoom), undo);
    }
    if (operation == "workbench.plugin.list") {
        std::string out = "{\"plugins\":[";
        bool comma = false;
        for (const PluginEntry* entry : impl.plugins->plugins()) {
            out += std::format("{}{{\"name\":{},\"version\":{},\"role\":{},\"tier\":{},\"state\":{},\"code\":\"{:016x}\",\"usage\":{}{}}}", comma ? "," : "",
                               json_text(entry->manifest.name), json_text(version_text(entry->manifest.version)), json_text(role_name(entry->manifest.role)),
                               json_text(tier_name(entry->manifest.tier)), json_text(state_name(entry->state)), entry->code, usage_json(entry->usage),
                               entry->why.empty() ? std::string() : std::format(",\"why\":{}", json_text(entry->why)));
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (operation == "workbench.plugin.describe" || operation == "workbench.plugin.enable" || operation == "workbench.plugin.disable" ||
        operation == "workbench.plugin.reload") {
        const std::string name = request["name"].text().value_or("");
        const PluginEntry* entry = impl.plugins->find(name);
        if (!entry)
            return answer.fail(openas::error_code::not_found, std::format("no plugin `{}` is here", name), openas::exit_code::failed,
                               std::format("[{}]", meng::agent::way_out("the plugins here", R"({"op":"workbench.plugin.list"})")));
        if (operation == "workbench.plugin.describe") {
            const Manifest& manifest = entry->manifest;
            std::string editors;
            for (const EditorContribution& editor : manifest.editors) editors += std::format("{}{{\"id\":{},\"opens\":{}}}", editors.empty() ? "" : ",", json_text(editor.id), strings_json(editor.opens));
            // What else it brings, each where it has some.
            std::string brings;
            const auto listed = [&brings](std::string_view member, const auto& from, auto&& written) {
                std::string out;
                for (const auto& each : from) out += (out.empty() ? "" : ",") + written(each);
                if (!out.empty()) brings += std::format(",\"{}\":[{}]", member, out);
            };
            listed("panels", manifest.panels, [](const PanelContribution& panel) { return std::format(R"({{"id":{},"place":{}}})", json_text(panel.id), json_text(panel.place)); });
            listed("cards", manifest.cards, [](const CardContribution& card) { return json_text(card.id); });
            listed("widgets", manifest.widgets, [](const WidgetContribution& widget) { return json_text(widget.type); });
            if (!manifest.bar.empty()) brings += std::format(R"(,"bar":{})", json_text(manifest.bar));
            listed("settings", manifest.settings, [](const Setting& setting) { return std::format(R"({{"name":{},"type":{},"default":{}}})", json_text(setting.name), json_text(setting.type), setting.value.empty() ? "null" : setting.value); });
            listed("importers", manifest.importers, [](const std::string& format) { return json_text(format); });
            listed("exporters", manifest.exporters, [](const std::string& format) { return json_text(format); });
            listed("languages", manifest.messages, [](const auto& words) { return json_text(words.first); });
            listed("requires", manifest.requirements, [](const Requirement& needed) { return json_text(std::format("{}@{}", needed.name, needed.range)); });
            answer.data(std::format(R"({{"name":{},"summary":{},"version":{},"role":{},"tier":{},"base":{},"design":{},"state":{},"author":{},"effects":{},"editors":[{}],"kinds":{},"operations":{}{},"code":"{:016x}","usage":{},"why":{},"service":{}}})",
                                    json_text(manifest.name), json_text(manifest.summary), json_text(version_text(manifest.version)), json_text(role_name(manifest.role)),
                                    json_text(tier_name(manifest.tier)), json_text(manifest.base), json_text(manifest.design), json_text(state_name(entry->state)), json_text(entry->author()),
                                    strings_json(manifest.effects), editors, strings_json(manifest.kinds), strings_json(manifest.operations), brings, entry->code,
                                    usage_json(entry->usage), entry->why.empty() ? std::string("null") : json_text(entry->why), service_json(entry->service)));
            return answer.result();
        }
        const PluginState was = entry->state;
        std::expected<void, std::string> done;
        std::string undo = "null";
        // What runs here that this user has not agreed to is a person's decision (D-455): a plugin found in a project or
        // a directory, whatever its manifest names as its author, and a service whose code is another than agreed to.
        const bool runs = operation == "workbench.plugin.enable" ? was == PluginState::found : operation == "workbench.plugin.reload" && entry->manifest.tier == Tier::service && was != PluginState::found;
        if (runs && !impl.plugins->agreed(name)) {
            const Manifest& manifest = entry->manifest;
            // Who is said to have written it is only ever a reason to ask more: a claim lets nothing through.
            const auto author = entry->author().empty() ? std::nullopt : openas::parse(entry->author());
            const bool agents = author && author->kind != openas::Kind::person;
            const bool service = manifest.tier == Tier::service;
            const std::string why =
                service ? std::format("`{}` is a program (`{}`) that would run on this machine in the project's directory, {}: a person decides", name, manifest.entry,
                                      std::ranges::contains(manifest.effects, "external") ? "and reach the network" : "without the network")
                        : std::format("`{}` was found here{} and declares the effects {}: enabling it is a person's decision", name,
                                      agents ? std::format(", written by {},", openas::short_form(*author)) : std::string(), strings_json(manifest.effects));
            const Yes yes{.why = why,
                          .again = std::format(R"({{"op":"{}","name":{},"answer":"yes"}})", operation, json_text(name)),
                          .look = meng::agent::way_out("what it declares, for the person to read", std::format(R"({{"op":"workbench.plugin.describe","name":{}}})", json_text(name))),
                          .about = name,
                          // Their own request is the yes, but where it is a program's run or an agent's work: then they are asked.
                          .asks_them = service || agents,
                          .unbooked = service ? openas::error_code::needs_answer : openas::error_code::refused};
            if (!persons_yes(request, answer, impl.governance, yes)) return;
            if (auto kept = impl.plugins->agree(name); !kept) return answer.fail(openas::error_code::refused, kept.error(), openas::exit_code::failed);
        }
        if (operation == "workbench.plugin.enable") {
            done = impl.plugins->enable(name);
            if (was == PluginState::found) undo = std::format(R"({{"op":"workbench.plugin.disable","name":{}}})", json_text(name));
        } else if (operation == "workbench.plugin.disable") {
            done = impl.plugins->disable(name);
            if (was == PluginState::enabled || was == PluginState::active) undo = std::format(R"({{"op":"workbench.plugin.enable","name":{}}})", json_text(name));
        } else {
            done = impl.plugins->reload(name);
        }
        if (!done) return answer.fail(openas::error_code::failed, done.error());
        answer.changed(std::format("plugins/{}", name), "state", "set");
        if (undo != "null") answer.undo(undo);
        answer.data(std::format(R"({{"name":{},"state":{},"undo":{}}})", json_text(name), json_text(state_name(impl.plugins->find(name)->state)), undo));
        answer.result();
        return impl.changed(operation);
    }
    if (operation == "workbench.status") {
        answer.data(status_of(*this));
        return answer.result();
    }
    if (operation == "workbench.shared") {
        answer.data(impl.sharing ? impl.sharing() : std::string(R"({"role":"none"})"));
        return answer.result();
    }
    if (operation == "workbench.saved" || operation == "workbench.save") {
        if (!impl.keeping) return answer.fail(openas::error_code::not_found, "nothing here says how this workbench's files are kept (the program that opened it did not)", openas::exit_code::failed);
        if (operation == "workbench.save" && impl.keeping->save) impl.keeping->save();
        const Unsaved left = impl.keeping->unsaved ? impl.keeping->unsaved() : Unsaved{};
        answer.data(std::format(R"({{"where":{},"unsaved":{}{}}})", json_text(impl.keeping->where), left.files, left.why.empty() ? std::string() : std::format(",\"why\":{}", json_text(left.why))));
        return answer.result();
    }
    if (operation == "workbench.settings.get") {
        const auto wanted = request["name"].text();
        std::string out = "{\"settings\":[";
        bool comma = false;
        for (const Declared& setting : impl.declared_settings()) {
            if (wanted && *wanted != setting.name) continue;
            out += std::format("{}{{\"name\":{},\"type\":{},\"value\":{},\"default\":{}", comma ? "," : "", json_text(setting.name), json_text(setting.type), setting.value, setting.initial);
            if (!setting.doc.empty()) out += std::format(",\"doc\":{}", json_text(setting.doc));
            if (!setting.values.empty()) {
                out += ",\"values\":[";
                for (std::size_t index = 0; index < setting.values.size(); ++index) out += std::format("{}{}", index ? "," : "", json_text(setting.values[index]));
                out += "]";
            }
            out += "}";
            comma = true;
        }
        answer.data(out + "]}");
        return answer.result();
    }
    if (operation == "workbench.settings.set") {
        const std::string name = request["name"].text().value_or("");
        const auto settings = impl.declared_settings();
        const auto setting = std::ranges::find(settings, name, &Declared::name);
        if (setting == settings.end()) return missing(std::format("no setting `{}` is here: ask workbench.settings.get", name));
        const auto value = request["value"];
        const std::string& type = setting->type;
        const bool fits = type == "boolean" ? value.is_boolean()
                          : type == "integer" ? value.is_integer()
                          : type == "number" || type == "duration" ? value.is_number() && (type != "duration" || *value.number() >= 0)
                          : type == "text" || type == "color" || type == "choice" || type == "reference" ? value.is_string()
                                                                                                    : true;
        if (!fits) return wrong(std::format("`{}` is a {}: {} is not one", name, type, value.dump()));
        if (!setting->values.empty() && !std::ranges::contains(setting->values, value.text().value_or(""))) {
            std::string words;
            for (const std::string_view word : setting->values) words += std::format("{}{}", words.empty() ? "" : ", ", word);
            return wrong(std::format("`{}` is one of {}: {} is none of them", name, words, value.dump()));
        }
        if (name == "window.bar" && !value.text().value_or("").empty()) {
            const PluginEntry* const its = impl.plugins->find(*value.text());
            if (!its || its->manifest.bar.empty()) {
                std::string have;
                for (const PluginEntry* each : impl.plugins->plugins())
                    if (!each->manifest.bar.empty()) have += std::format("{}`{}`", have.empty() ? "" : ", ", each->manifest.name);
                return wrong(std::format("`{}` names a plugin that has a bar ({}), or none (\"\": the program's own): {} is not one", name, have.empty() ? std::string_view("none here has") : std::string_view(have), value.dump()));
            }
        }
        if (name == "participants.pace" && !(*value.number() > 0)) return wrong(std::format("`{}` is above 0 (1: as it is): {} is not", name, value.dump()));
        if (name == "participants.acts") {
            if (!value.is_object()) return wrong(std::format("`{}` is a table of acts, an object: {} is not one", name, value.dump()));
            if (impl.reads_acts) {
                std::string said;
                for (const ActsFault& fault : impl.reads_acts(value.dump()))
                    said += std::format("{}{}: {}{}{}", said.empty() ? "" : "; ", fault.pointer, fault.message, fault.hint.empty() ? "" : " — ", fault.hint);
                if (!said.empty()) return wrong(std::format("`{}`: {}", name, said));
            }
        }
        if (setting->persons) {
            const Yes yes{.why = std::format("`{}` is the person's own setting: a participant other than a person asks them", name),
                          .again = std::format(R"({{"op":"workbench.settings.set","name":{},"value":{}}})", json_text(name), value.dump()),
                          .look = meng::agent::way_out("the setting as it stands", std::format(R"({{"op":"workbench.settings.get","name":{}}})", json_text(name))),
                          .about = name,
                          .asks_them = false,
                          .unbooked = openas::error_code::needs_answer};
            if (!persons_yes(request, answer, impl.governance, yes)) return;
        }
        const std::string undo = std::format(R"({{"op":"workbench.settings.set","name":{},"value":{}}})", json_text(name), setting->value);
        impl.settings[name] = value.dump();
        answer.changed(std::format("settings/{}", name), {}, "set", value.dump());
        answer.undo(undo);
        answer.data(std::format(R"({{"name":{},"value":{},"undo":{}}})", json_text(name), value.dump(), undo));
        answer.result();
        return impl.changed(operation);
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not served here", operation));
}

}  // namespace mstudio
