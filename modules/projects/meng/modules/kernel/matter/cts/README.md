# meng.matter.cts

Conformance of a carrier of [meng.matter](..) (contract `meng.matter.carrier@1`, `mlibs.cts`): the same bits as the reference step, step after step. It depends on the public cellular and matter packages and is never a dependency of an application.

A carrier under test steps small worlds from the same state as the reference, and every value is compared after every step: heat, fire, wetness, changes of phase, charge, mixtures of every material, values at the ends of 32 bits, a material added as rows and a definition of its own.

```sh
mcpp test -p meng.matter.cts
```

The tests under `tests/cts` also hold the lattice to what a world adds: cells that move, the emergence scenes, coupling with rigid bodies, the screen, ladders, the journal and the `field` and `matter` subjects under the agent contract's suite (`agent_test`).

## Edges

It is test code: a carrier that fails it gives wrong bits and is not usable as that carrier. It covers no look and no solver but the lattice's.
