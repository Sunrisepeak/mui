# Services

The package is `mcpplibs.mpal`, the module of the same name, the namespace `mcpplibs::mpal`. Every call returns `std::expected` with an `Error`: `unsupported` (the platform does not give the service), `unavailable` (it does, but not here now), `refused` (the service answered no) or `failed`.

## notify

A `Notification` has the application's name, a title, a body, an icon (a name the system knows or a file path), actions as `{key, label}` pairs and how long it stays. The key `default` is the notification itself, clicked.

| Call | |
|---|---|
| `notify(notification)` | shows it and returns the system's id |
| `Notifier::open()` | a conversation with the system's service, which hears the answers to its own notifications |
| `Notifier::listen()` | a second conversation that hears every answer, for a thread of its own |
| `show`, `close` | shows a notification, takes it back |
| `next(wait)` | the next `Answer`: `chosen` with the action's key, `dismissed`, `expired` or `closed`; none when the wait ran out |
| `stop()` | from another thread: ends a `next` that is waiting and every later one |

| System | Backend |
|---|---|
| Linux | freedesktop Notifications on the session bus |
| Windows | toasts through the Windows Runtime; a Start menu shortcut, made when missing, names the application |
| macOS | UserNotifications; the program must have a bundle identifier (an `.app`), else `unavailable` |

## pick

`Pick` asks for files to open, a name to save under, or a folder, with a title, extension filters, a starting folder, the name offered and the window it belongs to, as the portal names one. `pick(asked)` waits for the person and returns their choice, empty when cancelled. A program with an interface calls it on a thread of its own. `can_pick()` says whether a chooser is there, so a host can draw its own when it is not.

Backend: Linux, the desktop portal's `org.freedesktop.portal.FileChooser`. It is a sandboxed application's way to a file.

## preferences

`Preferences` holds `dark` and `reduce_motion`, each empty when the system says nothing. `preferences()` asks once. `PreferenceWatch::open()` reads once and then listens; `now()` is the last state, `next(wait)` the next change, `stop()` ends the wait. A setting set to the value it had is not a change.

Backend: Linux, the desktop portal's `org.freedesktop.portal.Settings`: `color-scheme` and `reduced-motion` of `org.freedesktop.appearance`, else GNOME's `enable-animations`. On Windows and macOS, SDL3 tells a window's host the appearance.

## D-Bus

The partition `:dbus` is the specification's wire format, little-endian: values marshalled by signature with their alignment, the EXTERNAL authentication, a method call and its reply (2 s by default), and the signals a match rule asks for, kept in order while a call waits.

`Bus::session()` uses `$DBUS_SESSION_BUS_ADDRESS`, else `$XDG_RUNTIME_DIR/bus`. `Bus::at` opens a socket by path, which is how the tests stand in for a bus. An abstract socket is not reachable.

## Images

An openkal image (`x86_64-openkal`, `aarch64-openkal`) is one binary that runs on several systems. Services spoken as protocols work there as in a native build: `mcpp test -p mcpplibs.mpal --target x86_64-openkal` runs the suite as an image. Object-model services answer `unsupported`.

## Services named, not made

| Service | Purpose |
|---|---|
| `transfer` | data handed between applications: clipboard, share, drag and drop |
| `launch` | opening a URL, file associations and deep links, single instance, start at login |
| `shell` | tray or status item, menu bar, dock and taskbar badges, shortcuts |
| `secrets` | the system's keychain or keystore |
| `power` | keeping the device awake, battery and thermal state |
