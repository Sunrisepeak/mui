# oweb's packages

| Package | Label | What it is |
|---|---|---|
| `oweb` ([src](../src)) | preview | The builder, the command `oweb` and its catalog |
| [oweb.rules](../modules/rules) | preview | The build rule: a package that is a site has its site written at each build |
| [oweb.reader](../modules/reader) | preview | The program a site's pages load: it reads the page's own HTML back and draws it |
| [oweb.shell](../modules/shell) | preview | A page's shell as a view, one function for the builder and the program; search |
| [oweb.devtools](../tools/devtools) | preview | `oweb-devtools`: this repository's checks |

Dependencies: omui (views, the semantic tree, the headless host, the base and Markdown components) and mlibs (`mlibs.markdown`, `meng.agent`, `mlibs.text.fonts`, `mlibs.delivery`). Nothing of meng.
