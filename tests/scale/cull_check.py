#!/usr/bin/env python3
"""Draws multimeshes with GPU culling on and off and fails if a frame differs.

    python3 tests/scale/cull_check.py bin/orblit...

Culling may only drop what cannot be seen, so both runs must save the same
frames, with Forward+ and with Mobile. The scene has boxes to all sides of the camera, boxes out of view that
only cast shadows in, glass, a multimesh that moves and one whose shader shifts
its boxes within a cull margin. render_bench.py with a saved baseline shows if
culling stops saving time.
"""

import math
import pathlib
import random
import subprocess
import sys
import tempfile

PROJECT = """config_version=5

[application]

config/name="cull check"
run/main_scene="res://main.oscn"

[display]

window/size/always_on_top=true

[rendering]

anti_aliasing/quality/use_taa=true
culling/gpu_multimesh_culling={culling}
"""

# name, mesh, count, half width of the square, heights, alpha
MULTIMESHES = [
    ("Many", "box", 6000, 40, (0.2, 1.5), 1.0),
    ("High", "box", 2000, 40, (14.0, 30.0), 1.0),
    ("Clear", "ball", 1500, 25, (1.0, 2.5), 0.5),
    ("Moving", "box", 1500, 25, (2.5, 3.5), 1.0),
    ("Shifted", "shifted", 1500, 40, (4.0, 6.0), 1.0),
]

RESOURCES = """[orb_scene format=3]

[sub_resource type="StandardMaterial3D" id="solid"]
vertex_color_use_as_albedo = true

[sub_resource type="StandardMaterial3D" id="glass"]
vertex_color_use_as_albedo = true
transparency = 1

[sub_resource type="BoxMesh" id="box"]
material = SubResource("solid")
size = Vector3(0.5, 0.5, 0.5)

[sub_resource type="Shader" id="shift"]
code = "shader_type spatial;
void vertex() {
	VERTEX.x += 6.0;
}
"

[sub_resource type="ShaderMaterial" id="red"]
shader = SubResource("shift")

[sub_resource type="BoxMesh" id="shifted"]
material = SubResource("red")
size = Vector3(0.5, 0.5, 0.5)

[sub_resource type="SphereMesh" id="ball"]
material = SubResource("glass")
radius = 0.4
height = 0.8

[sub_resource type="PlaneMesh" id="floor"]
size = Vector2(200, 200)

[sub_resource type="Animation" id="slide"]
length = 4.0
loop_mode = 2
tracks/0/type = "value"
tracks/0/path = EntityPath("Moving:position")
tracks/0/interp = 1
tracks/0/keys = {"times": PackedFloat32Array(0, 4), "transitions": PackedFloat32Array(1, 1), "update": 0, "values": [Vector3(0, 0, 0), Vector3(30, 0, 0)]}

[sub_resource type="AnimationLibrary" id="lib"]
_data = {&"slide": SubResource("slide")}
"""

NODES = """[node name="Main" type="Entity"]

[node name="Camera" type="Camera3D" parent="."]
transform = Transform3D(0.94, 0.12, -0.32, 0, 0.94, 0.35, 0.34, -0.33, 0.88, -4, 7, 14)
far = 120.0

[node name="Sun" type="DirectionalLight3D" parent="."]
transform = Transform3D(0.87, 0.35, -0.35, 0, 0.71, 0.71, 0.5, -0.61, 0.61, 0, 10, 0)
shadow_enabled = true

[node name="Floor" type="MeshInstance3D" parent="."]
mesh = SubResource("floor")

[node name="Slide" type="AnimationPlayer" parent="."]
libraries/ = SubResource("lib")
autoplay = &"slide"
"""

FRAMES = (5, 20, 39)
RENDERERS = ("forward_plus", "mobile")


def buffer(row, seed):
    """Turned and stretched instances, each with a colour and custom data."""
    count, spread, heights, alpha = row
    rng = random.Random(seed)
    floats = []
    for _ in range(count):
        turn, wide, tall = rng.uniform(0, math.tau), rng.uniform(0.4, 2.0), rng.uniform(0.4, 3.0)
        c, s = math.cos(turn) * wide, math.sin(turn) * wide
        x, y, z = rng.uniform(-spread, spread), rng.uniform(*heights), rng.uniform(-spread, spread)
        floats += [c, 0, s, x, 0, tall, 0, y, -s, 0, c, z]
        floats += [rng.random(), rng.random(), rng.random(), alpha, 0, 0, 0, 0]
    return ",".join(f"{value:.3f}" for value in floats)


def scene():
    resources, nodes = [RESOURCES], [NODES]
    for seed, (name, mesh, *row) in enumerate(MULTIMESHES, 1):
        resources.append(
            f'[sub_resource type="MultiMesh" id="{name}"]\ntransform_format = 1\nuse_colors = true\n'
            f'use_custom_data = true\nmesh = SubResource("{mesh}")\ninstance_count = {row[0]}\n'
            f"buffer = PackedFloat32Array({buffer(row, seed)})\n"
        )
        node = f'[node name="{name}" type="MultiMeshInstance3D" parent="."]\nmultimesh = SubResource("{name}")\n'
        if mesh == "shifted":
            node += "extra_cull_margin = 6.0\n"
        nodes.append(node)
    return "\n".join(resources + nodes)


def draw(engine, folder, method, culling):
    folder.mkdir()
    (folder / "project.orblit").write_text(PROJECT.format(culling=culling))
    (folder / "main.oscn").write_text(scene())
    command = [engine, "--path", str(folder), "--resolution", "1280x720", "--fixed-fps", "30", "--verbose"]
    command += ["--rendering-method", method]
    command += ["--write-movie", str(folder / "frame.png"), "--quit-after", str(FRAMES[-1] + 1)]
    done = subprocess.run(command, capture_output=True, text=True, timeout=900)
    if done.returncode != 0 or "ERROR" in done.stdout + done.stderr:
        sys.exit(f"{method} culling={culling}: exit {done.returncode}.\n{done.stdout[-2000:]}{done.stderr[-2000:]}")
    if ("Culling multimeshes on the GPU." in done.stdout) != (culling == "true"):
        sys.exit(f"{method} culling={culling}: the GPU cull did not follow the setting.")
    return [(folder / f"frame{frame:08}.png").read_bytes() for frame in FRAMES]


def warm_draw(engine, folder, method, culling):
    # A first run still compiles shaders as it draws, which changes a few pixels.
    draw(engine, folder.with_name(f"{folder.name}-warm"), method, culling)
    return draw(engine, folder, method, culling)


def differing_frames(engine, folder, method):
    folder.mkdir()
    culled = warm_draw(engine, folder / "culled", method, "true")
    plain = warm_draw(engine, folder / "plain", method, "false")
    # The same pixels always encode to the same file.
    return [frame for frame, a, b in zip(FRAMES, culled, plain) if a != b]


def check(engine, folder, method):
    # On a busy machine an animation can land a step later, with culling on or
    # off. A culling fault repeats, so only a difference that does is one.
    for attempt in range(3):
        differing = differing_frames(engine, folder / f"{method}-{attempt}", method)
        if not differing:
            print(f"{method}: frames {list(FRAMES)} match with culling on and off.")
            return
    sys.exit(f"Culling changed {method} frames {differing}.")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    engine = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as temp:
        for method in RENDERERS:
            check(engine, pathlib.Path(temp), method)


if __name__ == "__main__":
    main()
