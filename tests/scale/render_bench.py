#!/usr/bin/env python3
"""Times three render scenes by pass and fails a run that got slower.

    python3 tests/scale/render_bench.py bin/orblit... --out now.json
    python3 tests/scale/render_bench.py bin/orblit... --baseline now.json

Each scene is written to a temporary project and drawn in a window kept on top,
because a hidden window draws nothing. Times come from --gpu-profile. Other load
and GPU clock changes move them, so each scene keeps the fastest of --repeat runs
and the machine should be idle.

shortcut: a light scene's GPU time can double when the GPU drops its clock. Run
again before trusting a GPU failure. Lock the clock if a CI machine runs this.
"""

import argparse
import json
import pathlib
import random
import re
import subprocess
import sys
import tempfile

PASS_LINE = re.compile(r"\t-(.+): ([\d.]+)ms, cpu ([\d.]+)ms")

PROJECT = """config_version=5

[application]

config/name="render bench"
run/main_scene="res://main.oscn"

[display]

window/size/always_on_top=true
window/vsync/vsync_mode=0

[rendering]

scaling_3d/scale=2.0
"""


def transform(x, y, z):
    return f"Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, {x:.2f}, {y:.2f}, {z:.2f})"


def scene(sub_resources, nodes, far):
    head = [
        "[orb_scene format=3]",
        "",
        '[sub_resource type="BoxMesh" id="box"]',
        "size = Vector3(0.3, 0.3, 0.3)",
        "",
    ]
    root = [
        '[node name="Main" type="Entity"]',
        "",
        '[node name="Camera" type="Camera3D" parent="."]',
        "transform = " + transform(0, 3, 0),
        f"far = {far:.1f}",
        "",
        '[node name="Sun" type="DirectionalLight3D" parent="."]',
        "transform = Transform3D(0.87, 0.35, -0.35, 0, 0.71, 0.71, 0.5, -0.61, 0.61, 0, 10, 0)",
        "shadow_enabled = true",
        "",
    ]
    return "\n".join(head + sub_resources + root + nodes) + "\n"


def mesh_node(name, mesh, x, y, z):
    return [
        f'[node name="{name}" type="MeshInstance3D" parent="."]',
        "transform = " + transform(x, y, z),
        f'mesh = SubResource("{mesh}")',
        "",
    ]


def instances(count):
    """One MultiMesh on a square grid. The camera sees about a tenth."""
    side = max(1, round(count**0.5))
    rng = random.Random(1)
    floats = []
    for i in range(side * side):
        x = i % side - side / 2 + rng.uniform(-0.3, 0.3)
        z = i // side - side / 2 + rng.uniform(-0.3, 0.3)
        floats.append(f"1,0,0,{x:.2f},0,1,0,0,0,0,1,{z:.2f}")
    resources = [
        '[sub_resource type="MultiMesh" id="many"]',
        "transform_format = 1",
        'mesh = SubResource("box")',
        f"instance_count = {side * side}",
        f"buffer = PackedFloat32Array({','.join(floats)})",
        "",
    ]
    nodes = ['[node name="Many" type="MultiMeshInstance3D" parent="."]', 'multimesh = SubResource("many")', ""]
    return scene(resources, nodes, max(20.0, side / 3))


def meshes(count):
    """Many nodes that share one mesh."""
    side = max(1, round(count**0.5))
    nodes = []
    for i in range(side * side):
        nodes += mesh_node(f"M{i}", "box", i % side - side / 2, 0, -(i // side))
    return scene([], nodes, float(side))


def hidden(count):
    """A street of walls with small things hidden behind them."""
    resources = ['[sub_resource type="BoxMesh" id="wall"]', "size = Vector3(8, 20, 1)", ""]
    nodes = []
    for i in range(100):
        nodes += mesh_node(f"W{i}", "wall", (i % 10 - 4.5) * 9, 5, -6 - (i // 10) * 8)
    rng = random.Random(2)
    for i in range(count):
        x, y, z = rng.uniform(-45, 45), rng.uniform(0, 4), rng.uniform(-90, -8)
        nodes += mesh_node(f"H{i}", "box", x, y, z)
    return scene(resources, nodes, 200.0)


SCENES = {"instances": (instances, 1_000_000), "meshes": (meshes, 10_000), "hidden": (hidden, 5_000)}


def parse(output):
    """Returns the pass times of each report. The first report covers loading."""
    reports = []
    for line in output.splitlines():
        if line.startswith("GPU PROFILE"):
            reports.append({})
        elif reports and (match := PASS_LINE.match(line)):
            reports[-1][match[1]] = (float(match[2]), float(match[3]))
    return reports[1:]


def average(reports):
    names = sorted({name for report in reports for name in report})
    result = {"reports": len(reports)}
    for index, key in enumerate(("gpu", "cpu")):
        passes = {n: round(sum(r.get(n, (0, 0))[index] for r in reports) / len(reports), 3) for n in names}
        result[f"{key}_msec"] = passes
        result[f"{key}_total"] = round(sum(passes.values()), 3)
    return result


def best(runs):
    """Takes the fastest GPU total and the fastest CPU total of the runs."""
    result = dict(runs[0])
    for key in ("gpu", "cpu"):
        fastest = min(runs, key=lambda run: run[f"{key}_total"])
        result[f"{key}_msec"] = fastest[f"{key}_msec"]
        result[f"{key}_total"] = fastest[f"{key}_total"]
    return result


def slower(baseline, results, tolerance):
    """Lists each scene total that grew past the tolerance and 0.2 ms of noise.

    A scene the baseline has no run of the same size for is listed too.
    """
    failed = []
    for name, now in results.items():
        before = baseline.get(name)
        if not before or before.get("count") != now["count"]:
            failed.append(f"{name}: the baseline has no run of {now['count']} things")
            continue
        for key in ("gpu_total", "cpu_total"):
            if now[key] > before[key] * (1 + tolerance) + 0.2:
                failed.append(f"{name} {key}: {before[key]} ms to {now[key]} ms")
    return failed


def run(engine, folder, frames):
    command = [engine, "--path", str(folder), "--resolution", "1920x1080", "--disable-vsync"]
    command += ["--gpu-profile", "--quit-after", str(frames)]
    done = subprocess.run(command, capture_output=True, text=True, timeout=900)
    reports = parse(done.stdout)
    if done.returncode != 0 or not reports:
        why = f"no timings. Exit {done.returncode}. A report needs two seconds, so --frames may be too low."
        sys.exit(f"{folder.name}: {why}\n{done.stdout[-2000:]}{done.stderr[-2000:]}")
    return average(reports)


def self_test():
    output = "GPU PROFILE (total 9ms): \n\t-A: 9ms, cpu 9ms\nGPU PROFILE (total 1ms): \n\t-A: 1.5ms, cpu 0.5ms\n"
    result = average(parse(output))
    assert result["gpu_total"] == 1.5 and result["cpu_total"] == 0.5 and result["reports"] == 1
    now = {"s": {**result, "count": 2}}
    before = {"gpu_total": 1.0, "cpu_total": 0.5, "count": 2}
    assert slower({"s": before}, now, 0.1) == ["s gpu_total: 1.0 ms to 1.5 ms"]
    assert slower({"s": {**before, "gpu_total": 1.4}}, now, 0.1) == []
    assert slower({}, now, 0.1) == ["s: the baseline has no run of 2 things"]
    assert slower({"s": {**before, "count": 3}}, now, 0.1) == ["s: the baseline has no run of 2 things"]
    assert best([result, {**result, "gpu_total": 1.0}])["gpu_total"] == 1.0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("engine")
    parser.add_argument("--scene", choices=SCENES, action="append")
    parser.add_argument("--count", type=int, help="things in each scene")
    parser.add_argument("--frames", type=int, default=1800)
    parser.add_argument("--repeat", type=int, default=3)
    parser.add_argument("--out", type=pathlib.Path)
    parser.add_argument("--baseline", type=pathlib.Path)
    parser.add_argument("--tolerance", type=float, default=0.1)
    options = parser.parse_args()
    self_test()
    engine = str(pathlib.Path(options.engine).resolve())
    results = {}
    with tempfile.TemporaryDirectory() as temp:
        for name in options.scene or SCENES:
            build, count = SCENES[name]
            count = options.count or count
            folder = pathlib.Path(temp) / name
            folder.mkdir()
            (folder / "project.orblit").write_text(PROJECT)
            (folder / "main.oscn").write_text(build(count))
            results[name] = best([run(engine, folder, options.frames) for _ in range(options.repeat)])
            results[name]["count"] = count
            print(f"{name}: gpu {results[name]['gpu_total']} ms, cpu {results[name]['cpu_total']} ms")
    if options.out:
        options.out.write_text(json.dumps(results, indent=1) + "\n")
    if options.baseline:
        failed = slower(json.loads(options.baseline.read_text()), results, options.tolerance)
        if failed:
            sys.exit("Failed against the baseline:\n" + "\n".join(failed))


if __name__ == "__main__":
    main()
