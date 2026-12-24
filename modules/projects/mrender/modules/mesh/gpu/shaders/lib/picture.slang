// A picture's sizes, and a picture over the strip a pixel covers of it (mrender.mesh's `Texture::at` and
// `Texture::over`): its sizes are the texture's levels, read between four texels of each and between the two,
// repeating, in one read.

// The size a pixel that covers `footprint` texels of the finest asks of a picture of `sizes_said` sizes: the one
// whose texels are about a pixel across (x), and how far toward the next it is mixed (y).
float2 level_at(float sizes_said, float footprint) {
    const int sizes = int(sizes_said);
    int size = 0;
    float covers = max(footprint, 1.0);
    while (covers >= 2 && size + 1 < sizes) {
        covers *= 0.5;
        ++size;
    }
    const float toward_next = size + 1 < sizes ? covers - 1.0 : 0.0;
    return float2(float(size), toward_next);
}
float4 picture_at(Sampler2D map, float sizes_said, float2 uv, float footprint) {
    const float2 level = level_at(sizes_said, footprint);
    return map.SampleLevel(uv, level.x + level.y);
}

// The strip a pixel covers of a picture of `shape` texels: along its longer side, up to eight places, each as
// wide as `footprint` texels. `right` and `down`: how far the surface's place in the picture moves from this
// pixel to the next across and to the next below.
struct Strip {
    float2 lengthwise;
    float  places;
    float  footprint;
};
Strip strip_of(float2 shape, float2 right, float2 down) {
    const float across = length(right * shape), along = length(down * shape);
    const float longer = max(across, along), shorter = max(min(across, along), 1e-6);
    Strip strip;
    strip.lengthwise = across >= along ? right : down;
    strip.places = clamp(ceil(longer / shorter), 1.0, 8.0);
    strip.footprint = longer / strip.places;
    return strip;
}
// Where the strip's place `place` is read, about `uv`.
float2 along_strip(Strip strip, float2 uv, float place) { return uv + strip.lengthwise * ((place + 0.5) / strip.places - 0.5); }
// A picture over that strip. The fourth number is how much the picture hides there (its cover; 1 for a picture
// that has none), and the first three are then the light times it: what `Texture::seen` divides.
float4 picture_over(Sampler2D map, float4 picture, float2 uv, float2 right, float2 down) {
    const Strip strip = strip_of(picture.xy, right, down);
    float4 sum = float4(0, 0, 0, 0);
    for (float place = 0; place < strip.places; place += 1) sum += picture_at(map, picture.z, along_strip(strip, uv, place), strip.footprint);
    return sum / strip.places;
}
