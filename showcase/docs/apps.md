# Whole applications: omui beside Slint, Flutter and NSH

The same hello, counter, live board and 10,000-row list, written in omui, Slint, Flutter and NSH, built at pinned versions on one machine, launched in a real window and measured from outside its process. `showcase-devtools bench apps` does it; the sides and pins are [`apps.bench.xdef.json`](../../tests/bench/competitors/apps/apps.bench.xdef.json).

```sh
mlibs-devtools govern -- showcase-devtools bench apps --build-only   # every side built and sized (SDKs under target/bench-apps/sdk, or --sdk DIR)
showcase-devtools bench apps --no-build --rounds 10 --xvfb PATH      # launched round after round, judged into the lead ledger
```

It needs each side's toolchain (Rust, clang, CMake, Ninja, GTK 3 and 4, WebKitGTK 6 and GStreamer for NSH), `Xvfb`, `dbus-daemon`, `pmap`, GNU `dd` and `pidstat`.

| Side | What |
|---|---|
| omui | [the competitors' apps package](../../tests/bench/competitors/apps): `hello`, `counter`, `market`, `list`, each in the worlds `full`, `app`, `lean`, `minimal`; `app` is the judged one; `omui-app-cpu` is `app` told `--cpu` |
| Slint 1.19.0 | `hello`, `counter`, `list`, winit and FemtoVG over OpenGL, the fluent style |
| Flutter 3.50.0 | `hello`, `counter`, `list`, Material 3, the runner `flutter create` writes |
| NSH (commit `83d5c4a5`, 0.6.0) | its `nsh init` templates (Rust, TypeScript), its counter and Stocks examples, and our 10,000 rows in its `List` |

## Method

- **Display.** Xvfb 1920 × 1080 (software GL: llvmpipe; Vulkan reaches the GPU), or `--screen MONITOR` on the machine's own desktop, where only each program's own window is watched and pressed. GL there reaches NVIDIA's driver; omui's programs are given it as the device tests are.
- **Person first.** The pointer is borrowed only for a click or another program's wheel, only while the person has been away 10 minutes, and given back at once; a disturbed sample is dropped and counted. `--no-pointer` measures without it. Omui sides open with no keyboard focus (`OMUI_OPEN_AT`).
- **Start** is launch to the first presented frame equal to the settled picture; cold drops the package's and mapped files from the page cache first.
- **Memory** is `pmap -XX` 5 s after that frame (private dirty, USS, PSS, RSS). **At rest** is processor time and context switches over the next 5 s, thread by thread, and again with the pointer moving outside the window.
- **Click** is from letting go to the first frame whose count changed. **In motion** is frames a second, present intervals and processor over 5 s of a live board or a wheel scroll.
- **Bytes** are every program and library stripped, and the package as `tar.gz`.
- Ten rounds alternate the sides; each metric is judged by the ratio a round into the lead ledger.

## On the machine's display (RTX 4080, 120 Hz)

Measured 2026-11-26 to 27, 10 rounds, other builds running (1-minute load 1.8–15.3).

| side, app | cold ms (p90) | warm ms | private dirty MiB | USS | CPU at rest % | switches/s | click ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| omui-app hello | 410 (501) | 355 | 20.1 | 71.0 | 0.40 | 113.8 | — |
| omui-app counter | 405 (485) | 289 | 20.1 | 71.1 | 0.38 | 113.7 | 7.5 |
| Slint hello, counter | 243–252 | 249–251 | 18.3 | 33.8 | 0.00 | 2.0 | 6.6 |
| Flutter hello | 508 (689) | 575 | 60.1 | 95.6 | 0.00 | 0.0 | — |
| NSH Rust, TS | 250–293 | 252–270 | 22.3–28.6 | 39–59 | 0.00 | 0.0 | 25–33 |

| side, app | frames/s | p95 ms | p99 | CPU ms a frame |
|---|---:|---:|---:|---:|
| omui-app list | 119.8 | 9.58 | 9.83 | 7.3 |
| Slint list | 62.4 | 17.07 | 18.27 | 1.5 |
| Flutter list | 30.0 | 36.23 | 45.06 | 16.4 |
| NSH list | 31.2 | 34.42 | 40.72 | 2.4 |
| omui-app board | 60.0 | 17.32 | 25.00 | 3.2 |
| NSH board | 30.3 | 38.76 | 40.42 | 8.2 |

Verdicts against the strongest: start cold and warm, memory at rest, USS, processor and wakeups at rest, click and list CPU a frame behind; programs and package par; list p95 ahead (Slint holds 60 Hz here) and the live board ahead, though its board is not the same work. Flutter draws into a quarter of its window on this desktop, so its click is not measured.

**The start** is now the CPU window's: its first frames are drawn by the CPU and the device takes over after. Measured 86 ms cold and 46 warm against 84 and 43 for `--cpu`. **At rest with a device** the NVIDIA driver's own thread wakes about 100 times a second; the main thread does not wake.

## Without the pointer

Measured 2026-12-22 (`--no-pointer --dry-run`, 10 rounds, not in the ledger). omui's hello now draws with the CPU and maps no GPU driver.

| side | cold ms (p90) | warm ms | private dirty MiB | USS | switches/s | programs B | package B |
|---|---:|---:|---:|---:|---:|---:|---:|
| omui-app | 103 (156) | 63 | 9.8 | 21.7 | 0.0 | 18,253,024 | 9,174,809 |
| Slint | 305 (373) | 253 | 18.3 | 34.1 | 2.0 | 17,469,304 | 8,620,022 |
| Flutter | 541 (573) | 519 | 60.1 | 107.7 | 0.0 | 20,761,376 | 8,804,450 |

## The list scrolled by its agent endpoint

`--scroll-by agent` turns omui's list by its own endpoint, so no pointer is touched. Measured 2026-11-27, 5 rounds, 1896 × 1030 at 120 Hz: on the GPU 119.8 frames a second, no refresh missed in about 3,000, a notch to its frame in 8.2 ms; on the CPU 121 frames a second, 5.0 ms of CPU a frame, a notch in 2.7 ms, and a few refreshes missed, because 7.8 MB a frame goes to the X server.

## Software path, and what is not measured

On Xvfb (2026-11-19) `lean` and `minimal` led every side on bytes (13.45 and 12.96 MB) and `minimal` on start (46 ms cold) and memory (14.7 MiB). The packed program asks for a newer glibc than Ubuntu 24.04 has; a self-contained package carrying it is 52 MB. NSH's own timers, hot reload, the Web and a physical press to the server are not measured.
