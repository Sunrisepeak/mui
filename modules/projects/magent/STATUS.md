# STATUS — magent

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-20, when the kernel left mlibs.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| The repository (design 2026-12-20) | done | `mlibs.agent`, `mlibs.control` and `mlibs.agent.cts` became `meng.agent`, `meng.agent.control` and `meng.agent.cts`, with their history; every consumer moved in the same commit, no alias kept (lint `legacy-import`); the operation catalogs' generator stays mlibs' as `mlibs.ops` |
| The design service `meng.agent.design@1` (K1–K5 of Meng Studio's design, D-338) | in progress: K1 done | K1: `:design` (`Design`, `DesignSubject`; the facets `tree`, `props`, `time`, `preview`, `at` as the session's requests, decided as readings); the suite's `declare_design`, 12 cases, held by the sample `Poster` (`design_test`, 16 passed). Next: subscriptions (K2), the property-level log and per-actor undo (K3), `policy@1` and the facts' additions (K4), the renewal cap (K5) |
| The standard | to do | the operation catalog's format (`ops`), the subject contract and the six primitives proposed to openas as additions, one pull request each; the kernel then cites their sections |
| An example of its own | to do | `examples/`: a program with one subject and its catalog, served as a command line and MCP, run by CI |
| A benchmark | to do | a request's round trip, MCP's calls a second, and what the `agent` feature adds to a program's size |
| Version 1 | to do | the conditions for freezing the API: the standard's sections cited, a consumer outside the system, the benchmark in place |

## Reds

None open.
