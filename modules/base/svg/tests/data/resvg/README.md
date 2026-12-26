# resvg's test suite, a static subset

The SVG files of 35 directories of resvg's test suite
(https://github.com/linebender/resvg/tree/d08bae066591076d8a77abf5b834ad19b91ea9c2/crates/resvg/tests/tests:
`shapes/*`; `structure/` defs, g, style, style-attribute, svg, symbol, transform, use;
`painting/` color, display, fill, fill-opacity, fill-rule, opacity, stroke and its eight
`stroke-*` directories, visibility; `paint-servers/` linearGradient, radialGradient, stop,
stop-color, stop-opacity), unchanged, each followed by usvg 0.51.0's output for it
(`usvg <file>.svg <file>.usvg.svg`, default options). One file per directory, `<group>.<directory>.txt`;
a record begins with a line `%%% <name>.svg` or `%%% <name>.usvg.svg`. usvg refuses two files
(`structure/svg/negative-size`, `zero-size`: no reference follows them); `structure/svg/not-UTF-8-encoding`
is left out (its bytes are not UTF-8). The suite is the Resvg Authors', under MIT or Apache-2.0
(LICENSE-MIT is upstream's).

`tests/resvg_test.cpp` reads both with mlibs.svg and compares the shapes drawn one by one.
