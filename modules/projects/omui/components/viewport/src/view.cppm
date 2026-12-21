// omui.ui.viewport:view — the viewport's behaviour.
export module omui.ui.viewport:view;

import std;
import omui.core;
import omui.view;
import mlibs.geom;
import mlibs.math;
import mrender.mesh;
import mrender.overlay;
import mrender.raster;
import omui.ui.base;
import :scene_viewport_contract;
import :model;

export namespace omui {

// What an owner gives the viewport beyond the four unit meshes the scene's objects name: its own meshes and
// materials (an object's `mesh` and `material` numbers count from the first of them), the textures they name, and
// how its frame is lit (the background, the light from everywhere, fog). Kept by the owner while the viewport shows it.
struct SceneViewportSource {
    mrender::mesh::Assets  assets;
    mrender::mesh::Options options;
};

class SceneViewport : public SceneViewportContract<SceneViewport> {
public:
    static constexpr bool focusable = true;
    SceneViewport() = default;
    SceneViewport(const SceneViewport&) = delete;
    SceneViewport& operator=(const SceneViewport&) = delete;
    ~SceneViewport();

    void mounted();
    void prop_changed(SceneViewportProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);
    // What is at a pixel of the picture (`frame.at`): the object that drew it, or the handle over it.
    [[nodiscard]] Value shown_at(Point local, Size size) const;

    ActResult select(ActContext& ctx, const Value& item);
    ActResult deselect(ActContext& ctx);
    ActResult set_transform(ActContext& ctx, const SetTransformArgs& args);
    ActResult move_object(ActContext& ctx, const MoveObjectArgs& args);
    ActResult rotate_object(ActContext& ctx, const RotateObjectArgs& args);
    ActResult scale_object(ActContext& ctx, const ScaleObjectArgs& args);
    ActResult add_object(ActContext& ctx, const Value& object);
    ActResult remove_object(ActContext& ctx, const Value& object);
    ActResult drag_handle(ActContext& ctx, const DragHandleArgs& args);
    ActResult set_scene(ActContext& ctx, const Value& scene);
    ActResult next_item(ActContext& ctx);
    ActResult previous_item(ActContext& ctx);
    ActResult nudge(ActContext& ctx, const NudgeArgs& args);
    ActResult set_camera(ActContext& ctx, const SetCameraArgs& args);
    ActResult orbit(ActContext& ctx, const OrbitArgs& args);
    ActResult zoom_by(ActContext& ctx, const Value& factor);
    ActResult pan(ActContext& ctx, const PanArgs& args);
    ActResult frame_selected(ActContext& ctx);

    // The owner's meshes and materials, or none (the four unit meshes alone). Not owned: it outlives its use.
    void use(const SceneViewportSource* source);

    // The scene as it is now, and what its value said was wrong (empty: nothing).
    [[nodiscard]] const viewport::Scene& model() const noexcept { return model_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    // The camera the picture is seen through (for a picture of `size` logical pixels), and where a world point is in
    // the node's own coordinates as it was last drawn.
    [[nodiscard]] mrender::scene::View camera_view(Size size) const;
    [[nodiscard]] std::optional<Point> screen_of(mlibs::math::Vec3 world) const;
    // The object whose pixel this is (its id), none for the background.
    [[nodiscard]] std::optional<std::string> object_at(Point local) const;
    // The handle of the chosen object under a point, and where the middle of a handle or object is (`object.<id>`,
    // `handle.<name>`) in the node's coordinates.
    [[nodiscard]] mrender::overlay::Handle handle_at(Point local) const;
    [[nodiscard]] std::optional<Point> position_of(std::string_view address) const;
    // How many times the scene's picture was drawn: a gesture on the overlay alone draws none.
    [[nodiscard]] std::uint64_t pictures_drawn() const noexcept { return drawn_count_; }

private:
    void read();
    void changed();           // the overlay changes
    void changed_picture();   // the picture changes too
    void rebuild_world();
    void ensure_picture() const;
    [[nodiscard]] const viewport::Object* chosen() const;
    // Applies one edit, gives the scene out (the property, `edited`) and answers how it is taken back.
    ActResult edited(std::string what, std::string item, viewport::Scene after, std::string undo_action, Value undo_args);
    ActResult restore_by(std::string what, std::string item, viewport::Scene after);  // undone by set_scene of what was
    ActResult put_transform(std::string_view id, const std::optional<mlibs::math::Vec3>& position, const std::optional<mlibs::math::Quat>& rotation,
                            const std::optional<mlibs::math::Vec3>& scale, std::string what);
    [[nodiscard]] std::string why_not(const viewport::Object* object) const;
    void choose(std::string item);
    ActResult step(int direction);
    void write_camera(double yaw, double pitch, double distance, mlibs::math::Vec3 target);
    [[nodiscard]] mlibs::math::Vec3 target() const noexcept { return {static_cast<float>(props.x), static_cast<float>(props.y), static_cast<float>(props.z)}; }
    [[nodiscard]] mrender::overlay::Manipulator manipulator_for(const viewport::Object& object) const;
    [[nodiscard]] mrender::overlay::Viewport viewport_px() const noexcept { return {drawn_.width * scale_, drawn_.height * scale_}; }

    // What a handle makes of an object: `by` along its axis (a distance, degrees or a factor), `then` along the
    // second of a plane. The pointer's gesture and `drag_handle` both end here.
    struct Camera3 {
        mlibs::math::Vec3 right, up;
    };
    [[nodiscard]] viewport::Object handled(const viewport::Object& start, mrender::overlay::Handle handle, double by, double then, bool snapped) const;
    [[nodiscard]] Camera3 camera_axes() const;
    // How far the pointer's ray has gone along a handle: a distance, an angle (radians) or a radius, and a second
    // distance for a plane (none while the view is along the handle).
    struct Reading {
        double first = 0, second = 0;
    };
    [[nodiscard]] std::optional<Reading> read_handle(mrender::overlay::Handle handle, const mrender::overlay::Gizmo& gizmo, const mlibs::geom::Ray& ray) const;

    // A gesture: an object's handle taken, the camera orbited, panned.
    struct Drag {
        enum class Kind : std::uint8_t { none, handle, orbit, pan };
        Kind                       kind = Kind::none;
        Point                      from, at;
        mrender::overlay::Handle   handle = mrender::overlay::Handle::none;
        std::string                object;
        viewport::Object           start;
        mrender::overlay::Gizmo    gizmo;
        Reading                    pressed, last;
        double                     by = 0, then = 0;
        bool                       moved = false;
        double                     yaw = 0, pitch = 0;
        mlibs::math::Vec3          target;
        std::string                what;
    };

    viewport::Scene            model_, preview_;
    std::string                problem_;
    Drag                       drag_;
    mrender::overlay::Handle   hovered_ = mrender::overlay::Handle::none;
    const SceneViewportSource* source_ = nullptr;
    std::uint64_t              number_ = 0;            // the picture's number (Services::add_picture)
    std::uint64_t              revision_ = 1;          // what the picture shows changed
    mutable std::uint64_t      drawn_revision_ = 0, drawn_count_ = 0;
    mutable Size               drawn_{};
    mutable float              scale_ = 1;
    mutable Size               rendered_{};            // the picture's size, physical pixels
    mutable mrender::mesh::Targets targets_;
    mutable mrender::mesh::Pass    pass_;
    mutable std::vector<mrender::raster::Rgba8> pixels_;
    mutable mrender::scene::Scene      world_;
    mutable mrender::scene::Extracted  seen_;
    mutable std::vector<const mlibs::geom::ClusteredMesh*> meshes_;
    mutable std::vector<mrender::mesh::Material>           materials_;
    mutable mrender::overlay::Gizmo        gizmo_;
    mutable mrender::overlay::Manipulator  manipulator_;
    mutable std::unordered_map<std::uint64_t, std::string> ids_;  // an instance's number to its object's id
};

// Registers the viewport with the runtime's registry, so view documents (a plugin's view) find it by its contract
// name, `scene_viewport`.
void register_scene_viewport();

}  // namespace omui
