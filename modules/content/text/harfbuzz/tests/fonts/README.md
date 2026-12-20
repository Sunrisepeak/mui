# Test font

`MathTestFontFull.otf`: HarfBuzz 14.3.0's `test/api/fonts/MathTestFontFull.otf`, unchanged (SHA-256
`abdc8747776c0059e1ff25c1810fa3d5dea34b3cd876aba4cf5984f082c29e2f`), HarfBuzz's test data under its licence (the
"Old MIT" licence of its COPYING). Its MATH table has the math kerns Latin Modern Math has none of; the values
`math_test.cpp` expects were read from it by fontTools 4.69.1 (a reader independent of this one).
