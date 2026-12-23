// The numbers the passes draw from, as the reference draws them (mlibs.math; mrender.mesh).

// splitmix64 (mlibs.math), in two words: low, high.
uint2 add64(uint2 a, uint2 b) {
    const uint low = a.x + b.x;
    return uint2(low, a.y + b.y + (low < a.x ? 1u : 0u));
}
uint2 wide32(uint a, uint b) {
    const uint al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16;
    const uint ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    const uint middle = (ll >> 16) + (lh & 0xffffu) + (hl & 0xffffu);
    return uint2((middle << 16) | (ll & 0xffffu), hh + (lh >> 16) + (hl >> 16) + (middle >> 16));
}
uint2 mul64(uint2 a, uint2 b) {
    uint2 made = wide32(a.x, b.x);
    made.y += a.x * b.y + a.y * b.x;
    return made;
}
uint2 shr64(uint2 value, uint by) { return uint2((value.x >> by) | (value.y << (32u - by)), value.y >> by); }
uint2 finalize64(uint2 z) {
    z = mul64(z ^ shr64(z, 30u), uint2(0x1ce4e5b9u, 0xbf58476du));
    z = mul64(z ^ shr64(z, 27u), uint2(0x133111ebu, 0x94d049bbu));
    return z ^ shr64(z, 31u);
}
static const uint2 golden64 = uint2(0x7f4a7c15u, 0x9e3779b9u);
uint2 mix64(uint2 x) { return finalize64(add64(x, golden64)); }
float unit24(uint2 bits) { return float(bits.y >> 8) / 16777216.0; }
float next_unit(inout uint2 state) {
    state = add64(state, golden64);
    return unit24(finalize64(state));
}
// Interleaved gradient noise (mrender.mesh's `unevenly`).
float unevenly(int x, int y) { return frac(52.9829189 * frac(0.06711056 * float(x) + 0.00583715 * float(y))); }
