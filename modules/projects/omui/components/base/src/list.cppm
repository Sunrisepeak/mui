// omui.ui.base:list — a list of a model's rows, virtualised (spec S-7):
// only the rows in view (and a few beyond) are nodes; the rest are stated by
// the semantic tree all the same, offscreen, and an action on one brings it
// into view first. A window that only moves keeps the rows it has and builds the
// ones that come into view; what a row shows besides its own data, it binds (as
// in `each`): a signal the builder reads rebuilds every row when it changes. Rows keep their
// measured heights; Tab enters at one item and arrows walk the rest (a roving focus); selection is
// none, single or multiple, with `selected` two-way.
//
//     omui::list_view({.id = "notes", .model = "notes", .selectable = omui::ListSelectable::single,
//                      .height = 300},
//                     [](const omui::Row& r, std::size_t) { return omui::text({.text =
//                     omui::Model::label_of(r)}); });
export module omui.ui.base:list;

import std;
import omui.core;
import omui.view;
import :parts;
import :list_contract;

export namespace omui {

class List : public ListContract<List> {
public:
    static constexpr bool clips = true;

    using ItemFn = std::function<Element(const Row&, std::size_t)>;
    ItemFn item;  // how a row is shown (list_view sets it); else its label

    void mounted();
    void prop_changed(ListProp p);
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    [[nodiscard]] Point scroll_offset() const { return {0, offset_}; }
    [[nodiscard]] std::vector<Element> compose();
    bool on_event(EventContext& ctx, const InputEvent& e);
    void laid_out();
    void paint_over(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    // Changes with its rows and its selection, not with its scrolling: the semantic tree reads its items again only then.
    [[nodiscard]] std::uint64_t items_revision() const;
    bool reveal(std::string_view key);

    ActResult scroll_to(ActContext& ctx, const ScrollToArgs& args);
    ActResult next(ActContext& ctx);
    ActResult previous(ActContext& ctx);

    void activate_row(const std::string& key);
    [[nodiscard]] std::pair<std::size_t, std::size_t> window() const noexcept { return {first_, last_}; }

private:
    [[nodiscard]] std::size_t rows() const noexcept { return model_ ? model_->size() : 0; }
    [[nodiscard]] float height_of(std::size_t i) const;
    [[nodiscard]] float top_of(std::size_t i) const;
    [[nodiscard]] float total() const { return top_of(rows()); }
    [[nodiscard]] float viewport() const;
    [[nodiscard]] std::size_t index_at(float y) const;
    void sum_heights() const;                  // the tree made, where the rows or the estimate changed
    void add_over(std::size_t i, double by) const;  // row `i` that much higher than the tree has it
    bool update_window();  // the window follows the offset and the viewport
    void scroll(float to);
    // Scrolls the least that shows row i; true when it moved.
    bool show(std::size_t i);
    ActResult step(int by);
    void bind_model();
    // The node of row i, as an element: what `compose` makes where no node of it is kept.
    [[nodiscard]] Element row_element(std::size_t i);
    // The window moved (a scroll, a measured height, a reveal) and nothing a row shows changed: its
    // rows are kept.
    void recompose_moved();

    Model*                                 model_ = nullptr;
    Watch                                  watch_;
    float                                  offset_ = 0;
    std::size_t                            first_ = 0, last_ = 0;  // the materialised rows [first, last)
    mutable std::uint64_t                  items_revision_ = 0;     // 0: to be made
    mutable std::uint64_t                  rows_seen_ = 0;          // the model's revision it is of
    std::string                            current_;  // the item Tab enters at
    std::string                            revealing_;  // kept in view while measured heights settle
    std::unordered_map<std::string, float> heights_;
    // Where the rows are: each the estimate high but where it measured otherwise, those differences summed in a
    // Fenwick tree (1-based), so a row measured and a row's top asked for cost the logarithm of the rows.
    mutable std::vector<double>            over_;
    mutable bool                           tops_stale_ = true;
    // Rows are built in an epoch, said on each of them; a compose that is not for a moved window
    // alone begins another.
    std::uint64_t epoch_ = 0;
    bool moved_only_ = false;
};

// An item of a list: the row's view inside, selection and focus on it.
class ListItem {
public:
    static constexpr std::string_view name = "list_item";
    static constexpr Role role = Role::list_item;

    void mount(Services& s, NodeId n) { services_ = &s, node_ = n; }
    bool set_prop(std::string_view k, const Value& v);
    [[nodiscard]] Value get_prop(std::string_view k) const;
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;

private:
    Services*   services_ = nullptr;
    NodeId      node_;
    std::string key_;
    bool selected_ = false;
    std::uint64_t built_ = 0;  // the list's epoch it was built in…
    bool current_ = false;     // … and whether it was the one Tab enters at
};

// A list whose items `item` makes from its model's rows.
[[nodiscard]] Element list_view(ListOptions options, List::ItemFn item, std::source_location where = std::source_location::current());

}  // namespace omui
