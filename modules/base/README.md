# modules/base

The lowest layer group: foundations that know nothing of interfaces, graphics or games. Depends on the standard library and third-party libraries; every layer above uses it. What belongs here has no domain; code with a domain's meaning lives in the project that owns it. One row a package with its label: [packages](../mlibs/docs/packages.md).

| Package | |
|---|---|
| [utils](utils) | Small tools, one module each: hashes, names, versions, logging, tracing, errors, time |
| [math](math), [geom](geom), [memory](memory) | Deterministic mathematics; shared geometry and regions; arenas, handles, `FunctionRef` |
| [json](json), [expr](expr), [ts](ts), [xdef](xdef) | JSON with places; the expression tree; TypeScript evaluated to data; the data container |
| [schema](schema), [ops](ops), [project](project), [build](build) | Declared structures; operation catalogs; projects and their rules; build plugins |
| [cts](cts), [compose](compose) | Conformance suites; slots and providers |
| [simulation](simulation), [dynamics](dynamics), [statechart](statechart), [pipeline](pipeline) | Fixed-step timelines; the generic solver; state machines; frame stages and the budget governor |
| [http](http), [crypto](crypto), [delivery](delivery) | HTTP, WebSocket, TLS; keys and channels; a static host's bytes, budgets and bundles |
| [image](image), [unicode](unicode), [signal](signal) | Images; text segmentation; sound analysis |
| [lottie](lottie), [svg](svg), [shape](shape) | Lottie and SVG as data; parts drawn flat (experimental) |
| [input](input) | The one input model: events, keys, chords, bindings |
| [mpal](mpal) | Operating-system services for applications; the [mpal](https://github.com/meng-engine/mpal) repository, beside mlibs |

Start with [utils](utils/README.md) and [math](math/README.md). `mlibs` is a grouping, not an umbrella dependency: depend on the packages used.
