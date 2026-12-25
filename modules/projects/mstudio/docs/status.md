# Meng Studio's status

Preview. The designer passes omui's designer slot suite on TypeScript. `mstudio.devhost` is stable over a preview part, the designer's history verbs. Each package's label is in [packages.md](packages.md).

## Capabilities

| Feature | Label | Evidence |
|---|---|---|
| The application is its own designer: an agent sends TypeScript or `design.*` operations and the edit is on screen the frame after its answer | preview | [designer_test](../modules/designer/tests/designer/designer_test.cpp), [slot_test](../modules/designer/tests/designer/slot_test.cpp) |
| A project is code and data in one layout, whatever it is of: a film's shots, sounds and cut are ordinary modules, checked with their types and rendered by one command | preview | [project_test](../apps/mstudio/tests/cli/project_test.cpp), [One Dot](../examples/one-dot) |
| The design's history is git's: commit, branch, switch, merge line by line, diff, tag, revert, nothing lost; previews and a variants board in stand-ins, the application untouched until one is taken | preview | [designer_test](../modules/designer/tests/designer/designer_test.cpp) |
| The work becomes a film: every request is on record with who made it and when; a first cut is made of it and edited like any other, and the film plays the work again, in any size, theme and language, with sound; back after a while, the window offers what the others did meanwhile as a few seconds of it; an application's own history is one too (`mstudio design film`), and a replay is cut, captioned and paced as the page plays it | preview | [docs/work-films.md](work-films.md), [film_test](../apps/mstudio/tests/cli/film_test.cpp), [works_test](../modules/project/tests/works_test.cpp), [catching_up_test](../apps/mstudio/tests/cli/catching_up_test.cpp), [replay_design_test](../tests/replay_design_test.cpp) |
| One workbench for people and agents: areas, docking and editor types over any domain's design; every edit a decided operation with its author and its `undo` | preview | [editors_test](../modules/editors/tests/editors_test.cpp), [workbench_test](../tests/workbench_test.cpp), [acceptance_test](../apps/mstudio/tests/cli/acceptance_test.cpp) |
| Designers as script plugins on the subjects' own operations: state machines and canvas behaviours, skeletons, timelines, formulas, 3D scenes, worlds, vector paths | preview | [plugins](../modules/plugins/README.md), [the designers' tests](../apps/mstudio/tests/cli) |
| What each participant does is seen as it is done: the pointer goes there, then the thing answers, each kind of act with a motion of its own; the motions are data a theme, a plugin, a project or a person writes over, and none of them touches the work | preview | [acts_layer_test](../../omui/modules/components/base/tests/base/acts_layer_test.cpp), [acts_strips_test](../../omui/modules/components/base/tests/base/acts_strips_test.cpp), [acts_correct_test](../apps/mstudio/tests/cli/acts_correct_test.cpp) |
| The same workbench in a browser: the editors, the domains, the script plugins with their bounds, over a project the page keeps; what is not saved yet is said, and all that was is there after a reload | experimental | [page_test](../apps/mstudio-page/tests/page_test.cpp), [project_test](../modules/project/tests/project_test.cpp) |
| A workbench shared with another machine: an invitation, encrypted sessions, grants by place, time and budget, a signed book of what was done | preview | [remote_test](../apps/mstudio/tests/cli/remote_test.cpp), [workbench_test](../tests/workbench_test.cpp) |
| A plugin may be a program of its own, in any language, held to its memory, processor time and network, started again after an end and given up after three; plugins are packed, signed by their publisher and installed only when every byte is what was signed, from a file or by name from a catalogue | preview | [service_test](../tests/service_test.cpp), [tables](../examples/tables), [bundle_test](../apps/mstudio/tests/cli/bundle_test.cpp), [plugins_test](../apps/mstudio/tests/cli/plugins_test.cpp) |
| A settings page designed live by an agent, checked against the person's expectations | stable | [live_design_test](../examples/live-design/tests/live_design_test.cpp) |

## Known limitations

- **The workbench in a browser** (specialised): experimental. A page holds one project, follows a shared one and shares none; parts and plugins that are programs are not in it.
- **A shared project's annotations** (specialised): a participant's own are not carried to the others.
- **Platforms** (foundation): run on Linux on a machine; macOS and Windows are built and tested without a window on a machine.
