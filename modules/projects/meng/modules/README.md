# modules

meng's library packages in two halves with omui between them (D-161), and a tool's subject above both; the directory is the package name's last segments (`meng.cellular.rhi` is `kernel/cellular/rhi`). One row a package with its label: [docs/packages.md](../docs/packages.md).

| Directory | |
|---|---|
| [kernel](kernel) | Below the interface: simulation (matter, cellular, dynamics, field, particles) and media (audio, video); no game layer, no omui |
| [game](game) | Above the interface: world, runtime, playtest, input, nav, and the bridge `ui`, the one package that knows omui |
| [audition](audition) | `meng.audition`: a timeline's gain automation heard and seen (a WAV, an omui view's frames and a report), the subject `meng audition.automation …` drives |
