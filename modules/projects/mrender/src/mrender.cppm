// mrender — drawing in two dimensions, whole: the display list, the CPU's pixels and the renderer
// that draws a list on either. Each part is a module of its own, and most code imports the one it uses.
export module mrender;

export import mrender.display;
export import mrender.raster;
export import mrender.vector;
