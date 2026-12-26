# omui's status

## Labels in 0.1

Each package's manifest says its label (`maturity`); lint `maturity` holds stable to stable. Stable: kept source-compatible within 0.1.x. Preview: complete within its stated scope, its interface may change (each change in the release notes). Experimental: ships with its target and gap written.

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| The semantic tree, views, layout, signals, themes | stable | `omui.core`, `omui.view`, `omui.semantic`, `omui.theme` | [semantic_test](../tests/semantic/semantic_test.cpp), [view tests](../tests/view) |
| Components (base, window, markdown, canvas) | stable | `omui.ui.*` | [base components' tests](../modules/components/base/tests/base) |
| TypeScript and JavaScript, view documents | stable | `omui.lang.*`, `omui.viewdoc`, `omui.expr` | [define_test](../modules/lang/ts/tests/define_test.cpp), [viewdoc_test](../modules/viewdoc/tests/viewdoc_test.cpp) |
| Desktop and Web hosts, headless | stable; the desktop host's system notifications go through `mpal` (preview, `lower`) | `omui.host.sdl3`, `omui.host.web`, `omui.host.headless` | [sdl3_test](../modules/host/sdl3/tests/sdl3/sdl3_test.cpp), [headless_test](../modules/components/base/tests/headless_test.cpp), [the Web's drawing_test](../modules/host/web/tests/drawing_test.cpp) |
| The agent surface, the `omui` command, MCP | stable | `omui.agent`, `omui.cli`, `omui.mcp` | [agent_session_test](../modules/agent/tests/agent/agent_session_test.cpp), [cli_test](../apps/omui/tests/cli/cli_test.cpp) |
| The SDK (`import omui;`) | stable; carries `omui.generate` and the Android host as preview (`lower`) | `omui.sdk` | [agent_startup_test](../modules/sdk/tests/sdk/agent_startup_test.cpp) |
| Runtime generation; the designer slot and its suite (the designer itself is Meng Studio's) | preview; the slot's suite stable | `omui.generate`, `omui.player.cts` | [generation_test](../modules/sdk/tests/sdk/generation_test.cpp), [stand_in_test](../modules/player/cts/tests/stand_in_test.cpp) |
| The terminal host | preview | `omui.host.terminal`, `mrender.cells` | [the terminal host](../modules/host/terminal/README.md) |
| The Android host | preview (tier-2 platform) | `omui.host.android` | example 01 as an APK on the emulator (CI's Android job) |
| C++26 reflection | experimental | `omui.reflect` | [reflect_test](../modules/reflect/tests/reflect_test.cpp) |

## Platforms

Each capability on each platform is real, software, unverified or unsupported; the system's table is the site's [platforms page](https://github.com/meng-engine/site/blob/HEAD/docs/en/platforms.md). Verified on Linux on real machines: the accessibility bridge through AT-SPI in real windows, an input method (ibus) in a real window, the system's dark appearance and less motion. Unverified: UI Automation, NSAccessibility, the Web's accessibility, input methods off Linux, the GPU's first frame on Windows.

## Known limitations

Each names the level it is solved at.

- **Screen readers off Linux** (foundation): the accessibility bridge is run against AT-SPI on Linux; UI Automation, NSAccessibility and the Web's are implemented to the contract but not verified on machines.
- **Input methods on machines** (foundation): composition and candidates are tested with synthetic events on every row; a real IME on each platform is not, but Linux's (ibus with libpinyin, in a real window).
- **A caret's blink is a hard cut** (part): the text box's caret is drawn on or off, not faded on the runtime's clock.
- **The GPU's first frame** (foundation): an `automatic` window draws its first frames with the CPU and makes its device after the first, taking over at rest (RTX 4080: 86.3/45.8 ms cold/warm against the CPU window's 84.2/43.1). A window makes a device only when it needs one. Linux X11 measured; macOS and Wayland draw through the device from the start; Windows unverified.
- **A lost GPU device** (foundation): made again, the CPU drawing meanwhile; a third loss within a minute ends the application (exit code 3). A driver's reset and a resume from sleep on a machine are not run.
- **A page cannot verify `omui connect`** (foundation): the bridge checks the pairing code, the page does not check the bridge, so a malicious program listening on this machine could stand in for it. The code has about 40 bits, too few to prove both ways without a password-authenticated key exchange, which `mlibs.crypto` does not have.

## Closure exceptions

- **6**: `omui.host.android` is tested by CI's Android job (example 01 packed as an APK and run on the emulator), not by a test of its own: a host test needs the emulator.
