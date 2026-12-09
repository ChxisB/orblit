"""Turns GLSL ES shaders into C++ headers during the build."""

import os.path

from methods import compress_buffer, format_buffer, generated_wrapper

# A `#[name]` line opens one of these. Only vertex and fragment code reaches the header.
_SECTIONS = ["specializations", "vertex", "fragment", "raygen", "any_hit", "closest_hit", "miss", "intersection"]


class _Shader:
    """What a shader and its includes declare."""

    def __init__(self):
        self.section = ""
        self.code = {"vertex": [], "fragment": []}
        self.included = {"vertex": [], "fragment": []}
        self.variants = []  # (name, define)
        self.specializations = []  # (name, on by default)
        self.uniforms = {}  # Keys only, in the order they are declared.
        self.texunits = {}  # name: texture unit
        self.ubos = {}  # name: binding
        self.feedbacks = []  # (name, specialization)


def _without(text, *words):
    for word in words:
        text = text.replace(word, "")
    return text


def _declared_names(declaration):
    """The names in `vec4 a[4], b`, as `["a", "b"]`."""
    parts = (part.strip() for part in declaration.split(","))
    return [part[part.rfind(" ") + 1 :].split("[")[0] for part in parts]


def _read_uniforms(line, shader):
    """Uniforms, told apart by a `// texunit:` or `// ubo:` comment."""
    if "uniform" not in line:
        return
    lower = line.lower()

    if "texunit:" in lower:
        binding = line.partition(":")[2].strip()
        unit = "-1" if binding == "auto" else str(int(binding))
        declaration = line[: lower.find("//")]
        for name in _declared_names(_without(declaration, "uniform", "highp", ";")):
            shader.texunits.setdefault(name, unit)
    elif "ubo:" in lower:
        binding = str(int(line.partition(":")[2].strip()))
        declaration = line[: lower.find("//")]
        block = declaration[declaration.find("uniform") + len("uniform") :]
        for name in _declared_names(_without(block, "highp", ";", "{").strip()):
            shader.ubos.setdefault(name, binding)
    elif "{" not in line and ";" in line:
        for name in _declared_names(_without(line, "uniform", ";")):
            shader.uniforms[name] = None


def _read_feedback(line, shader):
    """`out vec3 name; // tfb:FLAG` captures `name` when the specialization FLAG is on."""
    if not line.strip().startswith(("out ", "flat ")) or "tfb:" not in line:
        return
    declaration = _without(line, "flat ", "out ", "highp ", ";")
    declaration = declaration[declaration.find(" ") :].strip()
    if "//" in declaration:
        name, comment = declaration.split("//")
        if "tfb:" in comment:
            shader.feedbacks.append((name.strip(), comment.replace("tfb:", "").strip()))


def _read_heading(line, shader):
    """Take in a mode, specialization or `#[section]` line. False for a line of code."""
    if "=" in line and shader.section == "":
        name, _, define = line.partition("=")
        shader.variants.append((name.strip().upper(), define.strip()))
    elif "=" in line and shader.section == "specializations":
        name, _, value = line.partition("=")
        shader.specializations.append((name.strip(), value.strip().upper() in ["TRUE", "1"]))
    elif "#[modes]" not in line:
        section = next((name for name in _SECTIONS if f"#[{name}]" in line), "")
        if not section:
            return False
        shader.section = section
    return True


def _read_includes(line, file, path, shader):
    """Read in the file of each include line, from `line` on. Returns the first other line."""
    while "#include " in line:
        name = line.replace("#include ", "").strip()[1:-1]
        target = os.path.relpath(os.path.dirname(path) + "/" + name)
        # Each file goes into a stage once. Other sections take no includes.
        included = shader.included.get(shader.section)
        if included is not None and target not in included:
            included.append(target)
            _read(target, shader)
        line = next(file, "")
    return line


def _read(path, shader):
    with open(path, "r", encoding="utf-8") as file:
        for line in file:
            if _read_heading(line, shader):
                continue
            # The line after a run of includes is taken as code, even when it is a marker.
            line = _read_includes(line, file, path, shader)
            _read_uniforms(line, shader)
            _read_feedback(line, shader)
            if shader.section in shader.code:
                shader.code[shader.section].append(line.rstrip("\n"))


def _write_enum(file, name, entries):
    body = ",\n\t\t".join(entries)
    file.write(f"\tenum {name} {{\n\t\t{body},\n\t}};\n\n")


def _write_table(file, kind, name, rows):
    """A static array, or a null pointer when it has no rows. `kind` ends with `*` or a space."""
    if rows:
        body = ",\n\t\t\t".join(rows)
        file.write(f"\t\tstatic {kind}{name}[] = {{\n\t\t\t{body},\n\t\t}};\n")
    else:
        file.write(f"\t\tstatic {kind}*{name} = nullptr;\n")


def _write_uniform_setters(file, defvariant, defspec):
    file.write(f"""\
	_FORCE_INLINE_ int version_get_uniform(Uniforms in_uniform, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		return _version_get_uniform(in_uniform, in_version_arg, in_variant, in_specialization);
	}}

	/* clang-format off */
#define TRY_GET_UNIFORM(var_name) int var_name = version_get_uniform(in_uniform, in_version_arg, in_variant, in_specialization); if (var_name < 0) return
#define TRY_SET_UNIFORM(var_name, value) int var_name = _version_begin_uniform_write(in_uniform, in_version_arg, in_variant, in_specialization, value, sizeof(value)); if (var_name < 0) return
	/* clang-format on */

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, float in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1f(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, double in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[1] = {{ float(in_value) }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1f(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, uint8_t in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLuint value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1ui(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, int8_t in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLint value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1i(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, uint16_t in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLuint value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1ui(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, int16_t in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLint value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1i(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, uint32_t in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLuint value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1ui(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, int32_t in_value, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLint value[1] = {{ in_value }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform1i(uniform_location, value[0]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Color &in_color, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[4] = {{ in_color.r, in_color.g, in_color.b, in_color.a }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform4fv(uniform_location, 1, value);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Vector2 &in_vec2, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[2] = {{ float(in_vec2.x), float(in_vec2.y) }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform2fv(uniform_location, 1, value);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Size2i &in_vec2, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLint value[2] = {{ GLint(in_vec2.x), GLint(in_vec2.y) }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform2iv(uniform_location, 1, value);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Vector3 &in_vec3, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[3] = {{ float(in_vec3.x), float(in_vec3.y), float(in_vec3.z) }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform3fv(uniform_location, 1, value);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Vector4 &in_vec4, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[4] = {{ float(in_vec4.x), float(in_vec4.y), float(in_vec4.z), float(in_vec4.w) }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform4fv(uniform_location, 1, value);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, float in_a_arg, float in_b_arg, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[2] = {{ in_a_arg, in_b_arg }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform2f(uniform_location, value[0], value[1]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, float in_a_arg, float in_b_arg, float in_c, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[3] = {{ in_a_arg, in_b_arg, in_c }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform3f(uniform_location, value[0], value[1], value[2]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, float in_a_arg, float in_b_arg, float in_c, float in_d, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		const GLfloat value[4] = {{ in_a_arg, in_b_arg, in_c, in_d }};
		TRY_SET_UNIFORM(uniform_location, value);
		glUniform4f(uniform_location, value[0], value[1], value[2], value[3]);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Transform3D &in_transform, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		TRY_GET_UNIFORM(uniform_location);
		const Transform3D &tr = in_transform;

		GLfloat matrix[16] = {{ /* build a 16x16 matrix */
			(GLfloat)tr.basis.rows[0][0],
			(GLfloat)tr.basis.rows[1][0],
			(GLfloat)tr.basis.rows[2][0],
			(GLfloat)0,
			(GLfloat)tr.basis.rows[0][1],
			(GLfloat)tr.basis.rows[1][1],
			(GLfloat)tr.basis.rows[2][1],
			(GLfloat)0,
			(GLfloat)tr.basis.rows[0][2],
			(GLfloat)tr.basis.rows[1][2],
			(GLfloat)tr.basis.rows[2][2],
			(GLfloat)0,
			(GLfloat)tr.origin.x,
			(GLfloat)tr.origin.y,
			(GLfloat)tr.origin.z,
			(GLfloat)1
		}};

		glUniformMatrix4fv(uniform_location, 1, false, matrix);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Transform2D &in_transform, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		TRY_GET_UNIFORM(uniform_location);
		const Transform2D &tr = in_transform;

		GLfloat matrix[16] = {{ /* build a 16x16 matrix */
			(GLfloat)tr.columns[0][0],
			(GLfloat)tr.columns[0][1],
			(GLfloat)0,
			(GLfloat)0,
			(GLfloat)tr.columns[1][0],
			(GLfloat)tr.columns[1][1],
			(GLfloat)0,
			(GLfloat)0,
			(GLfloat)0,
			(GLfloat)0,
			(GLfloat)1,
			(GLfloat)0,
			(GLfloat)tr.columns[2][0],
			(GLfloat)tr.columns[2][1],
			(GLfloat)0,
			(GLfloat)1
		}};

		glUniformMatrix4fv(uniform_location, 1, false, matrix);
	}}

	_FORCE_INLINE_ void version_set_uniform(Uniforms in_uniform, const Projection &in_matrix, RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		TRY_GET_UNIFORM(uniform_location);
		GLfloat matrix[16];

		for (int i = 0; i < 4; i++) {{
			for (int j = 0; j < 4; j++) {{
				matrix[i * 4 + j] = in_matrix.columns[i][j];
			}}
		}}

		glUniformMatrix4fv(uniform_location, 1, false, matrix);
	}}

#undef TRY_GET_UNIFORM
#undef TRY_SET_UNIFORM

""")


def _write_public(file, shader):
    """The enums a caller picks from, and the calls that take them."""
    if shader.uniforms:
        _write_enum(file, "Uniforms", [name.upper() for name in shader.uniforms])
    variants = [name for name, _ in shader.variants]
    _write_enum(file, "ShaderVariant", variants or ["DEFAULT"])
    if shader.specializations:
        flags = [f"{name.upper()} = {1 << index}" for index, (name, _) in enumerate(shader.specializations)]
        _write_enum(file, "Specializations : uint64_t", flags)

    defvariant = "" if variants else " = DEFAULT"
    defspec = sum(1 << index for index, (_, on) in enumerate(shader.specializations) if on)
    file.write(f"""\
	_FORCE_INLINE_ bool version_bind_shader(RID in_version_arg, ShaderVariant in_variant{defvariant}, uint64_t in_specialization = {defspec}) {{
		return _version_bind_shader(in_version_arg, in_variant, in_specialization);
	}}

""")
    if shader.uniforms:
        _write_uniform_setters(file, defvariant, defspec)


def _write_names(file, shader):
    """The uniform names and the `#define` of each variant."""
    if shader.uniforms:
        names = ",\n\t\t\t".join(f'"{name}"' for name in shader.uniforms)
        file.write(f"\t\tstatic const char *_uniform_strings[] = {{\n\t\t\t{names}\n\t\t}};\n")
    else:
        file.write("\t\tstatic const char **_uniform_strings = nullptr;\n")

    if shader.variants:
        defines = [f'"{define}"' for _, define in shader.variants]
        _write_table(file, "const char *", "_variant_defines", defines)
    else:
        file.write('\t\tstatic const char **_variant_defines[] = {" "};\n')


def _write_tables(file, shader):
    """The static data `_setup` takes."""
    _write_names(file, shader)

    texunits = [f'{{ "{name}", {unit} }}' for name, unit in shader.texunits.items()]
    _write_table(file, "TexUnitPair ", "_texunit_pairs", texunits)
    ubos = [f'{{ "{name}", {binding} }}' for name, binding in shader.ubos.items()]
    _write_table(file, "UBOPair ", "_ubo_pairs", ubos)
    specs = [f'{{ "{name}", {"true" if on else "false"} }}' for name, on in shader.specializations]
    _write_table(file, "Specialization ", "_spec_pairs", specs)

    flags = [name for name, _ in shader.specializations]
    feedbacks = [f'{{ "{name}", {1 << flags.index(flag) if flag in flags else 0} }}' for name, flag in shader.feedbacks]
    _write_table(file, "const Feedback ", "_feedbacks", feedbacks)


def _write_setup(file, shader, class_name):
    """Both stages go into one compressed buffer, each ending with a null."""
    vertex = "\n".join(shader.code["vertex"]).encode() + b"\n\0"
    buffer = vertex + "\n".join(shader.code["fragment"]).encode() + b"\n\0"
    compressed = compress_buffer(buffer)

    file.write(f"""\
		static const uint8_t _code_compressed[] = {{
			{format_buffer(compressed, 3)}
		}};
		const CharString _code = _decompress_code(_code_compressed, {len(compressed)}, {len(buffer)});

		_setup(_code.get_data(), _code.get_data() + {len(vertex)}, "{class_name}",
				{len(shader.uniforms)}, _uniform_strings, {len(shader.ubos)}, _ubo_pairs,
				{len(shader.feedbacks)}, _feedbacks, {len(shader.texunits)}, _texunit_pairs,
				{len(shader.specializations)}, _spec_pairs, {len(shader.variants) or 1}, _variant_defines);
	}}
}};
""")


def build_opengl_header(filename: str, shader: str) -> None:
    _read(shader, parsed := _Shader())
    stem = os.path.basename(shader).replace(".glsl", "")
    class_name = stem.title().replace("_", "").replace(".", "") + "ShaderGLES3"

    with generated_wrapper(filename) as file:
        file.write(f"""\
#include "backends/opengl/shader_opengl.h"

class {class_name} : public ShaderGLES3 {{
public:
""")
        _write_public(file, parsed)
        file.write("""\
protected:
	virtual void _init() override {
""")
        _write_tables(file, parsed)
        _write_setup(file, parsed, class_name)


def build_opengl_headers(target, source, env):
    env.NoCache(target)
    for src in source:
        build_opengl_header(f"{src}.gen.h", str(src))
