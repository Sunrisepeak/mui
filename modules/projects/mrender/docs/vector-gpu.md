# Drawing in two dimensions on a device

`GpuRenderer::create(device)` builds its pipelines on an `mlibs.rhi` device; `render(list, target, resources, options)` draws a list into an `rgba8_unorm` target and returns the same `RenderReport` as the CPU renderer. Slang shaders are compiled at build time; every primitive is an instanced quad.

## Held to the CPU

The device works in the CPU's bytes: the same coverage, premultiplied colours, gradient tables, sampling weights and rounding. Rounded rectangles differ by design: the device covers a pixel by the true circle's area, where the CPU uses chords, within 8 levels. Each scene of the render suite states its tolerance ([cts](../modules/cts)). A blend-mode layer is composited by a shader over a copy of what is beneath.

## What it keeps between frames

- **Coverage masks** (glyphs, paths, strokes, shadows, clips) are kept in an atlas under a key of everything that made them, so an unchanged interface sends instances and nothing else (`RenderReport::masks_made`, `masks_reused`). The atlas grows to 2048 rows, then is emptied of earlier frames' entries.
- **Images** are uploaded once; a released texture is reused.
- **Kept runs**: `DisplayList::append(list, id, revision)` marks content that the renderer may keep on the device; a later frame sends only its place and clip. It is remade when the revision changes or the scale leaves half to twice the one it was made at.

## Text and shapes in motion

A mask fits one size and one place in a pixel, so a zoom would remake every glyph each frame. When a host limits masks (`GpuOptions::glyph_masks`, `glyph_masks_a_live_frame` for windows), coverage is computed on the device from outlines: the same data at every size, place and rotation, with no image swapped in when the motion ends. The same serves smoothed rounded rectangles, their strokes, moving non-zero paths, outset box shadows under upright transforms and rounded clips (up to four deep). Differences from the CPU reference are at curved edges, up to 5 levels for glyphs and 7 for shadows near a curve. Even-odd fills, strokes, colour glyphs and glyphs past 512 pixels an em stay masks. Unlimited, the default for read-back, keeps every mask.

Glyphs that have no mask and are not in a kept run go as one run per frame (`GpuOptions::frame_glyphs`), with the bytes of a primitive each.

## Effects

An effect layer is drawn offscreen with the effect's reach, processed, and composited. Each built-in has a device path held to its CPU reference; `EffectInfo::gpu` says how. An effect without one is skipped and counted (`effects_skipped`). Effect layers whose content needs no pass of its own share one surface (`fold_layers`), three passes for any number.

- **Backdrop effects**: an effect with `EffectInfo::backdrop` reads what lies under its layer, frosted by `backdrop_blur`. Its shapes are read as signed distances. `liquid_glass` bends, splits, frosts and lights the backdrop, with the same bytes on lavapipe as the CPU.
- **Built-ins**: blur, pixelate (`size`, `amount`, `device_pixels`, origin), tone, opacity, `neon`, `crt`, `paper`, `wobble`, `metaball`.
- **Metadata**: `preserves_hit_geometry` tells a consumer that control positions survive; `identity` declares an exact no-op; `input_radius` the neighbourhood needed when a viewport crops the input.
- **External textures**: `GpuOptions::external` maps an `external_texture()` id to the program's texture on the same device.

## The effects slot

A renderer asks `effects()` for the registry. Code that only names effects asks `installed_effects()`, the registry installed at the slot `mrender.vector.effects` (`mlibs.compose`). A program that draws pixels installs it at its root (`install_effects()`); a terminal does not and carries no effect.

A program's own effects are [effects.md](effects.md). On Metal the shaders are compiled for IEEE arithmetic without contraction.
