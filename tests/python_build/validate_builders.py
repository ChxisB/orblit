#!/usr/bin/env python3

if __name__ != "__main__":
    raise ImportError(f"{__name__} should not be used as a module.")

import contextlib
import io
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


def make_module(root: str, folder: str, register_file: str) -> None:
    os.makedirs(os.path.join(root, folder))
    for file in ("SConscript", "config.py", register_file):
        open(os.path.join(root, folder, file), "w").close()


def count_module_detection_failures() -> int:
    """A module folder holds SConscript, config.py and <folder>_register.h. The old register_types.h is not enough."""
    failures = 0
    with tempfile.TemporaryDirectory() as root:
        make_module(root, "found", "found_register.h")
        make_module(root, "old_name", "register_types.h")
        with contextlib.redirect_stderr(io.StringIO()):  # the warning has its own check below
            found = list(methods.detect_modules(root))
        if found != ["found"]:
            failures += 1
    return failures


def count_old_name_warning_failures() -> int:
    """A folder that still has register_types.h is skipped with a warning that says how to fix it."""
    failures = 0
    with tempfile.TemporaryDirectory() as root:
        make_module(root, "found", "found_register.h")
        make_module(root, "old_name", "register_types.h")
        warned = io.StringIO()
        with contextlib.redirect_stderr(warned):
            methods.detect_modules(root)
        text = warned.getvalue()
        if "old_name" not in text or "old_name_register.h" not in text:
            failures += 1
        if "found" in text.replace("old_name_register.h", ""):
            failures += 1
        quiet = io.StringIO()
        with contextlib.redirect_stderr(quiet):
            methods.detect_modules(root, recursive=True)
        if "old_name_register.h" not in quiet.getvalue():
            failures += 1
    return failures


def count_grouped_detection_failures() -> int:
    """Built-in modules sit at the top or one group folder down. A group folder is not a module."""
    with tempfile.TemporaryDirectory() as root:
        make_module(root, "top", "top_register.h")
        make_module(root, "group/alpha", "alpha_register.h")
        make_module(root, "group/nested/deep", "deep_register.h")
        make_module(root, "other/beta", "beta_register.h")
        return int(list(methods.detect_grouped_modules(root)) != ["alpha", "beta", "top"])


def count_duplicate_module_failures() -> int:
    """The same folder name in two groups is an error. It must not overwrite the first module."""
    with tempfile.TemporaryDirectory() as root:
        make_module(root, "one/same", "same_register.h")
        make_module(root, "two/same", "same_register.h")
        try:
            methods.detect_grouped_modules(root)
        except ValueError:
            return 0
        return 1


def main() -> int:
    ret = (
        count_module_detection_failures()
        + count_old_name_warning_failures()
        + count_grouped_detection_failures()
        + count_duplicate_module_failures()
    )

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
