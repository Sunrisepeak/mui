// mlibs.shape — a part drawn flat and given a thickness.
//
//     shape::Sketch plate;                                   // points, lines, arcs and circles, by number
//     const auto near = plate.point({0, 0}), far = plate.point({100, 3});  // …
//     plate.constrain(shape::Relation::horizontal, plate.line(near, far, "front"));
//     plate.dimension(shape::Relation::distance, "width", near, far);
//     plate.set("width", 120);
//     const auto part = shape::evaluate({.steps = {{plate}, {geom::disc({20, 20}, 4, "hole-1"), geom::Combine::subtract}},
//                                        .thickness = 6});
//     shape::volume(*part);                                  // closed form; shape::radius(*part, "hole-1")
//     viewport.show(part->shape());                          // geom::Shape: a view asks it for its mesh
//     const auto file = shape::stl(*part, 0.01);             // and the outline as shape::svg, shape::dxf
//
// One list of steps: a sketch or a region, each combined with what the steps before made, then a thickness (none: flat).
// What a face is called comes from the sketch's elements, so it is the same face when a dimension changes.
export module mlibs.shape;

export import mlibs.geom;
export import :sketch;
export import :steps;
export import :exchange;
