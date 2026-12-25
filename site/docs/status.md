# site's labels and platforms

## Labels

Preview. The evidence is the page's tests (`tests/page_test.cpp`, `design_test.cpp`, `show_test.cpp`) and the delivery and path check in a real browser.

## Platforms

The Web (published by Pages) and the desktop window. A platform that was not run is not claimed.

## Delivery

A cold visit over 20 Mbit/s and 40 ms is held to [delivery.budget.xdef.json](../delivery.budget.xdef.json): bytes before the first frame 1,099,000 B (measured 1,095,935) and in all 1,800,000 B, first contentful paint 1000 ms, first frame 1500 ms, frame p99 at most 17 ms while the design plays, no long frame and no error.

## Known limitations

The README holds three. The others:

- **The motion between states** (part): the pictures are of states at rest; the motion between them is the default recipes'.
- **One language on the page** (application): the page is English; a second language and its fonts on demand are not there.
