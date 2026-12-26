# gongfu's packages

| Package | Label | What it is |
|---|---|---|
| `gongfu` ([src](../src)) | experimental | The core: a match in fixed point with rollback; [training](../src/training) and [the computer opponent](../src/ai) as its modules; the standard library alone |
| [gongfu.data](../modules/data) | experimental | Characters and rules as files, read with every problem at its line and column; moves in numpad notation |
| [gongfu.rules](../modules/rules) | experimental | The build rule: a program's fighters (looks and baked hurtboxes) carried as a module partition; a stale bake fails the build |
| [gongfu.present2d](../modules/present2d) | experimental | A match drawn in 2D: skeletons with vector parts, the camera, impact profiles; a pure function of the state |
| [gongfu.studio](../apps/gongfu-studio) | experimental | Making fighters: the library and the command `gongfu-studio` |
| [gongfu.devtools](../tools/devtools) | experimental | `gongfu-devtools`: this repository's checks |
