# oweb's status

Preview (0.1.0).

| Capability | Label | Evidence |
|---|---|---|
| One tree as HTML and Markdown, routes read back to their documents | preview | [site_test](../tests/site/site_test.cpp), [template_test](../tests/site/template_test.cpp) |
| The four doors answer alike | preview | [doors_test](../tests/site/doors_test.cpp) |
| A program per route, reading the page's HTML back | preview | [layer_test](../tests/site/layer_test.cpp), [reader](../modules/reader/README.md) |

Not yet: pages and layouts written as TypeScript views, code highlighting, the `page` and `site` presets, the window scrolling a page that has a program, the program cut to what reading needs.

The known limitations are in the [README](../README.md).
