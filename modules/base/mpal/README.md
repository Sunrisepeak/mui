# mpal

The services an operating system gives an application, as one contract on every platform.

No picture: a library of system services (notifications, file choosing, preferences), nothing drawn.

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| Services by what they are for, one contract each; a platform that does not give one says `unsupported`, never pretends | preview | [services_test](tests/services_test.cpp) |
| Notifications with the person's answers read back on Linux (D-Bus), Windows (toasts) and macOS (UserNotifications) | preview | [services_test](tests/services_test.cpp) |
| One build for every system: backends chosen by `mcpplibs.os`'s platform questions; an openkal image runs the same suite | preview | [services_test](tests/services_test.cpp), [docs/guide.md](docs/guide.md) |
| Its own D-Bus wire format: no libdbus, no sd-bus, no system header anywhere | preview | [services_test](tests/services_test.cpp) |

## Start

```toml
[dependencies]
mcpplibs.mpal = { git = "https://github.com/meng-engine/mpal", rev = "…" }  # the commit the train names; `import mcpplibs.mpal;`
```

A notification shown, its answer waited for, then closed — or why not:

<!-- code: tests/services_test.cpp#readme -->
```cpp
auto notes = mcpplibs::mpal::Notifier::open();
if (!notes) return std::format("open {}: {}", code_name(notes.error().code), notes.error().text);
auto shown = notes->show({.application = "mpal probe", .title = "mpal", .body = "a probe of the system's notifications", .actions = {{"open", "Open"}}});
if (!shown) return std::format("show {}: {}", code_name(shown.error().code), shown.error().text);
auto answer = notes->next(std::chrono::milliseconds(200));
if (!answer) return std::format("next {}: {}", code_name(answer.error().code), answer.error().text);
(void)notes->close(*shown);
return std::format("shown {}", *shown);
```

## Agent surface

None of its own: a library. What the person answers comes back as the service's own event (`Notifier::next`, `PreferenceWatch::next`), and an agent sees it through the program that uses it (omui's desktop host follows the person's preferences and notifies through it).

## Packages

| Package | Label | What it is |
|---|---|---|
| `mcpplibs.mpal` (the root) | preview | `notify`, `pick`, `preferences` (done on Linux; notify on Windows and macOS); `transfer`, `launch`, `shell`, `secrets`, `power` planned |
| [mcpplibs.mpal.devtools](tools) | stable | `mpal-devtools`: this repository's checks |

## Status

Preview. Done: `notify` (Linux, Windows, macOS), `pick` (Linux's desktop portal), `preferences` (Linux's desktop portal). Each service's platforms: [docs/guide.md](docs/guide.md).

### Known limitations

- **Services planned, not made** (foundation): `transfer`, `launch`, `shell`, `secrets` and `power` have their contracts' place, no backend yet.
- **Mobile and the Web** (foundation): iOS, Android and Web backends are planned; there they say `unsupported`.
- **An openkal image and object-model services** (foundation): Windows's toasts and macOS's notification centre are not reachable from an image; it says `unsupported` there.

## In the system

Layer 0, beside mlibs: above `mcpplibs.os` (openkal → os → mpal), it depends on nothing of the system but its tool on mlibs.devtools. Used by [omui](https://github.com/meng-engine/omui)'s desktop host (notifications, the file chooser, the person's preferences). The train: [mui](https://github.com/Sunrisepeak/mui).

## Licence

Apache-2.0 (`LICENSE`).
