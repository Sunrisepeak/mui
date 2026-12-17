Meng Studio — Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work.

# Meng Studio (`mstudio`)

Founded 2026-12-18 by the repository split ([design](../../../.agents/docs/2026-12-17-architecture-repository-split-design.md) §3.3, D-294). Its parts still live where they grew and move here in SP8: the designer (`modules/projects/omui/designer`), the development host (`modules/projects/omui/entry/devhost`), example 13 and Live Design's evaluations (`tools/eval`). omui keeps the runtime's substrate: the designer's slot, the sources' interface, incremental evaluation and the Replayer.

## Agent surface

The designer's operations are `design.*` (MCP `design_*`), served by the development host and player; their names are part of the protocol and do not change with the move.
