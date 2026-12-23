// The mesh pass with rays (D-428): mesh.slang's surfaces, their lights shadowed and their mirrors filled by rays
// through the trees `Pass::cast` gives. A shader of its own — a frame without trees carries no ray code — and not
// for a device without storage buffers (WebGL2), which keeps its maps.
#define OMUI_RAYS 1
#include "../shaders/mesh.slang"
