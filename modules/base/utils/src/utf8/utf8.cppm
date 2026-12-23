// mlibs.utf8 — a code point written as UTF-8 (the one implementation), for every reader that decodes an escape or a
// character reference; decoding, segmentation and what Unicode says of a character are mlibs.unicode's.
export module mlibs.utf8;

import std;

export namespace mlibs::utf8 {

// Appends `code` as UTF-8; a surrogate or a value past U+10FFFF as U+FFFD.
void append(std::string& out, char32_t code);

}  // namespace mlibs::utf8
