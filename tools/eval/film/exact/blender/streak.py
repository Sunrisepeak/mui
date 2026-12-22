"""Blender's side of `eval exact --scene streak`: a flat disc (radius 30, #111111 as light) from (40, 180) to (600, 180)
in half a second, 640 × 360 at 30 a second on white, the shutter half open and centred on the frame. Cycles, an
orthographic camera a unit a pixel, light as it is (the Standard view, no look), eight bits.

    blender -b --python streak.py -- --out DIR [--samples 256]
"""
import argparse
import sys

import bpy

asked = argparse.ArgumentParser()
asked.add_argument("--out", required=True)
asked.add_argument("--samples", type=int, default=256)
asked = asked.parse_args(sys.argv[sys.argv.index("--") + 1:])

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = asked.samples
scene.cycles.use_denoising = False
scene.cycles.use_adaptive_sampling = False
scene.cycles.pixel_filter_type = "BOX"
scene.render.resolution_x, scene.render.resolution_y, scene.render.resolution_percentage = 640, 360, 100
scene.render.fps = 30
scene.render.use_motion_blur = True
scene.render.motion_blur_shutter = 0.5
scene.render.motion_blur_position = "CENTER"
scene.view_settings.view_transform = "Standard"
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_depth = "8"
scene.render.dither_intensity = 0
scene.frame_start, scene.frame_end = 0, 14

world = bpy.data.worlds.new("white")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (1, 1, 1, 1)

camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
camera.data.type = "ORTHO"
camera.data.ortho_scale = 640
camera.location = (0, 0, 10)
scene.collection.objects.link(camera)
scene.camera = camera

bpy.ops.mesh.primitive_circle_add(vertices=720, radius=30, fill_type="NGON")
disc = bpy.context.object
light = ((0x11 / 255 + 0.055) / 1.055) ** 2.4
material = bpy.data.materials.new("ink")
material.use_nodes = True
nodes = material.node_tree.nodes
nodes.clear()
emission, output = nodes.new("ShaderNodeEmission"), nodes.new("ShaderNodeOutputMaterial")
emission.inputs[0].default_value = (light, light, light, 1)
material.node_tree.links.new(emission.outputs[0], output.inputs[0])
disc.data.materials.append(material)
# Frame 0 is the start, frame 15 the end: a pixel is a unit, the stage's middle at 0.
for frame, x in ((0, 40 - 320), (15, 600 - 320)):
    disc.location = (x, 0, 0)
    disc.keyframe_insert("location", frame=frame)
for curve in disc.animation_data.action.fcurves:
    for key in curve.keyframe_points:
        key.interpolation = "LINEAR"

scene.render.filepath = asked.out + "/f"
bpy.ops.render.render(animation=True)
