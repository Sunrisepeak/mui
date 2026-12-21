// Who mrender is (D-208): read by the lint (the projects' order) and the rename command.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "mrender",
    display: "mrender",
    summary: "A general-purpose renderer whose CPU and GPU paths share one source, the Web among its targets, its pixels reviewable by agents.",
    packages: "mrender",
    programs: ["mrender"],
    tier: "foundation",
    layer: 1,
    repository: "https://github.com/meng-engine/mrender",
    dependsOn: ["mlibs", "magent"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        // The renderer is of gfx; its text as the renderer draws it, above mlibs.text, of content (D-82).
        layers: { modules: "gfx", "modules/text": "content", tools: "tools", tests: "app" },
        deterministic: ["modules/raster", "modules/graph", "modules/vector", "modules/text"],
        closures: [
            // the render graph: devices, handles and the small tools, nothing more
            { package: "mrender.graph", only: ["mrender.graph", "mlibs.rhi", "mlibs.memory", "mlibs.utils"] },
            // drawing vectors needs no effect loader and no shader compiler
            { package: "mrender.vector", never: ["mrender.effect", "mlibs.shader"] },
            // the display list: plain data, no renderer (terminal design §9 step 3)
            { package: "mrender.display", only: ["mrender.display", "mlibs.geom", "mlibs.math", "mlibs.memory", "mlibs.utils"] },
            // a terminal's reader of the display list: no rasteriser, vector renderer or shaper (terminal design §4)
            { package: "mrender.cells", never: ["mrender.raster", "mrender.vector", "mrender.text", "mlibs.text", "mlibs.rhi"] },
            // the frame's entry: the renderer and the agent kernel, no interface, game or animation (D-162)
            { package: "mrender.frame", never: ["omui", "meng", "hanim", "sunrisepeak.hanim"] },
            // three dimensions (M6.3): geometry, numbers and the device's interface — no interface, animation, display
            // list or shader compiler
            { package: "mrender.scene", only: ["mrender.scene", "mlibs.geom", "mlibs.math", "mlibs.utils"] },
            { package: "mrender.mesh", only: ["mrender.mesh", "mrender.scene", "mlibs.geom", "mlibs.math", "mlibs.utils"] },
            // the viewport's overlays: the scene's types and the display list's commands, and no renderer or device
            { package: "mrender.overlay", only: ["mrender.overlay", "mrender.scene", "mrender.display", "mlibs.geom", "mlibs.math", "mlibs.memory", "mlibs.utils"] },
            // the grid on a device: the overlay's reference and the interface, no mesh pass (it is handed the depth as a texture)
            { package: "mrender.overlay.gpu", only: ["mrender.overlay.gpu", "mrender.overlay", "mrender.scene", "mrender.display", "mlibs.geom", "mlibs.math", "mlibs.memory", "mlibs.utils", "mlibs.rhi"] },
            {
                package: "mrender.mesh.gpu",
                only: ["mrender.mesh.gpu", "mrender.mesh", "mrender.scene", "mlibs.geom", "mlibs.math", "mlibs.utils", "mlibs.rhi", "mlibs.memory"],
            },
        ],
        // Each package says how an agent reaches what it holds (D-174).
        agentSurface: ["modules", "tools"],
        scripts: [
            { pattern: "modules/**/src/js/*.js", kind: "platform-glue", why: "the page backends' JavaScript halves: the browser's WebGL and WebGPU" },
            { pattern: "modules/**/tests/js/*.mjs", kind: "platform-glue", why: "those halves tested under node's test runner with a fake device" },
        ],
    },
});
