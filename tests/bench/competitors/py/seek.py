"""Blender's side of src/seek.cpp (EV4): a 64-joint animated hierarchy sought to 2000 times in two orders, through
Scene.frame_set, which is how Blender evaluates an animation at a moment (the depsgraph evaluates every object, its
animation and its parents, and writes the values back to the datablocks). Timed is frame_set alone: reading the
joints is this script's Python, and is not billed to Blender. The data is the other side's (`--data FILE`, written
by omui-bench-seek): the same keys at the same times, linear.

    blender -b --python seek.py -- --data FILE [--reference FILE]

One JSON line: the series, the median and p95 microseconds of a seek, whether the second order gave the same bits
for each time, the digest of the first order's results and, with the other side's references, the largest difference
from them. One round a process (Blender starts in about a second): the rounds are a series of processes.
"""
import hashlib
import json
import struct
import sys
import time

import bpy

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []


def option(name, fallback=None):
    return args[args.index(name) + 1] if name in args else fallback


with open(option("--data"), encoding="utf-8") as handle:
    data = json.load(handle)
reference = None
if option("--reference"):
    with open(option("--reference"), encoding="utf-8") as handle:
        reference = json.load(handle)

fps = data["fps"]
scene = bpy.context.scene
scene.render.fps = fps
scene.render.fps_base = 1.0
scene.frame_start, scene.frame_end = 0, int(round(data["duration"] * fps))
for obj in list(bpy.data.objects):
    bpy.data.objects.remove(obj, do_unlink=True)

nodes = []
for index, parent in enumerate(data["parents"]):
    node = bpy.data.objects.new(f"n{index}", None)
    node.rotation_mode = "QUATERNION"
    scene.collection.objects.link(node)
    if parent >= 0:
        node.parent = nodes[parent]
    nodes.append(node)


def curve(action, path, index, frames, values):
    fcurve = action.fcurves.new(path, index=index)
    fcurve.keyframe_points.add(len(frames))
    coordinates = [0.0] * (2 * len(frames))
    coordinates[0::2] = frames
    coordinates[1::2] = values
    fcurve.keyframe_points.foreach_set("co", coordinates)
    for point in fcurve.keyframe_points:
        point.interpolation = "LINEAR"
    fcurve.update()


for track in data["tracks"]:
    node = nodes[track["joint"]]
    action = bpy.data.actions.new(f"a{track['joint']}")
    frames = [t * fps for t in track["times"]]
    translation, rotation, scale = track["translation"], track["rotation"], track["scale"]
    for axis in range(3):
        curve(action, "location", axis, frames, translation[axis::3])
        curve(action, "scale", axis, frames, scale[axis::3])
    # The data's quaternions are x y z w; Blender's are w x y z.
    for component, source in enumerate((3, 0, 1, 2)):
        curve(action, "rotation_quaternion", component, frames, rotation[source::4])
    # Bound once it has its curves: an action plays by its slot (Blender 4.4 on), which its first curve makes.
    node.animation_data_create()
    node.animation_data.action = action
    if hasattr(node.animation_data, "action_slot"):
        node.animation_data.action_slot = action.slots[0]

floats = len(nodes) * 10


def seek(moment):
    frame = moment * fps
    whole = int(frame)
    scene.frame_set(whole, subframe=frame - whole)


def read():
    out = []
    for node in nodes:
        location, rotation, scale = node.location, node.rotation_quaternion, node.scale
        out.extend((location.x, location.y, location.z, rotation.x, rotation.y, rotation.z, rotation.w, scale.x, scale.y, scale.z))
    return out


def digest(values):
    return hashlib.sha256(struct.pack(f"<{len(values)}f", *values)).hexdigest()[:16]


times = data["seeks"]
shuffled = sorted(range(len(times)), key=lambda index: (index * 2654435761) & 0xFFFFFFFF)


def run(order):
    digests, spent = {}, []
    for index in order:
        begun = time.perf_counter_ns()
        seek(times[index])
        spent.append((time.perf_counter_ns() - begun) / 1000.0)
        values = read()
        digests[index] = digest(values)
    return digests, spent


run(range(len(times)))  # warm up
forward, spent_forward = run(range(len(times)))
other, spent_other = run(shuffled)
same = all(forward[index] == other[index] for index in forward)
spent = sorted(spent_forward + spent_other)

def apart(values, others):
    """The largest difference of two reads, joint by joint; q and -q are one rotation."""
    most = 0.0
    for at in range(0, floats, 10):
        turned = -1.0 if sum(a * b for a, b in zip(values[at + 3:at + 7], others[at + 3:at + 7])) < 0 else 1.0
        for index in range(at, at + 10):
            most = max(most, abs(values[index] * (turned if at + 3 <= index < at + 7 else 1.0) - others[index]))
    return most


largest = None
if reference:
    largest = 0.0
    for probe in reference["probes"]:
        seek(probe["time"])
        largest = max(largest, apart(read(), probe["values"]))
    if largest > 1e-3:
        sys.exit(f"seek.py: {largest} from the other side's joints at the most: not the same animation, so its time says nothing")

print(json.dumps({
    "series": "blender", "scene": "seek-64x121", "version": bpy.app.version_string, "seeks": len(times), "rounds": 1,
    "median_us": spent[len(spent) // 2], "p95_us": spent[int(len(spent) * 0.95)], "same_bits": same,
    "digest": hashlib.sha256("".join(forward[index] for index in range(len(times))).encode()).hexdigest()[:16],
    "largest_difference_from_hanim": largest,
}))
