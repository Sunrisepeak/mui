// mstudio.editors:pictures — a window's pictures drawn on a thread of their own (`Studio::draws_apart`). A picture made on
// the CPU can take seconds; the window's thread never waits for one: it shows the last there is, and the next when it comes.
export module mstudio.editors:pictures;

import std;
import meng.agent;
import mrender.raster;

namespace mstudio::editors {

// The domains the pictures are drawn by, made on their thread and used there alone.
export struct PictureSource {
    virtual ~PictureSource() = default;
    // A subject's design, over its files as they are now; none: it is not drawn here.
    virtual meng::agent::Design* design(std::string_view subject) = 0;
};

// A picture asked for a view (`view`: whose it is; the latest asked for a view is the one it wants).
struct PictureAsk {
    std::string view, subject, of;
    double time = 0, scale = 1;
    bool quick = false;       // for a moment on its way: without what makes one picture cost many (`PreviewAsk::moving`)
    std::uint64_t state = 0;  // the subject's as it was asked
    bool saved = true;        // whether its files had that state then: one that had not is asked again
    bool boxes = false;       // not the picture: where it draws its nodes (`Design::boxes`), found by drawing it
    bool operator==(const PictureAsk&) const = default;
};
struct DrawnPicture {
    PictureAsk asked;
    std::shared_ptr<const mrender::raster::Surface> surface;  // none: `why`
    std::string why;
    bool sharp = false, pending = false;  // as `Picture`'s
    double seconds = 0;                   // what it took
    std::vector<meng::agent::DesignBox> boxes;
};

// A picture as a surface. Error: why there is none.
[[nodiscard]] std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> surface_of(const meng::agent::Picture& picture, std::string_view subject, std::string_view of);

// Pictures kept between two openings, one a view, in a directory: a window opened again shows what it showed, at once, while
// the picture is drawn anew. Only one of the same subject, document, moment and state is given.
class KeptPictures {
public:
    explicit KeptPictures(std::filesystem::path directory) : directory_(std::move(directory)) {}
    [[nodiscard]] std::optional<DrawnPicture> find(const PictureAsk& ask) const;
    void keep(const DrawnPicture& picture) const;

private:
    [[nodiscard]] std::filesystem::path file_of(std::string_view view) const;
    std::filesystem::path directory_;
};

// The thread, started by the first picture asked. Of the views that wait, the one drawn for the longest ago is next. Going, it
// lets go of the picture under way.
class PictureThread {
public:
    // `kept`: where the whole pictures that take long are kept, the last of each view, once none is asked for a moment and as
    // it ends (none: nowhere).
    explicit PictureThread(std::function<std::unique_ptr<PictureSource>()> make, std::optional<KeptPictures> kept = std::nullopt);
    ~PictureThread();
    PictureThread(const PictureThread&) = delete;
    PictureThread& operator=(const PictureThread&) = delete;

    // Called on that thread each time a picture is there, until another is given: once this returns, the one before is
    // called no more.
    void tells(std::function<void()> told);
    // One that waits for the same view is replaced; one being drawn for it whole is let go of, where this one is quick.
    void ask(PictureAsk ask);
    // What was drawn since the last call.
    [[nodiscard]] std::vector<DrawnPicture> take();

private:
    void run(std::stop_token stop);

    std::function<std::unique_ptr<PictureSource>()> make_;
    std::optional<KeptPictures> kept_;
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::map<std::string, PictureAsk, std::less<>> waiting_;
    std::map<std::string, std::uint64_t, std::less<>> turns_;  // when each view was drawn for last
    std::uint64_t turn_ = 0;
    std::optional<PictureAsk> drawing_;
    std::stop_source let_go_;
    std::vector<DrawnPicture> drawn_;
    std::function<void()> told_;
    std::jthread thread_;  // last: ended before what it uses
};

}  // namespace mstudio::editors
