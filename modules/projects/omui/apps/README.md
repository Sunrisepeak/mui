# apps

omui's programs, a directory each, and two works made with the component library alone.

| Program | What it is |
|---|---|
| [omui](omui) | The one entry of an application: new, dev, run, build, test, package; the agent operations; MCP |
| [omui-player](omui-player) | Runs a TypeScript application from its manifest; saved files reload in place |
| [omui-launch](omui-launch) | Starts an application on the newest installed runtime that satisfies it (preview) |
| [omui-gen](omui-gen) | The generator behind the build plugins: contracts to C ABI, partitions, script stubs, schemas, catalogs |
| [omui-mcp](omui-mcp) | An MCP server for any running application |

| Work | What it is |
|---|---|
| [markdown-wall](markdown-wall) | A folder's documents as live windows on an infinite canvas |
| [style-gallery](style-gallery) | One interface in eight style packs, edited live and exported |

The player and the launcher are composition roots: each depends on the SDK and on what it hosts, and nothing depends on it. The development host is [Meng Studio](https://github.com/meng-engine/mstudio)'s; `omui dev` finds it when a project has it.
