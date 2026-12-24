// mstudio — Meng Studio's core (the design 2026-12-20, D-329–D-351): the foundation every editor is a plugin of and
// the generic editor itself. Its parts, each a partition:
//
//   :plugin    a plugin's manifest, `plugin@1`: role, tier, contributions, activation, requirements, effects
//   :layout    the workbench's layout, `workbench@1`: windows of areas, the canvas and its cards
//   :declared  the kinds' define module (`mstudio/define`) and their declarations evaluated to snapshots
//   :script    a script plugin's context: the language alone, and `request` through the plugin's session
//   :service   a plugin that is a program of its own: started, spoken to on its standard streams, bounded, started again
//   :scaffold  a plugin's first files (`mstudio plugin new`), and its cases, `cases@1`
//   :host      the plugin host: found, enabled, activated by events, built in, scripted or a program of their own
//   :workbench the workbench as a subject: its layout, selections, plugins and settings, changed by `workbench.*`
//   :plugin_files  the files of a project's own plugins among its sources (`project.edit`)
//   :plugin_design a plugin as a designed subject: its files its sources, edited and kept in a history (`plugin.*`)
//   :project_history a project as one design: every domain's sources put in together and kept in a history (`project.*`)
//   :replay_design a replay (replay@1) as a designed subject: its steps cut, put back, reordered, captioned, paced (`replay.*`)
//   :status    the workbench at a glance: what the window's bar shows and `workbench.status` answers
//   :catalog   the workbench's catalog (workbench.ops.xdef.ts, generated); :plugin_catalog the plugin's (plugin.ops.xdef.ts);
//              :project_catalog the project's (project.ops.xdef.ts); :replay_catalog the replay's (replay.ops.xdef.ts)
export module mstudio;

export import :plugin;
export import :layout;
export import :declared;
export import :script;
export import :service;
export import :scaffold;
export import :host;
export import :plugin_files;
export import :plugin_design;
export import :plugin_catalog;
export import :project_history;
export import :project_catalog;
export import :replay_design;
export import :replay_catalog;
export import :workbench;
export import :status;
export import :catalog;
