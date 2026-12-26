# mlibs.pipeline

A frame as a graph of stages: plugins that read and write named, typed resources, built against a registry. The standard library and `mlibs.utils`.

```cpp
template <> struct mlibs::pipeline::resource_type<DisplayList> { static constexpr std::string_view name = "render.DisplayList"; };

struct Badge final : mlibs::pipeline::Stage {
    std::vector<Port> reads() const override  { return {port<DisplayList>("display")}; }
    std::vector<Port> writes() const override { return {port<DisplayList>("display")}; }   // an updater
    std::expected<void, std::string> run(Context& c) override { c.resources.get<DisplayList>("display")->fill_rect(…); return {}; }
};
registry.add({.name = "app.badge"}, [](const Config&) { return std::make_unique<Badge>(); });
```

- **Checked builds**: every read is written before or provided, types agree, a resource has one producer and any number of updaters, `after` has no cycle; each problem says where and how to fix.
- **Deterministic order**: data first, then declaration order; a reader declared before an updater sees the old value.
- **Observable and live**: each run times and traces every stage; `describe()` lists order, plugins and ports; `replace`, `insert`, `remove` rebuild between runs, and a change that does not build changes nothing.
- Types name themselves without RTTI; stages are called once a run, never per node or pixel.
- The package parses and writes no file and throws nothing.

omui's frame is a pipeline of `omui.view.*` stages, which its `ui.pipeline` operation shows and changes.

**Frame-budget governor** (`mlibs.pipeline.govern`): lowers a frame's quality a step at a time while frames miss the budget and raises it when there is room, over named ladders that their owners define. There is one in a program: a second is refused by lint `owner`. What it decides is recorded with a session and put back by a replay (`set`); `observe` without `decide` changes nothing. `Policy` may be replaced (default: two frames in three of the last 30 over budget lower; 300 under half of it raise). No allocation or virtual call per frame.

```cpp
mlibs::pipeline::Governor governor({{"motion", 2}, {"effects", 4}});   // lowered in this order
if (auto change = governor.frame(cost_ms, 1000.0 / display_hz)) apply(*change);
```

Run `mcpp test -p mlibs.pipeline`.
