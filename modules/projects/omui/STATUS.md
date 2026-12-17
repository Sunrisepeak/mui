# STATUS — omui

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| UI4 the system's colour scheme, print, reduced motion on the Web | done on the Web | Chromium 159, Firefox 159, WebKit 27.2: dark before the program draws, light and back with the setting, no reload; print 3 A4 pages. Owed: schemes in `themes()` (specification) |
| UI5 the styled projection; when a page takes its program (D-260) | in progress (steps 1–5) | `omui build --web --look`: three browsers, a word ≤ 1.0 px from the canvas; mixed scripts `/zh/` most 3.41 → 0.42 px. Owed: paths as SVG; a picture's density |
| UI6 (K6) the GPU path, the agent surface and generation as providers | done but the Web's host | slots `omui.host.sdl3.gpu`, `omui.agent.endpoint`, `omui.sdk.generation`; example 01 `full` 18,088 KiB, `minimal` 12,676. Owed: the Web host reads `omui.agent.captures` |
| UI7 (B5) the smallest application links only what it declares | in progress | the registry holds only the primitives asked for; on the Web `omui::run` carries no headless runner (−88,771 B sent); Markdown's parser at a slot (−41,196 B). Example 01: 18,112,667 B |
| UI7 (B6) capability switches | in progress | HIDAPI off by feature; the accessibility bridge by feature (18,049 KiB with, 16,461 without); pixel parts at slots (`mrender.vector.effects`, `omui.view.morphs`, `mlibs.image.decoder`) |
| UI7 (B7b) the closure derived from what an application wrote | in progress (steps 1–2) | `omui-gen closure` reads the scripts and every replay step; page 3.15 → 2.86 MB. Next: example 03, app-cpp, `omui build` saying it |
| UI9 a GPU window's first frame is the CPU's (D-289) | done (Linux X11); ledger rerun owed | RTX 4080, 10 rounds: 86.3/45.8 ms cold/warm against the CPU window's 84.2/43.1 (549/408 before). macOS, Wayland as before; Windows unverified |
| UI10 a window makes a GPU device only when it needs one (D-290) | done (Linux X11); review owed | hello makes none (40/40), private dirty 19.9 → 8.1 MiB, USS 71.6 → 19.4. Letting a device go: not done |
| UI10 (appearance) the desktop host reads dark appearance and less motion | done (Linux) | SDL's theme, else the desktop portal through `mpal:preferences`; followed live. Windows, macOS unverified |
| CF1 (F2–F4) the terminal host; size | done; red 152 open | `mrender.cells`, `omui.host.terminal` (preview); example 03 in a window and in 45×18 cells. `tests/size/terminal` 1,047,242 B against 1 MB; FTXUI 334,208 B: behind 0.317× (2026-11-27) |
| CF2 (E3b) the shared runtime: an application as data | in progress (steps 1–3) | `omui-launch` starts an app on the newest installed runtime satisfying it, else says why (exit 2); `omui doctor` holds the declaration. Next: red 145 |
| CF2 (E4) C++ applications share the runtime's libraries | in progress | `mcpp pack --linkage shared` plans and builds every library; the app's link misses `omui.ui.base` reached through the SDK's re-export (mcpp#1031) |
| CF3 (B9) the faces cut to what is shown | in progress (step 1) | `mlibs.text.subset`; the documents template 5,215,252 B → 835,784. The bar (static text ≤ 0.3 MB) not met: a renumbering cut or WOFF2 next |
| CF5 (B1, B3) what a program does not reach is not linked; size by owner | in progress | `--gc-sections`/`-dead_strip`: example 01 26.7 MB → 18,480,320 B; `omui-gen size` by owner (std 10.5%, SDL 7.9%, omui.ui.base 7.5%). Next: why each owner is there |
| AG7 `omui.config.ts`'s openness end to end | done | `ship_headless`: off, data, limited, all each held on example 13 through the protocol |
| RM1 the core metrics out of process (D-247) | done; reds 153–156 | `bench apps --screen HDMI-0`, RTX 4080, 120 Hz, 10 rounds 2026-11-26/27: hello start 410/355 ms cold/warm (Slint 243/251), at rest 0.40% CPU, click 7.5 ms (Slint 6.7), list 120 fps p95 8.7 ms (Slint 17.0). In process (N1): row swap and remove 24 ms, update every 10th 13 ms miss D-187 |
| RM2 accessibility through the system's bus; the surface and errors | done on Linux | `check atspi --screen HDMI-0`: 42 of 42 in real windows (2026-11-27); 27 stable packages' `api.omui.txt`. Owed: IME and the bridge cells on other machines |
| RM3 the input method in a real window; the finish (B4–B6) | IME done on Linux; finish in progress | ibus composes 你 in example 07, candidates under the caret, 59 of 59 on three runs. Owed: the scaling cell; IME and bridge cells elsewhere |
| RM5 application fundamentals per platform | in progress | first frame, keyboard, scale, lifecycle in the platform table; CI holds the first frame (CPU < 1 s, GPU < 3 s). Left: sleep and resume on machines |
| RL1 the released `omui` ships its player | in progress (step 2) | the tool 54.3 MB, archive 24.2 MB, installed by xlings, `omui new` to the first window 0.2 s, nothing compiled. Next: dev's window |
| RL4 project rules and profiles | in progress | `omui doctor` runs the app and extension profiles. Owed: the templates from the release |

## Reds

Kind: R regression, E environment, F flaky or time, T test expectation; goal: a target not met.

| # | Failure | Where; since | Kind | State |
|---|---|---|---|---|
| 2 | `hanim.render.vector.pcm` has no rule (view's `hanim` feature) | Web build | E (mcpp) | to see at the next Web build whether mcpp still needs the workaround |
| 50 | Android: `ld.lld` cannot find `-lpthread` | Android | E | worked round: an empty libpthread.a; mcpp-index#750 |
| 145 | `omui-launch` 419,704 B at -Oz against ≤ 200 KB | `check size --native`; 2026-11-27 | goal (size) | open: openkal-linux's tables 141,824 B (#61), toml++ 76,998; how the launcher reads the manifest's declaration (a JSON snapshot written by `omui`) |
| 152 | the smallest terminal application over 1 MB at -Oz | `check size --native`; 2026-11-27 | goal (size) | open: 1,042,666 B; unwind tables 139 KB, std::format ~49 KB, the theme's motion defaults ~16 KB |
| 153 | a GPU window started slower than the strongest (Slint) | `bench apps`, RTX 4080; 2026-11-27 | goal (start) | fixed by UI9: 86.3 ms cold, 45.8 warm; owed: the ledger rerun beside the competitors |
| 154 | a GPU window at rest is not at rest: 0.43% CPU, 113 wakeups a second | `bench apps`; 2026-11-27 | goal (idle) | narrowed (UI10): no device, no driver threads; a window with one keeps the driver's |
| 155 | a list scrolled on the real display: p99 9.8 ms (bar 8.3); click to frame 7.5 ms (Slint 6.7) | `bench apps`, 120 Hz; 2026-11-27 | goal (frame) | narrowed: by its endpoint 0 refreshes missed in 2,988, p99 9.42 ms. Open: what the bar reads for an interval seen from outside; click to frame |
| 156 | hello's memory at rest on the GPU: USS 71.0 MiB (Slint 33.8) | `bench apps`; 2026-11-27 | goal (memory) | fixed for hello by UI10: USS 19.4 MiB; a same-session rerun beside Slint owed |
| 158 | an SDL3 window wakes 4–105 times a second while the pointer moves anywhere | strace; 2026-11-27 | goal (idle) | fixed: raw motion selected only while the pointer is locked (118 → 0); SDL patch prepared, not sent |
| 164 | a long page scrolled in a browser drops frames | `check scroll --screen HDMI-0`, Chromium 159; 2026-11-27 | performance | narrowed: shown p99 16.67–25 ms, ≤ 16.7 in 7 of 16 phases. Left: Chromium's WebGL present, the mirror's moved nodes, WebGPU |
| 166 | a documents site's program weighs 1,611,888 B sent (D-247's Web line ~1.1 MB) | the documents template; 2026-11-27 | goal (size) | open: the part's cut misses indirect calls; the agent surface as a part; Wasm exceptions |
