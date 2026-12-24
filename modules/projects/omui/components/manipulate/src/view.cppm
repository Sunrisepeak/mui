// omui.ui.manipulate:view — the manipulator's behaviour.
export module omui.ui.manipulate:view;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :geometry;
import :items;
import :manipulator_contract;

export namespace omui {

// The manipulator as a type a view document may name.
void register_manipulator();

class Manipulator : public ManipulatorContract<Manipulator> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(ManipulatorProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);
    // The items a drag holds (S-14): an agent's change to another is not the person's hand's concern.
    [[nodiscard]] std::vector<std::string> held_items() const;

    ActResult select(ActContext& ctx, const SelectArgs& args);
    ActResult select_all(ActContext& ctx);
    ActResult select_in(ActContext& ctx, const SelectInArgs& args);
    ActResult next_item(ActContext& ctx);
    ActResult previous_item(ActContext& ctx);
    ActResult deselect(ActContext& ctx);
    // Escape where nothing is chosen is for what is around it.
    [[nodiscard]] bool takes_key(std::string_view action) const { return action != "deselect" || !props.selected.empty(); }
    ActResult transform(ActContext& ctx, const TransformArgs& args);
    ActResult move_by(ActContext& ctx, const MoveByArgs& args);
    ActResult set_bounds(ActContext& ctx, const SetBoundsArgs& args);
    ActResult resize(ActContext& ctx, const ResizeArgs& args);
    ActResult align(ActContext& ctx, const AlignArgs& args);
    ActResult distribute(ActContext& ctx, const DistributeArgs& args);

    // The boxes as they are now, and what their value said was wrong (empty: nothing).
    [[nodiscard]] const std::vector<manipulate::Item>& model() const noexcept { return items_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    // The ids chosen, in the order of the items.
    [[nodiscard]] std::vector<std::string> chosen() const;
    // Where a handle of the chosen box (or the chosen boxes' union) is, in the node's coordinates; none for no choice,
    // or a handle the choice has not (the union of several has no resize handles).
    [[nodiscard]] std::optional<Point> handle_at(manipulate::Handle handle) const;
    // The guides a gesture shows now (none outside one).
    [[nodiscard]] const std::vector<manipulate::Guide>& guides() const noexcept { return gesture_.guides; }

    static constexpr float handle_size = 8, hit_slack = 3;

    // How the boxes' units lie in the node (`fit`): a node point is a unit point × scale + the offset.
    struct Mapping {
        double scale = 1, x = 0, y = 0;
    };
    [[nodiscard]] Mapping mapping() const noexcept;
    // A box where it is drawn in the node, and a node point in the boxes' units.
    [[nodiscard]] Rect drawn_rect(const manipulate::Box& box) const noexcept;
    [[nodiscard]] manipulate::Vec units_of(Point point) const noexcept;

private:
    void read();
    void changed();
    // Boxes as drawn: with a gesture under way, its preview.
    [[nodiscard]] const std::vector<manipulate::Item>& shown() const noexcept { return gesture_.active ? gesture_.preview : items_; }
    [[nodiscard]] manipulate::Targets targets_without(std::span<const std::string> moving) const;
    [[nodiscard]] std::optional<manipulate::Box> frame() const;
    [[nodiscard]] std::vector<manipulate::Line> user_guides() const;
    [[nodiscard]] const manipulate::Item* find(std::string_view id) const noexcept;
    void choose(std::vector<std::string> ids);
    // Every edit, made of boxes' new places: applied, handed out, and answered with how it is taken back.
    ActResult apply(std::string what, std::vector<manipulate::Change> changes);
    [[nodiscard]] std::vector<manipulate::Item> chosen_items() const;
    [[nodiscard]] std::optional<manipulate::Handle> handle_hit(Point at) const;
    [[nodiscard]] const manipulate::Item* body_hit(Point at) const;
    void begin(manipulate::Handle handle, Point at, std::vector<std::string> ids, std::string what);
    void drag_to(Point at, Modifiers mods);
    void finish(bool commit);
    ActResult step(int direction);
    void chosen_by(const Actor* who);

    enum class What : std::uint8_t { none, move, resize, marquee };
    // A gesture under way: what it is, where it began, the boxes it moves as they were and as they would be.
    struct Gesture {
        bool                           active = false;
        What                           what = What::none;
        manipulate::Handle             handle = manipulate::Handle::move;
        Point                          from{};
        manipulate::Box                start;              // the moving boxes' union (the one box, for a resize)
        std::vector<manipulate::Item>  original, preview;  // every item, as it was and as it would be
        std::vector<std::string>       moving;             // the ids that move
        manipulate::Targets            targets;
        std::vector<manipulate::Guide> guides;
        manipulate::Box                marquee;
        std::vector<std::string>       kept;               // the choice a marquee adds to (shift)
        std::vector<std::string>       taken;              // the boxes a marquee has now
        bool                           moved = false;
    };

    std::vector<manipulate::Item> items_;
    std::string                   problem_;
    Gesture                       gesture_;
    std::optional<std::string>    hovered_;
    mutable Size                  drawn_{};
};

}  // namespace omui
