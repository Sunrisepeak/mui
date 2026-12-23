# mlibs.utf8

A code point written as UTF-8: `append(out, code)`; a surrogate or a value past U+10FFFF is written as U+FFFD.

The one implementation (lint `owner`): escapes and character references are decoded to text with it. Decoding UTF-8, segmentation and character properties are `mlibs.unicode`'s.
