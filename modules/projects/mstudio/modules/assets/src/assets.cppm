// mstudio.assets — a project's assets (the design 2026-12-20 §15; the plan's R1–R2).
//
// An asset is a description and a block. The description (`asset@1`, `assets/<id>.asset.xdef.json`) is a text the
// project's history commits: the asset's identity, the hash of its content, where it came from (made by hand,
// imported — the file's hash, the importer and its settings —, or generated), its licence, author and rights, whether
// a person has reviewed it. The block is the content in its working form, kept once by its hash in the store beside
// the history (`.studio/blocks/<2>/<sha256>`): the same content, however often imported, is one block.
//
// The descriptions have a history of their own (`.studio/history`, meng.agent's; `asset.history*`) whose retention
// policy (`retention@1`) says which branches it keeps and for how long; `asset.collect` takes out of the store the blocks
// that neither the descriptions now nor any commit the policy retains name (the plan 2026-12-21's AS5), a dry run first.
//
// The subject `asset` serves the catalog (asset.ops.xdef.ts) and the design service's facets: the assets as a tree
// (an asset a node, its kind the node's), their properties (the licence, author, rights and label written by
// `asset.set`, the review by `asset.review`), an image's picture (`preview`), and the descriptions as sources.
//
//     mstudio::assets::Assets assets(project);
//     meng::agent::SubjectSession session({&assets});
//     // → {"op":"asset.import","file":"art/logo.png","license":"CC0-1.0"}  → {"op":"asset.get","id":"logo"}
export module mstudio.assets;

import std;
import mlibs.delivery;
import meng.agent;
export import :catalog;

export namespace mstudio::assets {

// The kind and its version (an xdef kind this package owns).
inline constexpr std::string_view asset_format = "asset@1";

// Where an asset came from.
struct Origin {
    std::string by = "hand";  // hand, import, generated
    // import: the file's name (not its place), its content's hash, the importer and its version, its settings (JSON).
    std::string file, source_hash, importer, settings = "{}";
    // generated: by whom (an agent), with which model, prompt and seed, by which request.
    std::string agent, model, prompt, request;
    std::optional<std::int64_t> seed;
};

// An asset's description: what `asset@1` holds.
struct Description {
    std::string id;
    std::string kind;    // image, font, drawing, animation, scene, sound, video
    std::string format;  // its working form: image/png, font/otf, font/ttf, image/svg+xml, video/lottie+json, model/gltf-binary, model/gltf+json,
                         // audio/wav, video/webm
    std::string hash;    // "sha256:<hex>" of the block
    std::uint64_t bytes = 0;
    std::string label;   // a line a person reads ("" its id)
    Origin origin;
    std::string license, author, rights;
    bool reviewed = false;
    std::vector<std::string> derived_from;  // the assets it was made from, by id
    // What its content says of itself, as JSON members (an image's width and height; a font's family and its own
    // licence text).
    std::string facts = "{}";
};

// A description as `asset@1` writes it: one form, the same description the same bytes.
[[nodiscard]] std::string write_description(const Description& description);
// A description read back. Error: what is wrong, where.
[[nodiscard]] std::expected<Description, std::string> read_description(std::string_view text);


// What an import takes as settings (the plan 2026-12-21's AS2), JSON: `max_side` — an image's longer side at most, the
// picture halved until within (mlibs.image's `reduced`) — and `platforms`, each platform's derivation (`desktop`, `web`,
// `mobile`: an image's `max_side` and `format`, png or webp). Anything else is refused, naming what it takes.
inline constexpr std::array<std::string_view, 3> platforms{"desktop", "web", "mobile"};

// An import's result before it is kept: the content in its working form and what the importer read of it.
struct Imported {
    std::string kind, format, bytes, facts = "{}";
    std::string importer;  // its name and version ("mstudio.image@1")
};
// The importers: an image (PNG, WebP, JPEG) into PNG, decoded and written again so that its bytes depend on its pixels
// alone; a font (OpenType: TrueType or CFF outlines) kept as it is, its names read; and, dispatched to the formats'
// owners (the plan 2026-12-21's AS1), an SVG drawing (`drawing`: mlibs.svg and hanim.svg; its text with one kind of
// line end), a Lottie animation (`animation`: mlibs.lottie and hanim.lottie; as mlibs.lottie writes it) and a glTF
// scene (`scene`: mrender.asset; a .glb, or a .gltf holding its buffers and pictures), each with what the mapping did
// not take in its facts. Error: not a file of a kind imported here, or one that does not read.
// `more`: the importers given from outside, asked before a file is refused.
struct Importer;
[[nodiscard]] std::expected<Imported, std::string> import_bytes(std::string_view bytes, std::string_view settings = "{}", std::span<const Importer> more = {});

// An importer this package does not know: a composition gives it (a film's is the engine's media kernel's, D-410), and
// it reads and draws the kind it owns.
struct Importer {
    std::string kind;   // "video"
    std::string reads;  // what it takes, as a refusal names it: "a film (.webm)"
    std::function<std::optional<std::expected<Imported, std::string>>(std::string_view bytes)> import;  // none: a file of another kind
    std::function<std::expected<meng::agent::Picture, std::string>(std::string_view block, double time, double scale)> picture;
};

// What an asset is made into for a platform (`asset.derive`; the design 2026-12-20 §15.1): a product outside the
// history, kept in `.studio/derived` by the hash of what it is made from — the block, the platform and its settings,
// the deriver — so the same inputs are made once and a change of any is made anew. `same`: the working form serves the
// platform as it is (no file).
struct Derived {
    std::string platform, format, hash;
    std::uint64_t bytes = 0;
    std::filesystem::path file;  // empty when `same`
    bool cached = false, same = false;
};

// The project's assets are also what a kernel resolves them through while the project is made (mlibs.delivery's
// `Resolver`, D-389): a reference `{kind, hash}` answered with the platform's derived form, made when it is not kept,
// or the block; a release's pack answers the same references the same way (`PackResolver`).
class Assets final : public meng::agent::DesignSubject, public meng::agent::Sources, public mlibs::delivery::Resolver {
public:
    // The project's assets: their descriptions under `project/assets`, the store under `project/.studio/blocks`.
    explicit Assets(std::filesystem::path project, std::vector<Importer> importers = {});
    ~Assets() override;
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "asset"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "mstudio.asset@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true, .preview = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The design's facets.
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .time = true, .assets = true};
    }
    [[nodiscard]] meng::agent::Sources* sources() noexcept override { return this; }
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    // A sound's time and a film's (`at` its id): its length, a sound's beats and onsets as markers; a still's none; the project's (`at`
    // empty) as long as its longest.
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    // An asset's picture (`asset` its id, or `at`), RGBA8: an image at its own size, a drawing and an animation (at
    // `time`; 0: half way) at theirs times the scale, a scene 256 pixels a side times the scale.
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    // As its facts say: an image's, a drawing's and an animation's own size.
    [[nodiscard]] std::optional<Extent> extent(std::string_view of) override;
    // What drew a pixel of an image asset's picture: the asset itself, inside it.
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    // The `assets` facet (the plan 2026-12-21's AS3): every asset with its hash, where it came from and its licence; what
    // it is made from (`uses`, its `derived_from`) and the assets made from it (`used_by`, their addresses).
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignAsset>, std::string> assets() override;

    // Its sources: the descriptions, by their paths under the project ("assets/logo.asset.xdef.json").
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    [[nodiscard]] std::string state() override;
    // The blocks the descriptions name, each by its hash; one kept only where its bytes have it.
    [[nodiscard]] std::map<std::string, std::string> files() override;
    [[nodiscard]] std::expected<std::string, std::string> file_bytes(std::string_view name) override;
    std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) override;

    // In the process: the descriptions, and a block's bytes.
    [[nodiscard]] std::vector<Description> list() const;
    [[nodiscard]] std::optional<Description> find(std::string_view id) const;
    // An asset made into a platform's form (`asset.derive`). Error: no such asset or platform, or the making failed.
    [[nodiscard]] std::expected<Derived, std::string> derive(std::string_view id, std::string_view platform);
    // The resolver's contract: an asset of the project by its reference, in a platform's form.
    [[nodiscard]] std::expected<std::string, std::string> load(const mlibs::delivery::AssetRef& reference, std::string_view platform) override;
    [[nodiscard]] bool has(const mlibs::delivery::AssetRef& reference) const override;
    // The content-addressed store: blocks by their hash, each kept once (mlibs.delivery's, which a release's pack shares).
    [[nodiscard]] mlibs::delivery::Blocks& store() noexcept;
    [[nodiscard]] const std::filesystem::path& project() const noexcept;

    [[nodiscard]] std::span<const Importer> importers() const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// Whether an id may name an asset: 1–64 of letters, digits, '-' and '_'.
[[nodiscard]] bool valid_id(std::string_view id) noexcept;

}  // namespace mstudio::assets

namespace mstudio::assets {

// The formats others own (formats.cpp): an SVG drawing, a Lottie animation or a glTF scene imported — none when the
// bytes are none of them — and the picture of one kept, at a moment (an animation; 0: half way) and a scale.
[[nodiscard]] std::optional<std::expected<Imported, std::string>> import_owned(std::string_view bytes);
[[nodiscard]] std::expected<meng::agent::Picture, std::string> owned_picture(const Description& description, std::string_view block, double time, double scale);
// Sound (media.cpp): a WAV file imported — none when the bytes are no WAV — and an asset's time with its beats and
// onsets as markers.
[[nodiscard]] std::optional<std::expected<Imported, std::string>> import_media(std::string_view bytes);
[[nodiscard]] std::expected<meng::agent::DesignTime, std::string> media_time(const Description& description);

}  // namespace mstudio::assets
