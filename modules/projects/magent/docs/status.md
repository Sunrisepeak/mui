# Status

`meng.agent`, `meng.agent.control` and `meng.agent.cts` are stable. Open tasks: [STATUS.md](../STATUS.md).

## Platforms

The packages' manifests name Linux, macOS, Windows and Emscripten.

## Known limitations

- **Causes across subjects** (foundation): each subject keeps its own record of why its state is what it is; no record is shared between subjects.
- **Previews** (foundation): running a change ahead and comparing is each subject's own; the kernel has no form for it.
- **A directory's other names** (part): a project is known by its directory's name as written; reached through a link, or by Windows' short name, it is another project.
- **Grants do not persist** (part): `control` keeps grants in memory; a host keeps what it must across runs.
