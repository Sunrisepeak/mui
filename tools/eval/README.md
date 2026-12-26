# tools/eval

The evaluations' data: tasks given to agents, material for side-by-side comparisons, briefs. `mstudio-devtools eval` runs them.

| Directory or command | What it asks |
|---|---|
| `tasks/`, `eval tasks` | A goal in words done through an application's interface: its semantic tree, an accessibility tree, or a screenshot |
| `coldstart/`, `eval cold-start` | The same by an agent that knows nothing of the project |
| `eval compare` | Our picture beside a similar project's of the same scene, judged behind, par or ahead |
| `eval animate`, `eval film`, `eval exact` | An animation or a film made by an agent, with ours and other tools; how right a known picture is |
| `eval duel` | Two agents playing the fighting game against each other |
| `eval hot-reload` | From a saved file to the tree that shows it |

```sh
mstudio-devtools eval tasks run ui --via a11y-tree --trials 2
mstudio-devtools eval cold-start matter-lab --trials 3
```

- The outcome is checked on the application's state, never on what the agent says of it.
- Only the interface differs between two runs that are compared.
- An evaluation is one source among others; what was taken from it is written at the end of its report.

How each is run and what was measured: [docs/tasks.md](docs/tasks.md).
