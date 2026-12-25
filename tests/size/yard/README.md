# omui.size.yard

The least program that shows a 3D scene on a page, whose weight is held to a budget: a floor, a box, a ball and a sun, drawn once by `mrender.mesh.gpu` on the page's WebGPU or WebGL2.

```sh
mlibs-devtools check size -p omui.size.yard --budget tests/size/yard/size.budget.xdef.json
```

It builds the program as a release is built and holds its bytes to the budget.

## What it holds

| | |
|---|---|
| [src/main.cpp](src/main.cpp) | the program: no interface, no display list, no text |
| [size.budget.xdef.json](size.budget.xdef.json) | the bounds on the Wasm (shipped, code, data) and the JavaScript, each with why |

## Edges

It measures what three dimensions cost a page before anything else is added, so it takes only the mesh pass, the two page devices and the base libraries. It is a measurement, not a sample of an application.

The budgets move down with a measurement; they are never raised to pass.
