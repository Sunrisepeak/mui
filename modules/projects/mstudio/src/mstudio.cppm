// mstudio — Meng Studio's core (the design 2026-12-20, D-329–D-351): the foundation every editor is a plugin of and
// the generic editor itself. Its parts, each a partition:
//
//   :plugin    a plugin's manifest, `plugin@1`: role, tier, contributions, activation, requirements, effects
//   :layout    the workbench's layout, `workbench@1`: windows of areas, the canvas and its cards
//   :declared  the kinds' define module (`mstudio/define`) and their declarations evaluated to snapshots
export module mstudio;

export import :plugin;
export import :layout;
export import :declared;
