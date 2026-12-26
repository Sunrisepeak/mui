# mlibs.log

Logging and invariants. The standard library only: no UI, specification, renderer, trace or hanim dependency. The
public namespace is `mlibs::log`; omui's diagnostic facade re-exports the same entities.

```cpp
import mlibs.log;

constexpr mlibs::log::Log objects{"hanim.object"};
objects.debug("prepared {} objects", 12);
mlibs::log::invariant(12 > 0, "a prepared batch must be nonempty");
```

`Log` filters a category before formatting. The global level helpers, the replaceable `LogSink`, the caller's
`std::source_location`, per-category filters, a bounded record history and `to_json(LoggedRecord)` are part of it.
The default sink writes warnings and errors to standard error. A sink may call back into the logging API; records
reach history before the sink runs, without holding the history mutex across the callback.

An unsuccessful `invariant` or an explicit `fatal` reports its location and terminates via `std::abort`: programming
errors, not recoverable results. Formatting and history may allocate. Hosts read environment configuration and
install sinks and filters.

Run `mcpp test -p mlibs.utils`. Emscripten runs the invariant checks that do not terminate.

A directory of [mlibs.utils](../../README.md); import `mlibs.log`.
