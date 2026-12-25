"""Blender 5.2 --background --factory-startup --python-exit-code 1 --python tools/encode-fleet-review.py -- <folder>"""
from pathlib import Path
import struct
import sys

import bpy


root = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
scene = bpy.context.scene
render = scene.render
render.use_sequencer = True
render.resolution_percentage = 100
render.fps = 12
render.fps_base = 1
render.image_settings.media_type = "VIDEO"
render.image_settings.file_format = "FFMPEG"
render.ffmpeg.format = "MPEG4"
render.ffmpeg.codec = "H264"
render.ffmpeg.constant_rate_factor = "HIGH"
# Screenshots are already display-referred.
scene.view_settings.view_transform = "Standard"
scene.frame_start = 1


def encode(title, machines):
    files = [root / f"{tag}-{i:03}.png" for tag in machines for i in range(60)]
    dimensions = set()
    for path in files:
        with path.open("rb") as stream:
            header = stream.read(24)
            if header[:8] != b"\x89PNG\r\n\x1a\n":
                raise ValueError(path)
            dimensions.add(struct.unpack(">II", header[16:24]))
    if len(dimensions) != 1:
        raise ValueError(dimensions)
    render.resolution_x, render.resolution_y = dimensions.pop()
    scene.frame_end = len(files)
    scene.frame_set(1)
    track = scene.sequence_editor_create().strips.new_image(
        title, filepath=str(files[0]), channel=1, frame_start=1)
    for path in files[1:]:
        track.elements.append(path.name)
    track.frame_final_duration = len(files)
    render.filepath = str(root / f"{title}.mp4")
    bpy.ops.render.render(animation=True)
    scene.sequence_editor_clear()
    print(f"Encoded {title} ({len(files)} frames)")


if (root / "Cut-000.png").exists():
    encode("Earthwork", ["Cut", "Scoop", "Load", "Haul", "Tip", "Grade", "Ford"])
else:
    encode("Machines", ["D6", "L120H", "EC300E", "A30G", "FMX"])
    encode("Loading", ["Load-A30G", "Load-FMX"])
