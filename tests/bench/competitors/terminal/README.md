# The smallest terminal application, side by side

The same counter in ratatui, FTXUI and Ink, built at pinned versions and weighed beside omui's terminal tiers ([the first](../../../size/terminal) and [with an agent endpoint](../../../size/terminal-agent)).

| Directory | What |
|---|---|
| `ratatui/` | ratatui 0.30.2 on crossterm 0.29.0 |
| `ftxui/` | FTXUI v7.0.3 |
| `ink/` | Ink 8.0.0 with React 19.3.1 |

The first tier's program is within its 1 MB bound and 2.9 times FTXUI's bytes: behind. The figures were taken by hand; no harness builds all three. The method, the results, where the bytes are and what was ruled out are in [the document](../../../../showcase/docs/benchmarks/terminal.md).
