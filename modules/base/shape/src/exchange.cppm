// mlibs.shape:exchange — a part written for what cuts and prints it. Units: a drawing's unit is a millimetre.
export module mlibs.shape:exchange;

import std;
import mlibs.geom;
import :steps;

export namespace mlibs::shape {

// The plate as binary STL (little-endian), its surface within `within` of the true one. Refused: a flat part (write its
// outline), nothing to write, a tolerance not above 0.
[[nodiscard]] std::expected<std::vector<std::byte>, std::string> stl(const Evaluated& part, double within);
// The outline as SVG: the region's own path data (`geom::text_of`), +Y turned up, sized in millimetres.
[[nodiscard]] std::string svg(const mlibs::geom::Region& region);
// The outline as DXF entities: LINE, ARC, CIRCLE, and LWPOLYLINE within `within` for curves; each on the layer of its part.
[[nodiscard]] std::string dxf(const mlibs::geom::Region& region, double within = 0.01);

}  // namespace mlibs::shape
