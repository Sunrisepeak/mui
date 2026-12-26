# meng.nav

Navigation for games: a tiled mesh built from a ground's triangles for one size of walker, paths across it and crowds walking it (Recast and Detour), as one world that saves, restores and branches to the same bits. The ground is data, so it depends on no physics, interface or renderer. Detail: [game](../../../docs/game.md).

```cpp
namespace nav = meng::nav;
nav::Ground ground{.points = level_points, .corners = level_triangles};     // three corners a triangle
auto world = nav::World::build(ground, {.radius = 0.4f, .height = 1.8f, .climb = 0.4f, .slope = 0.785f});
const auto way = world->path({-5, 0, -5}, {5, 0, -5});   // corners, length, reaches or not
const auto walker = *world->add({.at = {-5, 0, -6}});
world->target(walker, {5, 0, -5});
world->step();                                           // 1/60 s
```

Obstacles and links added later rebuild only the tiles they touch. Its conformance suite is [cts](cts) (`mcpp test -p meng.nav.cts`); `simulation/nav-crowd-64` in tests/bench holds the cost over Detour's own.

## Edges

An obstacle rebuilds its tiles with Recast; a tile cache for many moving obstacles is not here. A walker does not see a 3D rigid world's moving bodies, only the obstacles placed.

## Agent surface

Subject `nav` (`meng.nav@0.1`), feature `agent`: walkers, obstacles and links by id, places in metres. Observation: `nav.observe`, `nav.where`, `nav.path`, `nav.nearest`, `nav.ray`. Operations: `nav.build`, `add`, `remove`, `target`, `obstacle`, `link`, `step`, `seek`; `nav.branch` previews. Authority: decided by openas first. Causes and source are reported unsupported. Catalog: [nav.ops.xdef.ts](nav.ops.xdef.ts), order of use [nav.ops.md](src/agent/nav.ops.md).
