#!/usr/bin/env python3

if __name__ != "__main__":
    raise ImportError(f"{__name__} should not be used as a module.")

import os
import sys
import tempfile
from collections.abc import Callable
from typing import Any

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../"))

import methods
from opengl_shader_builders import build_opengl_header
from rendering_device_shader_builders import build_raw_header, build_rendering_device_header

FUNC_PATH_KWARGS: list[tuple[Callable[..., None], str, dict[str, Any]]] = [
    (
        build_opengl_header,
        "tests/python_build/fixtures/opengl/vertex_fragment.out",
        {"shader": "tests/python_build/fixtures/opengl/vertex_fragment.glsl"},
    ),
    (
        build_raw_header,
        "tests/python_build/fixtures/glsl/compute.out",
        {"shader": "tests/python_build/fixtures/glsl/compute.glsl"},
    ),
    (
        build_raw_header,
        "tests/python_build/fixtures/glsl/vertex_fragment.out",
        {"shader": "tests/python_build/fixtures/glsl/vertex_fragment.glsl"},
    ),
    (
        build_rendering_device_header,
        "tests/python_build/fixtures/rendering_device_glsl/compute.out",
        {"shader": "tests/python_build/fixtures/rendering_device_glsl/compute.glsl"},
    ),
    (
        build_rendering_device_header,
        "tests/python_build/fixtures/rendering_device_glsl/vertex_fragment.out",
        {"shader": "tests/python_build/fixtures/rendering_device_glsl/vertex_fragment.glsl"},
    ),
]


def count_module_detection_failures() -> int:
    """A module folder holds SCsub, config.py and <folder>_register.h. The old register_types.h is not enough."""
    failures = 0
    with tempfile.TemporaryDirectory() as root:
        for name, register_file in (("found", "found_register.h"), ("old_name", "register_types.h")):
            os.makedirs(os.path.join(root, name))
            for file in ("SCsub", "config.py", register_file):
                open(os.path.join(root, name, file), "w").close()
        if list(methods.detect_modules(root)) != ["found"]:
            failures += 1
    return failures


def main() -> int:
    ret = count_module_detection_failures()

    for func, path, kwargs in FUNC_PATH_KWARGS:
        if os.path.exists(out_path := os.path.abspath(path)):
            with open(out_path, "rb") as file:
                raw = file.read()
            func(path, **kwargs)
            with open(out_path, "rb") as file:
                if raw != file.read():
                    ret += 1
        else:
            func(path, **kwargs)
            ret += 1

    return ret


sys.exit(main())
