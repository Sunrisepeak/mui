# mpal

The services an operating system gives an application, as one contract on every platform.

## Signature features
| Feature | Label | Evidence |
|---|---|---|
| One contract a service, named by its purpose; a platform that does not give it answers `unsupported` | preview | [services_test](tests/services_test.cpp) |
| Notifications with the person's answers read back: Linux (D-Bus), Windows (toasts), macOS (UserNotifications) | preview | [services_test](tests/services_test.cpp) |
| One build for every system, backends chosen by `mcpplibs.os`'s platform questions; an openkal image runs the same suite | preview | [docs/design.md](docs/design.md) |

## Start

Depend on `mcpplibs.mpal = { git = "https://github.com/meng-engine/mpal", rev = "…" }`, `import mcpplibs.mpal;`, and show a notification:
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

## Layout
| Directory | What it holds |
|---|---|
| [src/](src) | the package `mcpplibs.mpal`: `notify`, `pick`, `preferences`, the D-Bus wire format, the Windows and macOS backends |
| [tests/](tests), [tools/](tools) | the suite, against a bus and a portal of its own; `mpal-devtools`, this repository's checks |
| [docs/](docs/README.md) | the design, the services, the status |

## Agent surface

None of its own: a library. The person's answers come back as the service's own events (`Notifier::next`, `PreferenceWatch::next`); an agent sees them through the program that uses the library.

## Status
Preview. Notifications on Linux, Windows and macOS; file choosing and preferences on Linux. Platforms by service: [docs/status.md](docs/status.md).

### Known limitations

- **Services named, not made** (foundation): `transfer`, `launch`, `shell`, `secrets` and `power` have no contract or backend.
- **Fewer platforms than services** (foundation): file choosing and preferences answer `unsupported` off Linux; iOS, Android and the Web have no backend.

## In the system

Layer 0, above `mcpplibs.os` (openkal → os → mpal). Used by [omui](https://github.com/meng-engine/omui)'s desktop host. Apache-2.0 (`LICENSE`).
