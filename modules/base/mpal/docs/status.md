# Status

The repository is preview.

## Services

| Service | Linux | Windows | macOS | iOS, Android, Web |
|---|---|---|---|---|
| `notify` | done | done | done, in an `.app` | none |
| `pick` | done, through the desktop portal | none | none | none |
| `preferences` | done, through the desktop portal | none | none | none |
| `transfer`, `launch`, `shell`, `secrets`, `power` | none | none | none | none |

"none" means no backend: the call answers `unsupported`, or does not exist for the last row.

Evidence: [services_test](../tests/services_test.cpp) runs each made service against a bus and a portal of its own, and against a real `dbus-daemon` where one is installed.

## Known limitations

- **Services named, not made** (foundation): `transfer`, `launch`, `shell`, `secrets` and `power` have no contract or backend.
- **Fewer platforms than services** (foundation): file choosing and preferences answer `unsupported` off Linux; iOS, Android and the Web have no backend.
- **Object-model services from an image** (foundation): an openkal image cannot reach Windows's toasts or macOS's notification centre.
