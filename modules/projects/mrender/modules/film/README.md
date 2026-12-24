# mrender.film

A picture made of light: what is there at each instant of a shutter is exposed onto one film, and the film is developed. Every producer of such a picture — an animation's film, a game's frame, a model's look — says what is there and how it is looked at; the order of the steps and their arithmetic are here once, for the CPU reference and for a device alike (D-427).

```cpp
import mrender.film;
namespace film = mrender::film;

film::Film film;                                       // the reference; `*film::Film::on(device)`: the same on a device
film.begin(1920, 804);
for (const auto& [at, weight] : shutter) film.expose(stage.at(at), weight);
film.develop({.bloom = {.radius = 12}, .tone = {.neutral = true}});
film.copy(surface);                                    // rgba8, as a display shows it; or `film.texture()`, where it is
```

The least of it is one instant of a world: `film.expose({.world = {.scene = &scene, .view = view, .meshes = meshes, .materials = materials}})`, `film.develop()`.

## The chain

| Step | What it does | Whose |
|---|---|---|
| World | The backdrop, what stands in the world, the air between; shadows and reflections by rays through the meshes' trees, which the film grows, refits to what moved and keeps (`World::versions` says which mesh is another) | `mrender.mesh`, `mrender.mesh.gpu` |
| Points | Light over the world, hidden by what stands before it | `mrender.particle`, its device path |
| Halos | A lamp's light in the air about it (`halo_of` places a lamp of the world) | here |
| Planes | Display lists laid over all, in order, as light: an edge that covers half a pixel mixes light, not the display's numbers. A plane may give off light beside what it shows (`Plane::gives`), and is lit by lamps near it (`Instant::lamps`) | `mrender.vector` draws, the laying is here |
| Instants | Added by their weights, as light | here |
| Developing | What of the light spreads, the vignette, the grade, the grain, the tone, the display's curve | `mrender.mesh`'s `Glow` |

What is exposed once, whole, is developed as it is: a game's frame pays for no adding.

- **A shutter's instants share the work**: the places of a lamp's ball and the ways of a reflection are shared out among them (`mesh::Options::instants`), and the points are known at three moments of the whole shutter, not at each instant (`Instant::moment`): together they are as soft as one picture looked at closely.
- **Where the instants fall is not here**: how many looks a shutter takes, and what moved between two of them, is the producer's (hanim's `exposures`).
- **A frame of layers is not this**: an interface's layers are composed in the display's numbers by [mrender.frame](../frame), which every window links; this takes the 3D passes and their shaders.
- **Lights without rays**: `Settings::rays` false has a light kept from a surface by what the light sees (maps), for a frame in a few milliseconds. A device whose shaders read no buffers (`Caps::compute` false: WebGL2) is drawn so whatever `rays` says (`film.without-compute`).

## Agent surface

Part of the frame's subject ([mrender.frame](../frame)).

| | |
|---|---|
| Source | `Film::targets()` (the reference): who drew each pixel of the last instant's world and how deep it is, as `mrender::mesh::at` and `through_at` read it |
| Observation | `Film::last()`: how many instants, the last one's drawing and points, the pixels brighter than the display |
| Budget | The picture's size and the number of instants, both the caller's |
| Not here | Control, time, authority: the producer's subject (hanim's documents, a game's world) |

## Against the strongest

Offline renderers (Blender's Cycles, Arnold) gather a shutter by path tracing in minutes a frame; engines (Unreal, Unity) blur by a velocity buffer, which is wrong where things turn or change shape. Here each instant is drawn exactly and they are added, on a CPU reference with the same bytes on every machine and on a device held to it. Behind: no light followed more than once between surfaces, no depth of field but the points' own; how open a place is (`mesh::Options::occlusion_rays`) is counted by the reference alone, and a film on a device refuses it.

```sh
mcpp test -p mrender.film
```
