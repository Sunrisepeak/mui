// omui.ui.viewport:view — the viewport's behaviour.
export module omui.ui.viewport:view;

import std;
import omui.core;
import omui.view;
import mlibs.geom;
import mlibs.math;
import mlibs.rhi;
import mrender.mesh;
import mrender.overlay;
import mrender.raster;
import omui.ui.base;
import :scene_viewport_contract;
import :model;

export namespace omui {

// What an owner gives the viewport beyond the four forms the scene's objects name: its own shapes and materials (an
// object's `mesh` and `material` numbers count from the first of them), the textures they name, and how its frame is
// lit (the background, the light from everywhere, fog). A shape is a mesh (`geom::shape_of(mesh)`) or anything that
// cuts itself for the view: a kernel's solid (`mlibs::geom::Shape`). Kept by the owner while the viewport shows it.
struct SceneViewportSource {
    std::vector<std::shared_ptr<const mlibs::geom::Shape>> shapes;
    std::span<const mrender::mesh::Material>               materials;
    std::span<const mrender::mesh::Texture* const>         textures;
    mrender::mesh::Options                                 options;
};

// Shapes given by name, to every viewport of a window (`{ mesh: { named } }`): what a scene that is only data — a view
// document's — names of its host's. The giver keeps what it gives and answers fast: it is asked as a picture is made. None:
// nothing is given there any more.
using ShapeGiver = std::function<std::shared_ptr<const mlibs::geom::Shape>(std::string_view name)>;
void give_shapes(const Services& services, ShapeGiver giver);

class SceneViewport : public SceneViewportContract<SceneViewport> {
public:
    static constexpr bool focusable = true;
    SceneViewport();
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
    [[nodiscard]] std::vector<std::string> held_items() const;  // what a person's drag holds: the object, its handles
    // What is at a pixel of the picture (`frame.at`): the object that drew it and the part of its shape there ("top",
    // "side", or what its kernel calls it), or the handle over it.
    [[nodiscard]] Value shown_at(Point local, Size size) const;

    ActResult select(ActContext& ctx, const Value& item);
    ActResult deselect(ActContext& ctx);
    // Escape where nothing is chosen is for what is around it.
    [[nodiscard]] bool takes_key(std::string_view action) const { return action != "deselect" || !props.selected.empty(); }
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

    // The owner's shapes and materials, or none (the four forms alone). Not owned: it outlives its use.
    void use(const SceneViewportSource* source);

    // The scene as it is now, and what its value said was wrong (empty: nothing).
    [[nodiscard]] const viewport::Scene& model() const noexcept { return model_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    // The camera the picture is seen through (for a picture of `size` logical pixels), in the space the picture is drawn
    // in: the world's, its middle the place looked at (`target`), so that what is near the eye is held by floats to a
    // small part of a pixel wherever in the world it is. And where a place of the world is in the node's own
    // coordinates as it was last drawn.
    [[nodiscard]] mrender::scene::View camera_view(Size size) const;
    [[nodiscard]] std::optional<Point> screen_of(mlibs::math::Vec3d world) const;
    [[nodiscard]] mlibs::math::Vec3d target() const noexcept { return {props.x, props.y, props.z}; }
    // The object whose pixel this is (its id), none for the background.
    [[nodiscard]] std::optional<std::string> object_at(Point local) const;
    // The part of that object's shape there: its number, which its shape gives a name (`Shape::part_name`) and which is the
    // same for every view.
    [[nodiscard]] std::optional<std::uint32_t> part_at(Point local) const;
    // The names of an object's parts, as its shape gives them, once it has been drawn.
    [[nodiscard]] std::vector<std::string> parts_of(const viewport::Object& object) const;
    // The handle of the chosen object under a point, and where the middle of a handle or object is (`object.<id>`,
    // `handle.<name>`) in the node's coordinates.
    [[nodiscard]] mrender::overlay::Handle handle_at(Point local) const;
    [[nodiscard]] std::optional<Point> position_of(std::string_view address) const;
    // How many times the scene's picture was drawn: a gesture on the overlay alone draws none.
    [[nodiscard]] std::uint64_t pictures_drawn() const noexcept { return drawn_count_; }
    // How many changes the picture's world has on its list: those of the frame last drawn, not of all there ever were.
    [[nodiscard]] std::size_t world_changes() const noexcept { return world_.changes().size(); }
    // Where the picture was drawn, as of the last frame: on the host's device (its mesh pass, `mrender.mesh.gpu`; the
    // picture is never read back, only its depth and who drew each pixel, for the overlay and a click) or by the CPU
    // reference. A host with no device, and a source whose options ask what the device does not do (shadows by
    // rays, a picture of the surroundings), draws by the reference.
    [[nodiscard]] bool drawn_on_device() const noexcept;
    void device_leaves();  // the next picture is the next device's, or the reference's
    // The picture as drawn now: the device's pixels read back (rgba, a row after a row from the top), or the
    // reference's own — what a test or an agent asks for; a frame never does. And the reference drawn again, for
    // the same scene and camera, whichever drew the picture shown.
    [[nodiscard]] std::vector<std::uint8_t> picture_pixels() const;
    [[nodiscard]] mrender::mesh::Targets reference() const;
    // The depth the overlay was made against (1 nearest … 0 without end, as the projection gives it), and who drew a
    // pixel: its object's id.
    [[nodiscard]] std::span<const float> depth_values() const noexcept;
    [[nodiscard]] Size picture_size() const noexcept { return rendered_; }

private:
    void read();
    void changed();           // the overlay changes
    void changed_picture();   // the picture changes too
    void rebuild_world();
    void ensure_picture(mlibs::rhi::Device* device) const;
    void cut(const mrender::scene::View& view, int height) const;  // each object's shape, for this view
    [[nodiscard]] const mlibs::geom::Shape* shape_of(const viewport::Object& object) const noexcept;  // none: the owner gave no such one
    [[nodiscard]] std::shared_ptr<const mlibs::geom::Shape> kept_shape_of(const viewport::Object& object) const noexcept;
    [[nodiscard]] std::optional<std::size_t> pixel_at(Point local) const noexcept;  // of the picture, none outside it
    // A line round an object's silhouette, or, with `part`, round that part of it by the name its shape gives it: from the
    // mesh that is drawn, `width` physical pixels wide; fainter where something else stands before it.
    void outline(mrender::DisplayList& out, const viewport::Object& object, std::optional<std::string_view> part, const mrender::scene::View& view, Color colour, float width) const;
    // The picture drawn on `device` (false: it could not be, and the reference draws it); `width` × `height` physical pixels.
    [[nodiscard]] bool draw_on_device(mlibs::rhi::Device& device, int width, int height) const;
    [[nodiscard]] bool wants_device(mlibs::rhi::Device* device) const;  // there is one, and what the frame asks of it is what it does
    [[nodiscard]] std::uint64_t device_instance_at(std::size_t pixel) const noexcept;  // on the device: which draw's instance
    [[nodiscard]] std::optional<mlibs::rhi::Texture> device_picture() const;            // its colour, for the host to show
    void leave_device() const noexcept;                                 // the next picture is the reference's
    [[nodiscard]] mrender::mesh::Options options_of_frame() const;
    [[nodiscard]] std::uint64_t instance_at(std::size_t pixel) const noexcept;  // the instance's number that drew a pixel: 0 for none
    [[nodiscard]] const viewport::Object* chosen() const;           // the object chosen, or the one a part of which is
    // What a press at a place would choose: the object there, or, where parts are picked, the part of it that has a name.
    [[nodiscard]] std::string address_at(Point local) const;
    // Applies one edit, gives the scene out (the property, `edited`) and answers how it is taken back.
    ActResult edited(std::string what, std::string item, viewport::Scene after, std::string undo_action, Value undo_args);
    ActResult restore_by(std::string what, std::string item, viewport::Scene after);  // undone by set_scene of what was
    ActResult put_transform(std::string_view id, const std::optional<mlibs::math::Vec3d>& position, const std::optional<mlibs::math::Quat>& rotation,
                            const std::optional<mlibs::math::Vec3>& scale, std::string what);
    [[nodiscard]] std::string why_not(const viewport::Object* object) const;
    void choose(std::string item);
    ActResult step(int direction);
    void write_camera(double yaw, double pitch, double distance, mlibs::math::Vec3d target);
    [[nodiscard]] mrender::overlay::Depth depth_of_picture() const noexcept {
        return {.width = static_cast<int>(rendered_.width), .height = static_cast<int>(rendered_.height), .values = depth_values(), .reversed = true};
    }
    [[nodiscard]] mrender::overlay::Grid grid_of_frame() const;  // the ground's grid, as the picture lays it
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
        mlibs::math::Vec3d         target;
        std::string                what;
    };

    viewport::Scene            model_, preview_;
    std::string                problem_;
    Drag                       drag_;
    mrender::overlay::Handle   hovered_ = mrender::overlay::Handle::none;
    std::string                pointed_;               // the address of what is under the pointer
    const SceneViewportSource* source_ = nullptr;
    std::uint64_t              number_ = 0;            // the picture's number (Services::add_picture)
    std::uint64_t              revision_ = 1;          // what the picture shows changed
    struct OnDevice;
    mutable std::unique_ptr<OnDevice> device_;               // the host's device and what is made on it, once there is one
    mutable std::uint64_t      device_number_ = 0;     // its picture's number (Services::add_device_picture)
    // What an outline is worked out from, for the mesh it was last made of: which of its corners are one place.
    struct Joined {
        std::shared_ptr<const mlibs::geom::Drawn> mesh;
        std::vector<std::uint32_t>                places;
    };
    mutable std::array<Joined, 2> joined_;             // of the chosen object and of the one under the pointer, the latest first
    mutable std::uint64_t      drawn_revision_ = 0, drawn_count_ = 0;
    mutable Size               drawn_{};
    mutable float              scale_ = 1;
    mutable Size               rendered_{};            // the picture's size, physical pixels
    mutable mrender::mesh::Targets targets_;
    mutable mrender::mesh::Pass    pass_;
    mutable std::vector<mrender::raster::Rgba8> pixels_;
    mutable mrender::scene::Scene      world_;
    mutable mrender::scene::Extracted  seen_;
    mutable mrender::mesh::Shapes                          shapes_;     // each object's, cut for the picture's view
    mutable std::vector<mrender::mesh::Standing>           standing_;
    mutable std::vector<mrender::mesh::Material>           materials_;
    mutable mrender::overlay::Gizmo        gizmo_;
    mutable mrender::overlay::Manipulator  manipulator_;
    mutable std::unordered_map<std::uint64_t, std::string> ids_;  // an instance's number to its object's id
};

// Registers the viewport with the runtime's registry, so view documents (a plugin's view) find it by its contract
// name, `scene_viewport`.
void register_scene_viewport();

}  // namespace omui
