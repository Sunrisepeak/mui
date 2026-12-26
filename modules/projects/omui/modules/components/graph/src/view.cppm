// omui.ui.graph:view — the graph editor's behaviour.
export module omui.ui.graph:view;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import omui.ui.canvas;
import :graph_editor_contract;
import :model;

export namespace omui {

class GraphEditor : public GraphEditorContract<GraphEditor> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(GraphEditorProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);
    [[nodiscard]] std::vector<std::string> held_items() const;  // the node a person's drag moves or draws from

    ActResult select(ActContext& ctx, const Value& item);
    ActResult deselect(ActContext& ctx);
    // Escape where nothing is chosen is for what is around it.
    [[nodiscard]] bool takes_key(std::string_view action) const { return action != "deselect" || !props.selected.empty(); }
    ActResult move_node(ActContext& ctx, const MoveNodeArgs& args);
    ActResult add_node(ActContext& ctx, const Value& node);
    ActResult remove_node(ActContext& ctx, const Value& node);
    ActResult connect(ActContext& ctx, const ConnectArgs& args);
    ActResult disconnect(ActContext& ctx, const Value& edge);
    ActResult relabel(ActContext& ctx, const RelabelArgs& args);
    ActResult set_graph(ActContext& ctx, const Value& graph);
    ActResult layout(ActContext& ctx);
    ActResult delete_selected(ActContext& ctx);
    ActResult next_item(ActContext& ctx);
    ActResult previous_item(ActContext& ctx);
    ActResult nudge(ActContext& ctx, const NudgeArgs& args);
    ActResult zoom_by(ActContext& ctx, const ZoomByArgs& args);
    ActResult pan(ActContext& ctx, const PanArgs& args);
    ActResult fit(ActContext& ctx);

    // The graph as it is now (its unplaced nodes laid out), and what its value said was wrong (empty: nothing).
    [[nodiscard]] const graph::Graph& model() const noexcept { return graph_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    [[nodiscard]] graph::Direction direction() const noexcept;
    // The camera the view is seen through (omui.ui.canvas's), and a graph point's place on screen in the node's
    // coordinates as it was last laid out, and back.
    [[nodiscard]] world::Camera camera() const noexcept;
    [[nodiscard]] Point screen_of(graph::Vec at) const noexcept;
    [[nodiscard]] graph::Vec graph_at(Point screen) const noexcept;
    // Where a node's middle, a port (`node.<id>` with `port` and `output`) or an edge's middle is on screen.
    [[nodiscard]] std::optional<Point> position_of(std::string_view address) const;
    [[nodiscard]] std::optional<Point> port_on_screen(std::string_view node, std::string_view port, bool output) const;

private:
    void read();
    void changed();
    // What a view of the whole graph holds: found once for the graph as it is.
    [[nodiscard]] graph::Bounds extent() const noexcept;
    [[nodiscard]] const graph::Graph& shown() const noexcept { return drag_.moving ? preview_ : graph_; }
    // Applies one edit, gives the graph out (the property, `edited`) and answers how it is taken back.
    ActResult edited(std::string what, std::string item, graph::Graph after, std::string undo_action, Value undo_args);
    ActResult restore_by(std::string what, std::string item, graph::Graph after);  // undone by set_graph of what was
    ActResult put_node(std::string_view id, double x, double y, bool snapped);
    ActResult take_node(std::string_view id);
    ActResult take_edge(std::string_view id);
    ActResult put_edge(std::string_view from, std::string_view to, std::string_view label);
    ActResult put_label(std::string_view item, std::string_view label);
    [[nodiscard]] std::string why_not(const graph::Node* node) const;
    [[nodiscard]] std::vector<std::string> reading_order() const;
    [[nodiscard]] spec::SemanticNode item_node(std::string_view path, const graph::Address& address) const;
    void choose(std::string item);
    ActResult step(int direction);
    void write_camera(const world::Camera& camera);
    void fit_view();
    // What the pointer is over: a port (an output when `output`), a node, an edge, or nothing.
    struct Hit {
        enum class Kind : std::uint8_t { none, node, port, edge };
        Kind        kind = Kind::none;
        std::string id, port;
        bool        output = false;
        bool        operator==(const Hit&) const = default;
    };
    [[nodiscard]] Hit hit(Point at) const;

    // A gesture: a node moved, an edge drawn from an output, or the view panned.
    struct Drag {
        bool        moving = false, connecting = false, panning = false;
        std::string node, port;  // the moved node, or the edge's start
        Point       from{}, at{};
        graph::Vec  grab{};      // the pointer's offset in the node, graph units
        bool        moved = false;
        world::Camera at_press{};
        Hit         over;        // where a drawn edge would end
    };

    graph::Graph               graph_, preview_;
    std::string                problem_;
    Drag                       drag_;
    Hit                        hovered_;  // what is under the pointer
    bool                       laid_out_ = false;  // unplaced nodes have been placed
    bool                       held_ = false;      // the view is where `x`, `y` and `zoom` say (camera())
    mutable std::optional<graph::Bounds> extent_;  // of the graph as it is (extent())
    // Every edge's route in what is shown, by edge: found once for a graph, not once for each frame and pointer move
    // over it (a route looks at every node and edge).
    struct Routes {
        const graph::Graph*       of = nullptr;
        std::uint64_t             revision = 0;
        graph::Direction          direction{};
        std::vector<graph::Route> by_edge;
    };
    [[nodiscard]] const std::vector<graph::Route>& routes() const;
    std::uint64_t  revision_ = 1;  // of `graph_` and `preview_`: another as one of them changes
    mutable Routes routes_;
    mutable Size               drawn_{};
    mutable std::vector<parts::Label> labels_;
};

// Registers the graph editor with the runtime's registry, so view documents (a plugin's view) find it by its contract
// name, `graph_editor`.
void register_graph_editor();

}  // namespace omui
