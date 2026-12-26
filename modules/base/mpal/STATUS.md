# STATUS — mpal

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| `notify` | done on Linux, Windows, macOS | freedesktop Notifications over D-Bus with the answers read back; Windows toasts through the Windows Runtime (a Start menu shortcut names the application); macOS UserNotifications inside an .app. Planned: iOS, Android, the Web |
| `pick` | done on Linux | the desktop portal's FileChooser (omui's desktop host uses it when a portal is there). Planned: Windows and macOS dialogs, mobile pickers, the Web's File System Access |
| `preferences` (UI10) | done on Linux | the desktop portal's Settings (`color-scheme`, `reduced-motion`), else GNOME's `enable-animations`; a fake portal in the test opens dark and a change wakes the loop in 1 ms; the real desktop read in 18.7–27.7 ms (2026-11-27) |
| `transfer`, `launch`, `shell`, `secrets`, `power` | planned | contracts named by purpose; no backend yet |
| Leaving for its own home | decided (D-293) | `meng-engine/mpal` for now, the package name `mcpplibs.mpal` unchanged |

## Reds

None open.
