// meng.audio.design — a project's banks and music as a design, the subject `sound` (D-425): the tree is the data's
// own lists and objects (a bank's sounds, a sound's layers, a piece's patches and patterns), each scalar a property
// written where the code writes it and evaluated again; a sound's time is its layers'; and it is heard by
// `sound.render`: a WAV, or its measured loudness and true peak (mlibs.signal's). The project's content, its changes
// and what takes them back are the code owner's (meng.agent.documents.code).
export module meng.audio.design;

export import :catalog;

import std;
export import meng.agent;
export import meng.agent.documents.code;

export namespace meng::audio::design {

// The domain's readers of a project's banks and music: what code changes in them is told as their nodes under
// `sound`, and one that would not read is refused. Once per project (the subject's constructor does it).
void reads(meng::agent::documents::code::Project& project);

// What one who cannot listen reads of stereo sound at `rate`: the members of a JSON object, `"seconds":…,"rate":…,
// "loudness_lufs":…,"true_peak_dbtp":…`, a level null where there is no sound.
[[nodiscard]] std::string measured(std::span<const float> samples, std::int32_t rate);
// A level as JSON: two places, null where there is none.
[[nodiscard]] std::string level_json(double level);
// The sound written as a WAV at `out`, a .wav below `directory`, and the member saying so (`,"file":…`). Not written:
// the openas code and why.
struct Unwritten {
    std::string_view code;
    std::string why;
};
[[nodiscard]] std::expected<std::string, Unwritten> wav_below(const std::filesystem::path& directory, std::string_view out, std::span<const float> samples, std::int32_t rate);

class Sounds final : public meng::agent::Carded<meng::agent::DesignSubject>, public meng::agent::Sources {
public:
    // `keeps`: its project's modules are its sources, for a history over them; not where another subject of the same
    // history lists them already.
    explicit Sounds(std::shared_ptr<meng::agent::documents::code::Project> project, bool keeps = true);
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    [[nodiscard]] Design* design() noexcept override { return this; }
    [[nodiscard]] meng::agent::Facets facets() const noexcept override { return {.sources = keeps_, .operations = true, .structure = true, .properties = true, .time = true}; }
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return keeps_ ? this : nullptr; }
    [[nodiscard]] std::optional<Design::Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::optional<std::vector<Reached>> places_of(const meng::agent::Request& request) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;

private:
    void render(const meng::agent::Request& request, meng::agent::Answer& answer);

    std::shared_ptr<meng::agent::documents::code::Project> project_;
    bool keeps_;
};

}  // namespace meng::audio::design
