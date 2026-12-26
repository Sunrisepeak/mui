# mstudio-page

Meng Studio in a browser: the workbench `mstudio open` opens in a window, over a project the page keeps. The editors, the
domains and the plugins are the same code ([mstudio.project](../../modules/project)); this program holds the project's
store and its first document.

```sh
mcpp pack -p modules/projects/mstudio/apps/mstudio-page --target wasm32-emscripten --profile web --pkg-format dist-toy
omui-devtools page split target/.build-mcpp/out/…/toy/mstudio-page                       # what its first screen runs first, the rest after
mcpp run mstudio-page -p modules/projects/mstudio/apps/mstudio-page    # the same window on a desktop, over ./mstudio-project
```

- **The project** is a directory in memory whose files are written behind to the browser's private store
  (`mcpplibs.os`'s `fs::keep`). A first visit gets one animation, `welcome.animation.xdef.json`.
- **Data modules and script plugins** run in the QuickJS the desktop runs, compiled into the page: a plugin has no
  files, network, clock or randomness, and its memory and time are bounded, which the page's own engine does not offer.

The state of the store is the bar's and an agent's (`workbench.saved`: how many files are not kept yet, and why
one was not; `workbench.save` writes now). What a page closed loses is what was not kept yet, each file whole.

**Size.** The program is split by what its first screen runs (`omui-devtools page split`): 7,850,304 B (2.40 MiB compressed)
before the workbench is there, 13,971,331 B (4.53 MiB) after its first frame, with every domain, the designers and QuickJS
(2026-12-24). A function of the second half called before it has come brings it in. Each half is held by
[size.budget.xdef.json](size.budget.xdef.json).

**Time.** The packed page from its address to its first answered request, in a headless Chromium on the development
machine with the files on the same machine: 287 and 319 ms in two runs, 116 ms loaded again (the test's `cold start`
and `reload`).

**Evidence.** [tests/page_test.cpp](tests/page_test.cpp), the packed page in a headless Chromium: found and edited through
its endpoint alone, saved, loaded again with the document, the layout and the book of facts there, a designer's plugin
run in it; loaded again in the middle of its writes six times, each file whole. The workbench's own suites run as
WebAssembly under node (CI's lane `workbench`). By hand on Linux (2026-12-22): the same path — opened, edited, saved,
loaded again — in headless Firefox 159 and WebKit 27.2.

**A project followed.** Opened by the link a window's authority gives (`authority.invite`'s `route`, after the page's
address and `#/`), the page joins that window's project over `wss://` and keeps a copy of it and its key in this
browser ([how](../../docs/workbench.md#a-project-shared-and-followed)). [tests/join_test.cpp](tests/join_test.cpp): a
headless Chromium joins a window over TLS, each side's edit on the other, loaded again the same participant, what was made
while the window was gone merged when it is back.

## Experimental

- **Target**: the desktop workbench's acceptance cases, in Chromium, Firefox and WebKit.
- **Gap**: one program with every domain; Firefox and WebKit are looked at by hand, no test runs them.
- **Limits**: a browser that keeps no files (WebKit's private browsing) opens the project for the visit alone, and the
  bar says what is not saved and why; one project a page; a page takes no connections, so it follows a project and never shares one; no plugin is
  installed in a page yet.
- **Graduation**: the page's test in the three engines, an agent without a skill doing a task through its endpoint, and
  the frame bound of the weaker machines (D-187) held in Chromium.
