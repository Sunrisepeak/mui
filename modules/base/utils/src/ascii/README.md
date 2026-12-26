# mlibs.ascii

A text's ASCII: `space`, `digit`, `letter`, `lower` (a character or a text), `equal_ignoring_case`, `trimmed` (the blank characters by default, or those named) and `hex_value`. No locale is read, and bytes above 127 pass through, so UTF-8 stays whole; Unicode's rules are `mlibs.unicode`'s.

The one implementation: headers, styles, numbers and names are read with it wherever they are.
