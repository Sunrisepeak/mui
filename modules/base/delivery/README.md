# mlibs.delivery

A built directory as a static host sends it: every file's bytes and its bytes as gzip, what a visitor downloads (compressed where the host compresses the kind, as stored where not), budgets over patterns of paths and their verdicts — a budget that states no most is a share: counted and held to nothing — and the manifest of it all as data (`delivery@1`).

Label: **preview**. A tool's shared library (0.1.0 plan RL7 §3.2: T1 of the toolchain): `oweb` writes a site's manifest with it; the repository's tool serves and measures with it (its Pages-like server's gzip, `check takeover`, `check dist-toy-loading`, the site's split); `check size` and `omui build` adopt it with RL8. Its own package because zlib is a dependency a library below it should not carry (D-99: dependency isolation).

```cpp
const auto manifest = mlibs::delivery::measure("dist", std::array{
    mlibs::delivery::Budget{"a page readable", "**/index.html", mlibs::delivery::Measure::sent, mlibs::delivery::Over::each, 100'000}});
if (manifest && !manifest->within()) …   // each verdict: what was found, in which file, against what
std::string data = mlibs::delivery::to_json(*manifest);
```

- **Sent, not stored**: GitHub Pages serves gzip only, so a budget is over gzip bytes for HTML, Markdown, JSON, scripts, styles, SVG, XML, text, WebAssembly and TrueType fonts, and over stored bytes for what is packed already (pictures, WOFF2).
- **Budgets**: a pattern (`*` within a directory, `**` across them, `?` one character), what of it is left out (`except`), a measure (`bytes`, `gzip`, `sent`), over `each` file (the verdict names the largest) or their `sum`.
- `gzip` and `gunzip` are zlib's through its wrap (`mcpplibs.mwrap.zlib`), in a `native/` unit.

## Assets by what they are (`:assets`)

An asset is referenced by what it is, `{kind, hash}` (`"mesh"`, `"sha256:<hex>"`), never by where it lies (D-389; the world plan §5.5). `Blocks` keeps content once by its hash (`<hex[0:2]>/<hex>`), and finds a damaged block when asked to check (`get(hash, true)`). A kernel loads through `Resolver` (`load(reference, platform)`, `has`, `release`), between frames, and never knows which store answers: a project's while it is made (mstudio.assets' `Assets`: the platform's derived form, made when it is not kept) or a release's pack (`PackResolver`: the blocks and `derived/<platform>/` forms that `write_pack` wrote, each checked as it is loaded). The two answer the same references with the same bytes, and both pass one suite, `mlibs.delivery.resolver@1` (feature `cts`, module `mlibs.delivery.cts`, `declare_resolver`): a reference held loads to its block and is had; one not held and one that is no reference are refused, saying so; a platform's form is what that platform loads, the same each time and not the block; what is let go loads again.

## Files distributed as one signed file (feature `bundle`)

`mlibs.delivery.bundle` (the plan 2026-12-21's WB4): a bundle (`bundle@1`) is one gzip member of three parts — the manifest, what it is (`kind`, `name`, `version`) and each file's path, size and hash, as one line of JSON; the seal, the publisher's Ed25519 public key and its signature of that line's bytes (mlibs.crypto), as a second line; then the files' bytes in the manifest's order. `read_bundle` checks the signature over the line as it came (no form made again to check), each file against its hash, each path inside the bundle (no `..`, no absolute path, no `\`), that no byte is left over, and, when told one, the publisher; each failure says what and where. `files_of` lists a directory's files in order of path, leaving out entries whose names begin with `.`; `unpack` writes them under a directory. Meng Studio packs its plugins and a project's assets with it (`mstudio pack`, `mstudio install`).

```cpp
auto files = mlibs::delivery::files_of("plugins/notes");
const std::string sealed = mlibs::delivery::write_bundle({.kind = "plugin", .name = "notes", .version = "0.1.0", .files = *files}, key);
auto bundle = mlibs::delivery::read_bundle(sealed, publisher_hex);   // or why not: altered, another publisher, …
```

## Agent surface

A library: no subject of its own. Its manifest is the data the tools that use it answer with (`oweb site.build`'s `delivery`), so an agent reads the same numbers a check holds.

## Tests

`tests/delivery_test.cpp`: gzip there and back and by level; the patterns; a directory measured — both sizes, what is sent, budgets each and summed, a verdict out of budget, the manifest's JSON. `tests/bundle_test.cpp`: a bundle written and read the same, a directory's files by path; a file or the manifest altered, another publisher, a path leaving the bundle and bytes left over, each refused.
