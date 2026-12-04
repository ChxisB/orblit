"""Turns GLSL shaders into C++ headers during the build."""

import os.path

from methods import compress_buffer, format_buffer, generated_wrapper, to_raw_cstring

_RAYTRACING_STAGES = ["raygen", "any_hit", "closest_hit", "miss", "intersection"]
_STAGES = ["vertex", "fragment", "compute"] + _RAYTRACING_STAGES


class _Shader:
    def __init__(self):
        self.stage = ""
        self.code = {stage: [] for stage in _STAGES}
        self.included = {stage: [] for stage in _STAGES}


def _include_name(line):
    return line.replace("#include ", "").strip()[1:-1]


def _sibling(path, name):
    """`name` as written in an include of `path`, made relative to the working folder."""
    return os.path.relpath(os.path.dirname(path) + "/" + name)


def _read_includes(line, file, path, shader):
    """Read in the file of each include line, from `line` on. Returns the first other line."""
    while "#include " in line:
        name = _include_name(line)
        # `plugins/` paths start at the repository root. Others start at the including file.
        target = os.path.relpath(name) if name.startswith("plugins/") else _sibling(path, name)
        # Each file goes into a stage once. Lines before the first stage take no includes.
        included = shader.included.get(shader.stage)
        if included is not None and target not in included:
            included.append(target)
            _read(target, shader)
        line = next(file, "")
    return line


def _read(path, shader):
    with open(path, "r", encoding="utf-8") as file:
        for line in file:
            line = line.partition("//")[0]
            stage = next((name for name in _STAGES if f"#[{name}]" in line), "")
            if stage:
                shader.stage = stage
                continue
            # The line after a run of includes is taken as code, even when it is a marker.
            line = _read_includes(line, file, path, shader)
            if shader.stage:
                shader.code[shader.stage].append(line.rstrip("\n"))


def _setup_call(code):
    """The setup function of a shader and the code of each of its arguments, or None."""
    raytracing = [code[stage] for stage in _RAYTRACING_STAGES]
    if any(raytracing):
        return "setup_raytracing", [lines or None for lines in raytracing]
    if code["compute"]:
        return "setup", [None, None, code["compute"]]
    return "setup", [code["vertex"], code["fragment"], None]


def build_rendering_device_header(filename: str, shader: str) -> None:
    _read(shader, parsed := _Shader())
    stem = os.path.basename(shader).replace(".glsl", "")
    class_name = stem.title().replace("_", "").replace(".", "") + "ShaderRD"
    setup_function, stages = _setup_call(parsed.code)

    # All stages go into one compressed buffer, each ending with a null.
    buffer = b""
    arguments = []
    for lines in stages:
        if lines is None:
            arguments.append("nullptr")
        else:
            arguments.append(f"_code.get_data() + {len(buffer)}")
            buffer += "\n".join(lines).encode() + b"\n\0"
    compressed = compress_buffer(buffer)

    with generated_wrapper(filename) as file:
        file.write(f"""\
#include "systems/rendering/renderer_rendering_device/shader_rendering_device.h"

class {class_name} : public ShaderRD {{
public:
	{class_name}() {{
		static const uint8_t _code_compressed[] = {{
			{format_buffer(compressed, 3)}
		}};
		const CharString _code = _decompress_code(_code_compressed, {len(compressed)}, {len(buffer)});

		{setup_function}({", ".join(arguments)}, "{class_name}");
	}}
}};
""")


def build_rendering_device_headers(target, source, env):
    env.NoCache(target)
    for src in source:
        build_rendering_device_header(f"{src}.gen.h", str(src))


def _expand_includes(path):
    """The text of `path`, with each include line replaced by the file it names."""
    parts = []
    with open(path, "r", encoding="utf-8") as file:
        for line in file:
            while "#include " in line:
                parts.append(_expand_includes(_sibling(path, _include_name(line))))
                line = next(file, "")
            parts.append(line)
    return "".join(parts)


def build_raw_header(filename: str, shader: str) -> None:
    code = _expand_includes(shader)
    symbol = os.path.basename(shader).replace(".glsl", "_shader_glsl")

    with generated_wrapper(filename) as file:
        file.write(f"static const char {symbol}[] = {{\n{to_raw_cstring(code)}\n}};\n")


def build_raw_headers(target, source, env):
    env.NoCache(target)
    for src in source:
        build_raw_header(f"{src}.gen.h", str(src))
